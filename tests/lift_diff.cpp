// Generic differential test for machine-lifted 68000 code.
//
// For every function lifted by scripts/lift68k.py this runs the original
// machine code under the Musashi emulator and the lifted C++ from the same
// randomised machine state, then compares the instruction-by-instruction
// trace (program counter plus a hash of all registers), the final registers
// and flags, and every byte of memory either side wrote. No per-function test
// code exists: A-traps are replaced on BOTH sides by one deterministic stub.
//
// Build and run through scripts/lift_diff.py.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "lifted.h"
extern "C" {
#include "m68k.h"
}

struct LiftFn {
    uint32_t seg, start, end, insns;
    void (*fn)(M68k&);
    const uint32_t* consts;
    uint32_t nconsts;
};
#include "lifted_table.inc"

namespace {
constexpr uint32_t MEM_SIZE = 1u << 20, MEM_MASK = MEM_SIZE - 1;
constexpr uint32_t PAGE_SHIFT = 8, PAGES = MEM_SIZE >> PAGE_SHIFT;
constexpr uint32_t A5_BASE = 0xA8000, HEAP = 0xB0000, HEAP_SIZE = 0x40000;
constexpr uint32_t STACK_TOP = 0xFA000, EXC_BASE = 0xFFE00, RET_SENTINEL = 0xFFF00;
constexpr uint32_t LOWMEM_END = 0x10000;

uint8_t g_base[MEM_SIZE];          // pristine image for the current trial
uint8_t g_mem[2][MEM_SIZE];        // 0 = lifted side, 1 = emulator side
bool g_dirty[2][PAGES];
bool g_prot[MEM_SIZE];             // writes ignored on both sides
bool g_code[MEM_SIZE];
int g_side = 0;
uint32_t g_tape[2];

struct Step { uint32_t pc; uint64_t hash; };
std::vector<Step> g_trace[2];
size_t g_budget = 4000;
long g_capture = -1;               // step index to snapshot registers at
M68k g_snap[2];

enum End { RET, BUDGET, WILD, EXC, UNSUP };
const char* kEndName[] = {"return", "budget", "wild", "exception", "unsupported"};
struct Stop { End kind; int info; };

// Addresses the lifted side read during a trial, in first-read order. The
// fuzzer mutates exactly these bytes to steer a function down new branches.
struct Read { uint32_t addr; uint8_t value; };
struct Hint { uint8_t size; uint32_t a, b; };
bool g_read_seen[MEM_SIZE];
std::vector<Read> g_reads;
std::vector<Hint> g_hints;

inline uint8_t rd8(int side, uint32_t a) {
    a &= MEM_MASK;
    if (side == 0 && !g_read_seen[a] && !g_code[a] && g_reads.size() < 4096) { g_read_seen[a] = true; g_reads.push_back({a, g_mem[0][a]}); }
    return g_mem[side][a];
}
inline void wr8(int side, uint32_t a, uint8_t v) {
    a &= MEM_MASK;
    if (g_prot[a]) return;
    g_mem[side][a] = v;
    g_dirty[side][a >> PAGE_SHIFT] = true;
}
inline uint32_t rd32(int side, uint32_t a) {
    return (rd8(side, a) << 24) | (rd8(side, a + 1) << 16) | (rd8(side, a + 2) << 8) | rd8(side, a + 3);
}
inline void wr32(int side, uint32_t a, uint32_t v) {
    wr8(side, a, v >> 24); wr8(side, a + 1, v >> 16); wr8(side, a + 2, v >> 8); wr8(side, a + 3, v);
}

uint32_t lcg(uint32_t& s) { s = s * 1664525u + 1013904223u; return s >> 8 ^ s << 24; }
uint32_t heap_ptr(uint32_t& s) { return HEAP + ((lcg(s) % HEAP_SIZE) & ~1u); }
// Values a game is likely to branch on: zero, small counts, small negatives,
// plausible pointers, and occasionally anything at all.
uint32_t rnd_val(uint32_t& s) {
    uint32_t r = lcg(s) % 100;
    if (r < 22) return 0;
    if (r < 50) return lcg(s) % 40;
    if (r < 60) return (uint32_t)-(int32_t)(lcg(s) % 40 + 1);
    if (r < 72) return (uint32_t)(int32_t)(int16_t)lcg(s);
    if (r < 88) return heap_ptr(s);
    return lcg(s);
}

uint64_t hash_regs(const M68k& c) {
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < 8; ++i) { h = (h ^ c.d[i]) * 1099511628211ull; }
    for (int i = 0; i < 8; ++i) { h = (h ^ c.a[i]) * 1099511628211ull; }
#ifdef LIFT_FULL_FLAGS
    h = (h ^ m68k_get_ccr(c)) * 1099511628211ull;
#endif
    return h;
}

// One trap model for both sides. It is not a Toolbox implementation: it only
// has to be deterministic and identical, while producing varied results.
void trap_stub(M68k& c, int side, uint16_t word) {
    uint32_t r = lcg(g_tape[side]);
    if ((word & 0xF800) == 0xA000) {                      // OS trap: registers
        uint32_t pick = r & 15, d0 = 0;
        if (pick >= 13) d0 = lcg(g_tape[side]);
        else if (pick >= 10) d0 = (uint32_t)-(int32_t)((r >> 8) % 200 + 1);
        c.d[0] = d0;
        if (r & 16) c.a[0] = heap_ptr(g_tape[side]);
        c.n = (d0 & 0x8000) != 0; c.z = (d0 & 0xFFFF) == 0; c.v = false; c.c = false;
    } else if ((word & 0xF000) == 0xA000) {               // Toolbox trap: stack
        for (const auto& sig : kTrapSignatures) {
            if (sig[0] != (word & 0xFBFF)) continue;
            c.a[7] += sig[1];                             // arguments popped
            uint32_t v = rnd_val(g_tape[side]);
            if (sig[2] == 2) { wr8(side, c.a[7], (uint8_t)(v >> 8)); wr8(side, c.a[7] + 1, (uint8_t)v); }
            else if (sig[2] == 4) wr32(side, c.a[7], v);
            return;
        }
        if (r & 1) wr32(side, c.a[7], rnd_val(g_tape[side]));
    }
}

void record(int side, const M68k& c, uint32_t pc) {
    auto& t = g_trace[side];
    if (t.size() >= g_budget) throw Stop{BUDGET, 0};
    if ((long)t.size() == g_capture) g_snap[side] = c;
    t.push_back({pc, hash_regs(c)});
}

// ---- emulator side -------------------------------------------------------
M68k emu_get() {
    M68k c;
    for (int i = 0; i < 8; ++i) {
        c.d[i] = m68k_get_reg(nullptr, (m68k_register_t)(M68K_REG_D0 + i));
        c.a[i] = m68k_get_reg(nullptr, (m68k_register_t)(M68K_REG_A0 + i));
    }
    m68k_set_ccr(c, (uint8_t)m68k_get_reg(nullptr, M68K_REG_SR));
    return c;
}
void emu_set(const M68k& c) {
    for (int i = 0; i < 8; ++i) {
        m68k_set_reg((m68k_register_t)(M68K_REG_D0 + i), c.d[i]);
        m68k_set_reg((m68k_register_t)(M68K_REG_A0 + i), c.a[i]);
    }
    m68k_set_reg(M68K_REG_SR, 0x2700 | m68k_get_ccr(c));
}

Stop run_emulator(const M68k& init, uint32_t entry, M68k& final) {
    g_side = 1;
    emu_set(init);
    m68k_set_reg(M68K_REG_PC, entry);
    Stop stop{RET, 0};
    const uint32_t jt_lo = A5_BASE + kJtOffset, jt_hi = jt_lo + 8 * (uint32_t)(sizeof(kJumpTable) / sizeof(kJumpTable[0]));
    try {
        for (;;) {
            uint32_t pc = m68k_get_reg(nullptr, M68K_REG_PC);
            if (pc == RET_SENTINEL) break;
            if (pc >= jt_lo && pc < jt_hi) { m68k_execute(1); continue; }
            if (pc >= EXC_BASE && pc < EXC_BASE + 0x400) throw Stop{EXC, (int)((pc - EXC_BASE) / 4)};
            if (pc >= MEM_SIZE || !g_code[pc]) throw Stop{WILD, (int)pc};
            M68k c = emu_get();
            record(1, c, pc);
            uint16_t op = (uint16_t)((rd8(1, pc) << 8) | rd8(1, pc + 1));
            if ((op & 0xF000) == 0xA000 || (op & 0xF000) == 0xF000) {
                trap_stub(c, 1, op);
                emu_set(c);
                m68k_set_reg(M68K_REG_PC, pc + 2);
                continue;
            }
            m68k_execute(1);
        }
    } catch (Stop& s) { stop = s; }
    final = emu_get();
    return stop;
}

Stop run_lifted(const M68k& init, void (*fn)(M68k&), M68k& final) {
    g_side = 0;
    M68k c = init;
    Stop stop{RET, 0};
    try { fn(c); } catch (Stop& s) { stop = s; }
    final = c;
    return stop;
}
}  // namespace

// ---- hooks used by the lifted code -----------------------------------------
uint8_t m68k_r8(uint32_t a) { return rd8(0, a); }
void m68k_w8(uint32_t a, uint8_t v) { wr8(0, a, v); }
void m68k_tick(M68k& c, uint32_t pc) { record(0, c, pc); }
void m68k_hint(unsigned size, uint32_t a, uint32_t b) {
    if (a != b && g_hints.size() < 1024) g_hints.push_back({(uint8_t)size, a, b});
}
void m68k_trap(M68k& c, uint16_t word, uint32_t) { trap_stub(c, 0, word); }
void m68k_exception(M68k&, int vector, uint32_t) { throw Stop{EXC, vector}; }
void m68k_unsupported(M68k&, uint32_t pc) { throw Stop{UNSUP, (int)pc}; }
void m68k_wild(M68k&, uint32_t target, uint32_t) { throw Stop{WILD, (int)target}; }

// ---- hooks used by Musashi ---------------------------------------------------
extern "C" {
unsigned int m68k_read_memory_8(unsigned int a) { return rd8(1, a); }
unsigned int m68k_read_memory_16(unsigned int a) { return (rd8(1, a) << 8) | rd8(1, a + 1); }
unsigned int m68k_read_memory_32(unsigned int a) { return rd32(1, a); }
void m68k_write_memory_8(unsigned int a, unsigned int v) { wr8(1, a, (uint8_t)v); }
void m68k_write_memory_16(unsigned int a, unsigned int v) { wr8(1, a, (uint8_t)(v >> 8)); wr8(1, a + 1, (uint8_t)v); }
void m68k_write_memory_32(unsigned int a, unsigned int v) { wr32(1, a, v); }
unsigned int m68k_read_disassembler_8(unsigned int a) { return rd8(1, a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_memory_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return rd32(1, a); }
int m68k_illg_handler(int) { return 0; }
}

namespace {
void put32(uint8_t* m, uint32_t a, uint32_t v) { m[a] = v >> 24; m[a + 1] = v >> 16; m[a + 2] = v >> 8; m[a + 3] = v; }

bool load_segment(const std::string& dir, int seg) {
    std::string path = dir + "/CODE_" + std::to_string(seg) + ".bin";
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    static uint8_t buf[0x10000];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    // The first 4 bytes are the CODE resource header; disassembly offsets
    // start after it.
    uint32_t base = M68K_SEG_BASE(seg);
    for (size_t i = 4; i < n; ++i) { g_base[base + i - 4] = buf[i]; g_prot[base + i - 4] = g_code[base + i - 4] = true; }
    return true;
}

void build_static_image(const std::string& code_dir) {
    uint32_t s = 0xC0DE1234;
    for (uint32_t a = 0x100; a < LOWMEM_END; a += 4) put32(g_base, a, rnd_val(s));
    for (uint32_t a = HEAP; a < HEAP + HEAP_SIZE; a += 4) put32(g_base, a, rnd_val(s));
    for (uint32_t v = 0; v < 256; ++v) put32(g_base, v * 4, EXC_BASE + v * 4);
    // Low-memory global CurrentA5 ($904) holds the application's A5, as it
    // does on a real Macintosh; interrupt-time code reloads A5 from it.
    put32(g_base, 0x904, A5_BASE);
    for (uint32_t a = 0x904; a < 0x908; ++a) g_prot[a] = true;
    for (uint32_t a = 0; a < 0x400; ++a) g_prot[a] = true;
    for (uint32_t a = EXC_BASE; a < MEM_SIZE; ++a) g_prot[a] = true;
    for (int seg : {1, 2, 4, 5, 7, 8}) {
        if (!load_segment(code_dir, seg)) { fprintf(stderr, "cannot read CODE_%d.bin in %s\n", seg, code_dir.c_str()); exit(2); }
    }
    // Loaded jump table: [offset.w][jmp abs.l][address.l] per entry.
    uint32_t n = sizeof(kJumpTable) / sizeof(kJumpTable[0]);
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t a = A5_BASE + kJtOffset + 8 * i;
        g_base[a] = kJumpTable[i][1] >> 8; g_base[a + 1] = (uint8_t)kJumpTable[i][1];
        g_base[a + 2] = 0x4E; g_base[a + 3] = 0xF9;
        put32(g_base, a + 4, M68K_SEG_BASE(kJumpTable[i][0]) + kJumpTable[i][1]);
        for (uint32_t k = 0; k < 8; ++k) g_prot[a + k] = true;
    }
    memcpy(g_mem[0], g_base, MEM_SIZE);
    memcpy(g_mem[1], g_base, MEM_SIZE);
}

// One mutation of the randomised start state. `where` below 16 names a
// register (d0-d7, a0-a7); otherwise it is a memory address.
struct Patch { uint32_t where; uint8_t size; uint32_t value; };
struct Input { uint32_t seed; std::vector<Patch> patches; };

M68k prepare_trial(const Input& in) {
    uint32_t seed = in.seed;
    uint32_t s = seed;
    // Fresh A5 globals and stack every trial; everything else is restored.
    for (uint32_t a = A5_BASE - kBelowA5; a < A5_BASE; a += 4) {
        if (lcg(s) & 1) put32(g_base, a, rnd_val(s));
        else { uint32_t hi = rnd_val(s), lo = rnd_val(s); put32(g_base, a, (hi << 16) | (lo & 0xFFFF)); }
    }
    uint32_t sp = STACK_TOP - 0x400;
    for (uint32_t a = sp - 0x1000; a < STACK_TOP; a += 4) put32(g_base, a, rnd_val(s));
    put32(g_base, sp, RET_SENTINEL);
    for (int side = 0; side < 2; ++side) {
        for (uint32_t p = 0; p < PAGES; ++p) {
            if (g_dirty[side][p]) {
                memcpy(g_mem[side] + (p << PAGE_SHIFT), g_base + (p << PAGE_SHIFT), 1u << PAGE_SHIFT);
                g_dirty[side][p] = false;
            }
        }
        memcpy(g_mem[side] + A5_BASE - kBelowA5, g_base + A5_BASE - kBelowA5, kBelowA5);
        memcpy(g_mem[side] + sp - 0x1000, g_base + sp - 0x1000, STACK_TOP - (sp - 0x1000));
        g_trace[side].clear();
        g_tape[side] = seed ^ 0x5EED5EED;
    }
    M68k c{};
    for (int i = 0; i < 8; ++i) c.d[i] = rnd_val(s);
    for (int i = 0; i < 7; ++i) c.a[i] = heap_ptr(s);
    c.a[5] = A5_BASE;
    c.a[6] = sp + 0x100 + ((lcg(s) % 0x100) & ~1u);
    c.a[7] = sp;
    m68k_set_ccr(c, (uint8_t)(lcg(s) & 31));
    for (const Patch& p : in.patches) {
        if (p.where < 8) c.d[p.where] = p.value;
        else if (p.where < 16) { if (p.where != 13 && p.where != 15) c.a[p.where - 8] = p.value; }
        else for (int side = 0; side < 2; ++side)
            for (int k = 0; k < p.size; ++k) wr8(side, p.where + k, (uint8_t)(p.value >> (8 * (p.size - 1 - k))));
    }
    for (const Read& r : g_reads) g_read_seen[r.addr] = false;
    g_reads.clear();
    g_hints.clear();
    return c;
}

struct Outcome { bool ok; End end; std::string detail; long step; uint32_t info = 0; };

M68k g_init;

Outcome run_trial(const LiftFn& f, const Input& in) {
    M68k init = prepare_trial(in), fa, fb;
    g_init = init;
    Stop a = run_lifted(init, f.fn, fa);
    Stop b = run_emulator(init, M68K_SEG_BASE(f.seg) + f.start, fb);
    const auto& ta = g_trace[0];
    const auto& tb = g_trace[1];
    char buf[256];
    size_t n = ta.size() < tb.size() ? ta.size() : tb.size();
    for (size_t i = 0; i < n; ++i) {
        if (ta[i].pc != tb[i].pc) {
            snprintf(buf, sizeof buf, "control flow diverged at step %zu: lifted pc=%05x original pc=%05x (previous pc=%05x)",
                     i, ta[i].pc, tb[i].pc, i ? ta[i - 1].pc : 0);
            return {false, a.kind, buf, (long)i};
        }
        if (ta[i].hash != tb[i].hash) {
            snprintf(buf, sizeof buf, "registers diverged before step %zu pc=%05x (instruction at pc=%05x is wrong)",
                     i, ta[i].pc, i ? ta[i - 1].pc : 0);
            return {false, a.kind, buf, (long)i};
        }
    }
    // A wild return or unsupported opcode on the lifted side ends the
    // comparison at the common prefix: the emulator runs on into garbage.
    if (a.kind == WILD || a.kind == UNSUP) {
        if (tb.size() < ta.size()) return {false, a.kind, "original stopped before the lifted side went wild", (long)tb.size()};
        return {true, a.kind, "", -1, (uint32_t)a.info};
    }
    if (a.kind != b.kind || ta.size() != tb.size()) {
        snprintf(buf, sizeof buf, "ended differently: lifted %s after %zu steps, original %s after %zu steps (last pc=%05x)",
                 kEndName[a.kind], ta.size(), kEndName[b.kind], tb.size(), ta.empty() ? 0 : ta.back().pc);
        return {false, a.kind, buf, -1};
    }
    if (a.kind == EXC) {
        if (a.info != b.info) return {false, a.kind, "different exception vectors", -1};
        return {true, a.kind, "", -1};
    }
    for (int i = 0; i < 8; ++i) {
        if (fa.d[i] != fb.d[i] || fa.a[i] != fb.a[i]) {
            snprintf(buf, sizeof buf, "final registers differ: d%d %08x/%08x a%d %08x/%08x (last pc=%05x)",
                     i, fa.d[i], fb.d[i], i, fa.a[i], fb.a[i], ta.empty() ? 0 : ta.back().pc);
            return {false, a.kind, buf, -1};
        }
    }
#ifndef LIFT_FULL_FLAGS
    if (a.kind == RET)
#endif
    if (m68k_get_ccr(fa) != m68k_get_ccr(fb)) {
        snprintf(buf, sizeof buf, "final flags differ: lifted %02x original %02x (last pc=%05x)",
                 m68k_get_ccr(fa), m68k_get_ccr(fb), ta.empty() ? 0 : ta.back().pc);
        return {false, a.kind, buf, -1};
    }
    for (uint32_t p = 0; p < PAGES; ++p) {
        if (!g_dirty[0][p] && !g_dirty[1][p]) continue;
        const uint8_t* x = g_mem[0] + (p << PAGE_SHIFT);
        const uint8_t* y = g_mem[1] + (p << PAGE_SHIFT);
        if (memcmp(x, y, 1u << PAGE_SHIFT) == 0) continue;
        for (uint32_t k = 0; k < (1u << PAGE_SHIFT); ++k) {
            if (x[k] != y[k]) {
                snprintf(buf, sizeof buf, "memory differs at %05x: lifted %02x original %02x", (p << PAGE_SHIFT) + k, x[k], y[k]);
                return {false, a.kind, buf, -1};
            }
        }
    }
    return {true, a.kind, "", -1};
}

void print_snapshot_diff() {
    const M68k& a = g_snap[0];
    const M68k& b = g_snap[1];
    for (int i = 0; i < 8; ++i) if (a.d[i] != b.d[i]) printf("  d%d lifted=%08x original=%08x\n", i, a.d[i], b.d[i]);
    for (int i = 0; i < 8; ++i) if (a.a[i] != b.a[i]) printf("  a%d lifted=%08x original=%08x\n", i, a.a[i], b.a[i]);
    if (m68k_get_ccr(a) != m68k_get_ccr(b)) printf("  ccr(XNZVC) lifted=%02x original=%02x\n", m68k_get_ccr(a), m68k_get_ccr(b));
}
}  // namespace

int main(int argc, char** argv) {
    std::string code_dir = "resources/code", only;
    int trials = 300;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--trials" && i + 1 < argc) trials = atoi(argv[++i]);
        else if (arg == "--budget" && i + 1 < argc) g_budget = (size_t)atol(argv[++i]);
        else if (arg == "--code" && i + 1 < argc) code_dir = argv[++i];
        else if (arg == "--only" && i + 1 < argc) only = argv[++i];
        else { fprintf(stderr, "usage: lift_diff [--trials N] [--budget STEPS] [--code DIR] [--only SEG:0xOFF]\n"); return 2; }
    }
    build_static_image(code_dir);
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
    m68k_execute(1);   // the first call after reset only burns the reset cycles

    int failed_functions = 0;
    for (const LiftFn& f : kLiftFns) {
        char id[32];
        snprintf(id, sizeof id, "%u:0x%04x", f.seg, f.start);
        if (!only.empty() && only != id) continue;
        int count[5] = {0, 0, 0, 0, 0}, fail = 0;
        std::vector<bool> hit(f.end - f.start, false);
        std::string first;
        size_t steps = 0;
        // Coverage-guided: a start state that reaches new instructions is
        // kept, and later trials mutate the bytes such a state actually read.
        struct Kept {
            Input in; std::vector<Read> reads; std::vector<Hint> hints; M68k init;
            std::unordered_map<uint32_t, uint8_t> bytes;
        };
        // Input-to-state: a comparison saw `from` where `to` would have
        // matched. Find `from` in the bytes or registers the parent started
        // with and write `to` there.
        auto steer = [](const Kept& k, uint32_t& rng, Input& in) {
            Hint h = k.hints[lcg(rng) % k.hints.size()];
            uint32_t from = h.a, to = h.b;
            if (lcg(rng) % 4 == 0) { from = h.b; to = h.a; }
            if (lcg(rng) % 6 == 0) to += lcg(rng) % 3 - 1;
            std::vector<Patch> found;
            for (unsigned size : {(unsigned)h.size, 2u, 1u}) {
                if (size > h.size) continue;
                uint32_t mask = size == 4 ? 0xFFFFFFFFu : (1u << (8 * size)) - 1;
                if (size < h.size && (from & ~mask) != 0 && (from | mask) != 0xFFFFFFFFu) continue;
                for (uint32_t r = 0; r < 8; ++r)
                    if ((k.init.d[r] & mask) == (from & mask)) found.push_back({r, 4, (k.init.d[r] & ~mask) | (to & mask)});
                for (const Read& rd : k.reads) {
                    bool match = true;
                    for (unsigned b = 0; b < size && match; ++b) {
                        auto it = k.bytes.find(rd.addr + b);
                        match = it != k.bytes.end() && it->second == (uint8_t)(from >> (8 * (size - 1 - b)));
                    }
                    if (match) found.push_back({rd.addr, (uint8_t)size, to & mask});
                }
                if (!found.empty()) break;
            }
            if (found.empty()) return false;
            Patch chosen = found[lcg(rng) % found.size()];
            const uint32_t ret_slot = STACK_TOP - 0x400;
            if (chosen.where >= 16 && chosen.where + chosen.size > ret_slot && chosen.where < ret_slot + 4) return false;
            in.patches.push_back(chosen);
            return true;
        };
        std::vector<Kept> corpus;
        uint32_t lo = M68K_SEG_BASE(f.seg) + f.start, hi = M68K_SEG_BASE(f.seg) + f.end;
        uint32_t rng = f.seg * 131u + f.start;
        for (int t = 0; t < trials; ++t) {
            Input in;
            in.seed = (f.seg * 0x9E3779B1u) ^ (f.start * 0x85EBCA6Bu) ^ ((uint32_t)t * 0xC2B2AE35u) ^ 0xA5A5A5A5u;
            if (!corpus.empty() && t % 4 != 0) {
                size_t pick = lcg(rng) % 3 ? corpus.size() - 1 - lcg(rng) % (corpus.size() < 6 ? corpus.size() : 6) : lcg(rng) % corpus.size();
                const Kept& parent = corpus[pick];
                in = parent.in;
                int extra = 1 + lcg(rng) % 3;
                if (!parent.hints.empty() && lcg(rng) % 3 != 0) {
                    for (int k = 0; k < extra; ++k) steer(parent, rng, in);
                    extra = 0;
                }
                for (int k = 0; k < extra; ++k) {
                    Patch p;
                    p.size = (uint8_t)(1u << (lcg(rng) % 3));
                    uint32_t r = lcg(rng) % 100;
                    if (f.nconsts && r < 55) p.value = f.consts[lcg(rng) % f.nconsts] + (lcg(rng) % 5 == 0 ? lcg(rng) % 3 - 1 : 0);
                    else if (r < 70) p.value = lcg(rng) % 256;
                    else p.value = rnd_val(rng);
                    if (parent.reads.empty() || lcg(rng) % 8 == 0) { p.where = lcg(rng) % 16; p.size = 4; }
                    else {
                        p.where = parent.reads[lcg(rng) % parent.reads.size()].addr;
                        if (p.size > 1) p.where &= ~1u;
                        // Never a register alias, and never the return
                        // address slot: the lifted side cannot follow a
                        // forged return address, by design.
                        const uint32_t ret_slot = STACK_TOP - 0x400;
                        if (p.where < 16 || (p.where + p.size > ret_slot && p.where < ret_slot + 4)) continue;
                    }
                    in.patches.push_back(p);
                }
            }
            Outcome o = run_trial(f, in);
            if (!o.ok) {
                if (++fail == 1) {
                    first = o.detail;
                    printf("FAIL %s trial=%d %s\n", id, t, o.detail.c_str());
                    if (o.step >= 0) {
                        g_capture = o.step;
                        run_trial(f, in);
                        g_capture = -1;
                        print_snapshot_diff();
                    }
                }
                continue;
            }
            ++count[o.end];
            if (o.end == WILD && getenv("LIFT_DIFF_WILD")) printf("WILD %s at=%05x target=%08x\n", id, g_trace[0].empty() ? 0 : g_trace[0].back().pc, o.info);
            steps += g_trace[0].size();
            bool fresh = false;
            for (const Step& s : g_trace[0]) if (s.pc >= lo && s.pc < hi && !hit[s.pc - lo]) { hit[s.pc - lo] = true; fresh = true; }
            if (fresh && corpus.size() < 4096) {
                corpus.push_back({in, g_reads, g_hints, g_init, {}});
                for (const Read& r : g_reads) corpus.back().bytes[r.addr] = r.value;
            }
        }
        if (fail) ++failed_functions;
        printf("FN %s insns=%u trials=%d fail=%d return=%d budget=%d wild=%d exception=%d unsupported=%d steps=%zu hit=",
               id, f.insns, trials, fail, count[RET], count[BUDGET], count[WILD], count[EXC], count[UNSUP], steps);
        for (size_t k = 0; k < hit.size(); ++k) if (hit[k]) printf("%zx,", (size_t)f.start + k);
        printf("\n");
        fflush(stdout);
    }
    printf("DONE failed_functions=%d\n", failed_functions);
    return failed_functions ? 1 : 0;
}

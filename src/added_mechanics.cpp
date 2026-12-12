// added_mechanics.cpp
// FALSIFICATION: Hand-written game mechanics never present in the original Mac binary.
// Each block is labeled F-<ID> with the corresponding docs/falsification-catalog.md entry.
// DO NOT translate these into "real" game behavior — this is the audit trail.
// These blocks were REMOVED from the main codebase during the 2026-05-20 fidelity remediation
// because they are fabrications, not translations.

// ============================================================
// F-4 (REMOVED 2026-05-20)
// Projectile-enemy collision — was src/seg8.cpp:1464-1484
// Status: REMOVED from codebase — source moved here for record
// Reason: No enemy-bullet collision function exists anywhere in any CODE segment.
//         func_seg8_0x12BA is the only projectile-enemy collision (faithful).
//         The game loop ordering (func_seg8_0x1EF4 before projectile movement)
//         is original behavior — the one-frame lag is faithful.
// ============================================================
#if 0
// FABRICATION: F-4
void F4_former_collision_block(void* /* d7 projectile slot */) {
    // Iterate all 20 enemy slots at kEnemyArray (stride $24)
    // Enemy sprite size: SPRITE_ENEMY_RED_UP = {76, 87, 18, 13} → 18×13 px
    // Projectile size: 4×8 px at (x, y)
    // AABB: projectile [x, x+4] vs enemy [ex, ex+18], [y, y+8] vs [ey, ey+13]
    for (int16_t e = 0; e < 20; e++) {
        int32_t ebase = A5World::kEnemyArray + e * 0x24;
        if (g_a5.read8(ebase) == 0) continue;  // inactive slot

        int32_t ex = g_a5.read32(ebase + 0x02);  // enemy x
        int32_t ey = g_a5.read32(ebase + 0x06);  // enemy y

        // AABB overlap check
        if (proj_x + 4 > ex && proj_x < ex + 18 &&
            proj_y + 8 > ey && proj_y < ey + 13) {
            g_a5.write8(ebase, 0);               // deactivate enemy
            func_seg8_0x17BA(d7);                 // cleanup projectile
            Mac_PlayDiagnosticSound(1);                        // play sound 1 (enemykill)
            break;                                // projectile consumed
        }
    }
}
#endif

// ============================================================
// F-5 (REMOVED 2026-05-20)
// Player HP decrement on enemy collision — was src/seg8.cpp:875-891
// Status: REMOVED from codebase — source moved here for record
// Reason: No subq.w #1, $1a(a2) exists anywhere in any CODE segment (all 31 refs audited).
//         Field at +0x1a written as LONG 0xFF in func_jt073 — not a 16-bit HP counter.
//         No lives counter exists. No enemy-bullet collision function exists.
//         Original game: player CANNOT be killed by enemy contact.
//         Enemy deactivation on collision is faithful; HP decrement was a fabrication.
// ============================================================
#if 0
// FABRICATION: F-5
void F5_former_hp_block(void* /* shipBase */) {
    // Read health from ship structure (offset +0x1a, same as enemy health offset)
    int16_t ship_hp = (int16_t)g_a5.read16(shipBase + 0x1a);
    if (ship_hp > 0) {
        ship_hp--;
        g_a5.write16(shipBase + 0x1a, ship_hp);
        SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION, "Player %d hit! HP: %d", s, ship_hp);
        // Set invincibility timer (+0x70) to prevent rapid successive hits
        g_a5.write32(shipBase + 0x70, 60);  // ~1 second at 60fps
        Mac_PlayDiagnosticSound(3);  // damage sound
        if (ship_hp == 0) {
            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION, "Player %d destroyed!", s);
            g_a5.write8(shipBase, 0);  // deactivate ship
            g_a5.write8(shipBase + 0x04, 0);  // clear active flag
            Mac_PlayDiagnosticSound(5);  // death sound (playerkill)
        }
    }
}
#endif

// ============================================================
// F-5 HP initialization (REMOVED 2026-05-20)
// Was src/seg8.cpp:1930-1933 (gameplay input) and src/seg8.cpp:2236 (menu init)
// The field +0x1a is written as LONG 0xFF in func_jt073 (ship init).
// Writing 3 as a WORD was a misread — the original writes 0xFF as a LONG.
// ============================================================
#if 0
// F5 former init in input handler (seg8.cpp ~1930):
if (g_a5.read16(shipBase + 0x1a) == 0) {
    g_a5.write16(shipBase + 0x1a, 3);  // "3 HP" — WRONG type, original is LONG 0xFF
}

// F5 former init in menu ship selection (seg8.cpp ~2236):
g_a5.write16(shipBase + 0x1a, 3);  // "3 HP" — WRONG type, original is LONG 0xFF
#endif

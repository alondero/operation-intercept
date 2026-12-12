#pragma once
#include <cstdint>

// Original _Random (A861) returns a WORD. Supply raw trap values, including
// their high bit, rather than host range values. Stream/seed parity is unproved.
extern uint16_t (*g_random_word_source)();
uint16_t Mac_RandomWord();

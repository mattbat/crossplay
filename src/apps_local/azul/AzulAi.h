#pragma once

// Freestanding Azul AI (Easy / Medium / Hard).
// No Arduino, no renderer, no heap allocations, bounded stack usage.

#include <cstdint>

#include "AzulCore.h"

namespace azul {

// Selects a legal move for `game.turn` at the requested difficulty.
// `rng` is mutated for tie-breaking and Easy-mode variance.
// Returns false only if `game` has no legal moves (not in Phase::Drafting).
bool chooseAiMove(const Game& game, Difficulty difficulty, uint32_t& rng, Move& outMove);

// Heuristic evaluation from `perspective`'s point of view (higher is better).
// Exposed for host testing.
int evaluateBoard(const Game& game, int perspective);

}  // namespace azul

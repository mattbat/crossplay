#pragma once

// Deterministic alpha-beta / negamax AI for Hive with bounded node budgets.
// Freestanding C++17: no Arduino, no renderer, no wall clock required.
//
// Search scratch buffers live in Workspace so recursive alpha-beta uses minimal
// stack on ESP32. Allocate one Workspace via makeUniqueNoThrow in onEnter().

#include <cstdint>

#include "HiveCore.h"

namespace hiveai {

constexpr int kMaxSearchDepth = 6;

struct Settings {
  int maxDepth = 2;
  uint32_t nodeBudget = 1600;
  // Small deterministic evaluation noise for Easy mode (0 = purely tactical).
  int jitter = 0;
};

struct Stats {
  uint32_t nodes = 0;
  int completedDepth = 0;
  int bestScore = 0;
  bool budgetExhausted = false;
};

struct Workspace {
  hive::Move plyMoves[kMaxSearchDepth][hive::kMaxMoves];
  int16_t plyOrder[kMaxSearchDepth][hive::kMaxMoves];
};

Settings settingsFor(hive::Level level);

// Static heuristic evaluation from `perspective`'s point of view (positive = good).
int evaluate(const hive::Game& g, uint8_t perspective);

// Chooses a guaranteed-legal move for `g.toMove` within `settings.nodeBudget`.
// If `ws` is nullptr (e.g. OOM fallback), uses a stack-safe 1-ply heuristic scan.
hive::Move chooseMove(const hive::Game& g, const Settings& settings, uint32_t seed, Workspace* ws,
                      Stats* outStats = nullptr);

}  // namespace hiveai

#pragma once

// Freestanding persistence for Hive (/.crosspoint/hive.sav).
// Stores W/L/D stats, settings, the last finished hive silhouette for the
// front-door ornament, and an optional mid-game position to resume.

#include <cstdint>

#include "HiveCore.h"

namespace hivesave {

constexpr int kVersion = 1;
constexpr int kMaxLineBytes = 1400;

constexpr uint8_t kLastLoss = 0;
constexpr uint8_t kLastWin = 1;
constexpr uint8_t kLastDraw = 2;

struct Save {
  int wins = 0;
  int losses = 0;
  int draws = 0;

  hive::Opponent opponent = hive::Opponent::Computer;
  hive::Level level = hive::Level::Medium;
  uint8_t playAs = hive::kWhite;

  bool hasHistory = false;
  uint8_t lastResult = kLastLoss;
  hive::PiecePos lastPieces[hive::kPieceCount] = {};

  bool inProgress = false;
  uint8_t seat = hive::kWhite;
  hive::Game game{};

  Save() {
    hive::reset(game);
    for (int i = 0; i < hive::kPieceCount; ++i) {
      lastPieces[i] = hive::PiecePos{0, 0, hive::kInReserve};
    }
  }
};

struct Record {
  int wins = 0;
  int losses = 0;
  int draws = 0;
  bool hasHistory = false;
  uint8_t lastResult = kLastLoss;
};

// Keeps whichever record has seen more completed games when a Play Nearby match
// ends and the solo save is reloaded from the SD card.
Record recordAfterLink(const Record& counted, const Record& onCard);

// Packs into a single space-separated ASCII line. Returns bytes written, or 0
// if capacity is insufficient (never emits a truncated line).
int pack(const Save& save, char* out, int capacity);

// Parses what pack() wrote. Accepts older short lines at checkpoint boundaries;
// returns false and leaves `save` untouched if version mismatches or core header
// fields are missing/corrupt.
bool unpack(const char* text, Save& save);

}  // namespace hivesave

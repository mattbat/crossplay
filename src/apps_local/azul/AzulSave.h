#pragma once

// Freestanding save/load serialization for Azul (/.crosspoint/azul.sav).
// No storage, no renderer, no heap: fully host-testable.
//
// Three checkpoints:
//   1. Record & settings (wins, losses, draws, highScore, difficulty)
//   2. Front-door ornament (last finished game's 5x5 wall, scores, outcome)
//   3. Mid-game solo state (resume flag, seat, full azul::Game)

#include <cstdint>

#include "AzulCore.h"

namespace azulsave {

constexpr int kVersion = 1;
constexpr int kMaxLineBytes = 768;

struct Save {
  int wins = 0;
  int losses = 0;
  int draws = 0;
  int highScore = 0;
  azul::Difficulty difficulty = azul::Difficulty::Medium;

  // Front-door ornament: the 5x5 Azulejo wall from the last finished game.
  bool hasHistory = false;
  bool lastWon = false;
  int lastScore = 0;
  int lastOppScore = 0;
  uint8_t lastWallMask[azul::kWallSize] = {};

  // Mid-game auto-save for solo resume.
  bool inProgress = false;
  uint8_t seat = 0;
  azul::Game game{};
};

struct Record {
  int wins = 0;
  int losses = 0;
  int draws = 0;
  int highScore = 0;
  bool hasHistory = false;
  bool lastWon = false;
  int lastScore = 0;
  int lastOppScore = 0;
  uint8_t lastWallMask[azul::kWallSize] = {};
};

// Reconciles the in-memory record (which may have counted a link match while
// solo saves were paused) against the record reloaded from disk after leaving
// a link match. Whichever has more completed games wins.
Record recordAfterLink(const Record& counted, const Record& onCard);

// Formats `save` as a single space-separated ASCII line ending in '\n'.
// Returns byte length written (excluding null terminator), or 0 if it would
// not fit `capacity`.
int pack(const Save& save, char* out, int capacity);

// Parses a line written by pack(). Rejects version mismatch or invalid values.
// Leaves `save` untouched on failure.
bool unpack(const char* text, Save& save);

}  // namespace azulsave

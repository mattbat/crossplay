#include "AzulSave.h"

#include <cstdio>

namespace azulsave {

namespace {

class Writer {
 public:
  Writer(char* buf, const int cap) : buf_(buf), cap_(cap) {}

  bool writeU32(const uint32_t v) {
    if (failed_) return false;
    const int n = std::snprintf(buf_ + pos_, static_cast<size_t>(cap_ - pos_), pos_ == 0 ? "%u" : " %u",
                                static_cast<unsigned>(v));
    if (n <= 0 || pos_ + n >= cap_) {
      failed_ = true;
      return false;
    }
    pos_ += n;
    return true;
  }

  bool finish() {
    if (failed_ || pos_ + 2 > cap_) {
      failed_ = true;
      return false;
    }
    buf_[pos_++] = '\n';
    buf_[pos_] = '\0';
    return true;
  }

  int length() const { return failed_ ? 0 : pos_; }

 private:
  char* buf_;
  int cap_;
  int pos_ = 0;
  bool failed_ = false;
};

class Reader {
 public:
  explicit Reader(const char* text) : p_(text) {}

  bool readU32(uint32_t& out) {
    if (p_ == nullptr) return false;
    while (*p_ == ' ' || *p_ == '\t' || *p_ == '\r' || *p_ == '\n') ++p_;
    if (*p_ < '0' || *p_ > '9') return false;
    uint32_t val = 0;
    while (*p_ >= '0' && *p_ <= '9') {
      const uint32_t digit = static_cast<uint32_t>(*p_ - '0');
      if (val > (0xFFFFFFFFu - digit) / 10u) return false;
      val = val * 10u + digit;
      ++p_;
    }
    if (*p_ != '\0' && *p_ != ' ' && *p_ != '\t' && *p_ != '\r' && *p_ != '\n') return false;
    out = val;
    return true;
  }

  bool readBound(uint8_t& out, const uint32_t maxVal) {
    uint32_t v = 0;
    if (!readU32(v) || v > maxVal) return false;
    out = static_cast<uint8_t>(v);
    return true;
  }

  bool readInt(int& out, const int maxVal) {
    uint32_t v = 0;
    if (!readU32(v) || v > static_cast<uint32_t>(maxVal)) return false;
    out = static_cast<int>(v);
    return true;
  }

 private:
  const char* p_;
};

}  // namespace

Record recordAfterLink(const Record& counted, const Record& onCard) {
  const int countedGames = counted.wins + counted.losses + counted.draws;
  const int cardGames = onCard.wins + onCard.losses + onCard.draws;
  if (countedGames > cardGames) return counted;
  if (cardGames > countedGames) return onCard;
  return counted.highScore >= onCard.highScore ? counted : onCard;
}

int pack(const Save& save, char* out, const int capacity) {
  if (out == nullptr || capacity < 16) return 0;
  Writer w(out, capacity);

  // Checkpoint 1: version, record, difficulty.
  w.writeU32(static_cast<uint32_t>(kVersion));
  w.writeU32(static_cast<uint32_t>(save.wins < 0 ? 0 : save.wins));
  w.writeU32(static_cast<uint32_t>(save.losses < 0 ? 0 : save.losses));
  w.writeU32(static_cast<uint32_t>(save.draws < 0 ? 0 : save.draws));
  w.writeU32(static_cast<uint32_t>(save.highScore < 0 ? 0 : save.highScore));
  w.writeU32(static_cast<uint32_t>(save.difficulty));

  // Checkpoint 2: front-door ornament.
  w.writeU32(save.hasHistory ? 1u : 0u);
  w.writeU32(save.lastWon ? 1u : 0u);
  w.writeU32(static_cast<uint32_t>(save.lastScore < 0 ? 0 : save.lastScore));
  w.writeU32(static_cast<uint32_t>(save.lastOppScore < 0 ? 0 : save.lastOppScore));
  for (int r = 0; r < azul::kWallSize; ++r) {
    w.writeU32(save.lastWallMask[r] & 0x1Fu);
  }

  // Checkpoint 3: mid-game solo state.
  w.writeU32(save.inProgress ? 1u : 0u);
  if (save.inProgress) {
    w.writeU32(save.seat & 1u);
    const azul::Game& g = save.game;
    w.writeU32(g.rng);
    for (int p = 0; p < azul::kPlayerCount; ++p) {
      const azul::PlayerBoard& b = g.players[p];
      w.writeU32(b.score);
      for (int r = 0; r < azul::kWallSize; ++r) w.writeU32(b.wallMask[r] & 0x1Fu);
      for (int r = 0; r < azul::kPatternLines; ++r) w.writeU32(b.lineMotif[r]);
      for (int r = 0; r < azul::kPatternLines; ++r) w.writeU32(b.lineCount[r]);
      for (int i = 0; i < azul::kFloorCap; ++i) w.writeU32(b.floorTiles[i]);
      w.writeU32(b.floorCount);
      w.writeU32(b.lastRoundWallPts);
      w.writeU32(b.lastRoundFloorPen);
      w.writeU32(b.lastRoundPlacedMask & 0x1Fu);
    }
    for (int f = 0; f < azul::kFactoryCount; ++f) {
      for (int s = 0; s < azul::kFactorySize; ++s) w.writeU32(g.factories[f][s]);
    }
    for (int m = 0; m < azul::kMotifCount; ++m) w.writeU32(g.center[m]);
    for (int m = 0; m < azul::kMotifCount; ++m) w.writeU32(g.bag[m]);
    for (int m = 0; m < azul::kMotifCount; ++m) w.writeU32(g.lid[m]);
    w.writeU32(g.centerHasFirstPlayer);
    w.writeU32(g.nextFirstPlayer);
    w.writeU32(g.turn);
    w.writeU32(g.round);
    w.writeU32(g.phase);
    w.writeU32(g.winner);
    w.writeU32(g.hasLastMove);
    w.writeU32(g.lastMover);
    w.writeU32(g.lastSrc);
    w.writeU32(g.lastMotif);
    w.writeU32(g.lastDest);
    w.writeU32(g.lastCount);
  }

  if (!w.finish()) return 0;
  return w.length();
}

bool unpack(const char* text, Save& save) {
  if (text == nullptr) return false;
  Reader r(text);

  uint32_t version = 0;
  if (!r.readU32(version) || version != static_cast<uint32_t>(kVersion)) return false;

  Save parsed;
  uint8_t diff = 0;
  if (!r.readInt(parsed.wins, 1000000) || !r.readInt(parsed.losses, 1000000) || !r.readInt(parsed.draws, 1000000) ||
      !r.readInt(parsed.highScore, 10000) || !r.readBound(diff, 2)) {
    return false;
  }
  parsed.difficulty = static_cast<azul::Difficulty>(diff);

  // Checkpoint 2: ornament (optional for forward-compatibility with shorter saves).
  uint8_t hasHist = 0;
  uint8_t won = 0;
  int lastScore = 0;
  int lastOpp = 0;
  uint8_t wall[azul::kWallSize] = {};
  bool ornamentOk = r.readBound(hasHist, 1) && r.readBound(won, 1) && r.readInt(lastScore, 10000) &&
                    r.readInt(lastOpp, 10000);
  for (int i = 0; ornamentOk && i < azul::kWallSize; ++i) {
    ornamentOk = r.readBound(wall[i], 0x1Fu);
  }
  if (ornamentOk) {
    parsed.hasHistory = hasHist != 0;
    parsed.lastWon = won != 0;
    parsed.lastScore = lastScore;
    parsed.lastOppScore = lastOpp;
    for (int i = 0; i < azul::kWallSize; ++i) parsed.lastWallMask[i] = wall[i];
  }

  // Checkpoint 3: mid-game solo state.
  uint8_t inProg = 0;
  if (ornamentOk && r.readBound(inProg, 1) && inProg != 0) {
    uint8_t seat = 0;
    azul::Game g{};
    bool ok = r.readBound(seat, 1) && r.readU32(g.rng);
    for (int p = 0; ok && p < azul::kPlayerCount; ++p) {
      azul::PlayerBoard& b = g.players[p];
      uint32_t sc = 0;
      ok = r.readU32(sc) && sc <= 10000u;
      b.score = static_cast<uint16_t>(sc);
      for (int row = 0; ok && row < azul::kWallSize; ++row) ok = r.readBound(b.wallMask[row], 0x1Fu);
      for (int row = 0; ok && row < azul::kPatternLines; ++row) ok = r.readBound(b.lineMotif[row], azul::kNoMotif);
      for (int row = 0; ok && row < azul::kPatternLines; ++row) {
        ok = r.readBound(b.lineCount[row], static_cast<uint32_t>(row + 1));
      }
      for (int i = 0; ok && i < azul::kFloorCap; ++i) ok = r.readBound(b.floorTiles[i], azul::kFirstPlayerToken);
      ok = ok && r.readBound(b.floorCount, azul::kFloorCap) && r.readBound(b.lastRoundWallPts, 100) &&
           r.readBound(b.lastRoundFloorPen, 14) && r.readBound(b.lastRoundPlacedMask, 0x1Fu);
    }
    for (int f = 0; ok && f < azul::kFactoryCount; ++f) {
      for (int s = 0; ok && s < azul::kFactorySize; ++s) {
        ok = r.readBound(g.factories[f][s], azul::kNoMotif);
      }
    }
    for (int m = 0; ok && m < azul::kMotifCount; ++m) ok = r.readBound(g.center[m], azul::kTilesPerMotif);
    for (int m = 0; ok && m < azul::kMotifCount; ++m) ok = r.readBound(g.bag[m], azul::kTilesPerMotif);
    for (int m = 0; ok && m < azul::kMotifCount; ++m) ok = r.readBound(g.lid[m], azul::kTilesPerMotif);
    ok = ok && r.readBound(g.centerHasFirstPlayer, 1) && r.readBound(g.nextFirstPlayer, 1) &&
         r.readBound(g.turn, 1) && r.readBound(g.round, 255) && r.readBound(g.phase, 2) &&
         r.readBound(g.winner, 255) && r.readBound(g.hasLastMove, 1) && r.readBound(g.lastMover, 1) &&
         r.readBound(g.lastSrc, azul::kSourceCenter) && r.readBound(g.lastMotif, azul::kNoMotif) &&
         r.readBound(g.lastDest, azul::kDestFloor) && r.readBound(g.lastCount, azul::kTilesPerMotif);
    if (ok && azul::tilesConserved(g)) {
      parsed.inProgress = true;
      parsed.seat = seat;
      parsed.game = g;
    }
  }

  save = parsed;
  return true;
}

}  // namespace azulsave

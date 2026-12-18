#include "HiveSave.h"

#include <cstdio>
#include <cstdlib>

namespace hivesave {

namespace {

bool appendInt(char* out, const int capacity, int& pos, const int value) {
  const int n = std::snprintf(out + pos, static_cast<size_t>(capacity - pos), pos == 0 ? "%d" : " %d", value);
  if (n <= 0 || pos + n >= capacity) return false;
  pos += n;
  return true;
}

bool appendUint(char* out, const int capacity, int& pos, const uint32_t value) {
  const int n = std::snprintf(out + pos, static_cast<size_t>(capacity - pos), pos == 0 ? "%u" : " %u",
                              static_cast<unsigned>(value));
  if (n <= 0 || pos + n >= capacity) return false;
  pos += n;
  return true;
}

bool readInt(const char*& p, int& value) {
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
  if (*p == '\0') return false;
  char* end = nullptr;
  const long v = std::strtol(p, &end, 10);
  if (end == p) return false;
  p = end;
  value = static_cast<int>(v);
  return true;
}

bool readUint(const char*& p, uint32_t& value) {
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
  if (*p == '\0' || *p == '-') return false;
  char* end = nullptr;
  const unsigned long v = std::strtoul(p, &end, 10);
  if (end == p) return false;
  p = end;
  value = static_cast<uint32_t>(v);
  return true;
}

bool validPiecePos(const int q, const int r, const int level) {
  if (q < -120 || q > 120 || r < -120 || r > 120) return false;
  if (level < hive::kInReserve || level >= hive::kMaxStack) return false;
  return true;
}

}  // namespace

Record recordAfterLink(const Record& counted, const Record& onCard) {
  const int memTotal = counted.wins + counted.losses + counted.draws;
  const int cardTotal = onCard.wins + onCard.losses + onCard.draws;
  return memTotal >= cardTotal ? counted : onCard;
}

int pack(const Save& save, char* out, const int capacity) {
  if (out == nullptr || capacity < 16) return 0;
  int pos = 0;

  // Checkpoint 1: version, W/L/D stats, settings.
  if (!appendInt(out, capacity, pos, kVersion)) return 0;
  if (!appendInt(out, capacity, pos, save.wins)) return 0;
  if (!appendInt(out, capacity, pos, save.losses)) return 0;
  if (!appendInt(out, capacity, pos, save.draws)) return 0;
  if (!appendInt(out, capacity, pos, static_cast<int>(save.opponent))) return 0;
  if (!appendInt(out, capacity, pos, static_cast<int>(save.level))) return 0;
  if (!appendInt(out, capacity, pos, static_cast<int>(save.playAs))) return 0;

  // Checkpoint 2: last finished board ornament.
  if (!appendInt(out, capacity, pos, save.hasHistory ? 1 : 0)) return 0;
  if (!appendInt(out, capacity, pos, static_cast<int>(save.lastResult))) return 0;
  for (int i = 0; i < hive::kPieceCount; ++i) {
    if (!appendInt(out, capacity, pos, save.lastPieces[i].q)) return 0;
    if (!appendInt(out, capacity, pos, save.lastPieces[i].r)) return 0;
    if (!appendInt(out, capacity, pos, save.lastPieces[i].level)) return 0;
  }

  // Checkpoint 3: mid-game auto-save.
  if (!appendInt(out, capacity, pos, save.inProgress ? 1 : 0)) return 0;
  if (save.inProgress) {
    if (!appendInt(out, capacity, pos, static_cast<int>(save.seat))) return 0;
    for (int i = 0; i < hive::kPieceCount; ++i) {
      if (!appendInt(out, capacity, pos, save.game.pieces[i].q)) return 0;
      if (!appendInt(out, capacity, pos, save.game.pieces[i].r)) return 0;
      if (!appendInt(out, capacity, pos, save.game.pieces[i].level)) return 0;
    }
    if (!appendInt(out, capacity, pos, save.game.toMove)) return 0;
    if (!appendInt(out, capacity, pos, save.game.winner)) return 0;
    if (!appendInt(out, capacity, pos, save.game.whiteTurns)) return 0;
    if (!appendInt(out, capacity, pos, save.game.blackTurns)) return 0;
    if (!appendInt(out, capacity, pos, save.game.ply)) return 0;
    if (!appendInt(out, capacity, pos, save.game.lastFromQ)) return 0;
    if (!appendInt(out, capacity, pos, save.game.lastFromR)) return 0;
    if (!appendInt(out, capacity, pos, save.game.lastToQ)) return 0;
    if (!appendInt(out, capacity, pos, save.game.lastToR)) return 0;
    if (!appendInt(out, capacity, pos, save.game.lastPiece)) return 0;
    if (!appendInt(out, capacity, pos, save.game.lastWasPlace)) return 0;
    if (!appendInt(out, capacity, pos, save.game.historyCount)) return 0;
    if (!appendInt(out, capacity, pos, save.game.historyHead)) return 0;
    for (int i = 0; i < save.game.historyCount && i < hive::kRepetitionHistory; ++i) {
      if (!appendUint(out, capacity, pos, save.game.history[i])) return 0;
    }
  }

  if (pos + 2 > capacity) return 0;
  out[pos++] = '\n';
  out[pos] = '\0';
  return pos;
}

bool unpack(const char* text, Save& save) {
  if (text == nullptr) return false;
  const char* p = text;

  Save parsed;
  int version = 0;
  int wins = 0, losses = 0, draws = 0;
  int opponent = 0, level = 0, playAs = 0;

  if (!readInt(p, version) || version != kVersion) return false;
  if (!readInt(p, wins) || !readInt(p, losses) || !readInt(p, draws)) return false;
  if (!readInt(p, opponent) || !readInt(p, level) || !readInt(p, playAs)) return false;

  if (wins < 0 || losses < 0 || draws < 0) return false;
  parsed.wins = wins;
  parsed.losses = losses;
  parsed.draws = draws;
  parsed.opponent = (opponent == static_cast<int>(hive::Opponent::Human)) ? hive::Opponent::Human
                                                                           : hive::Opponent::Computer;
  if (level >= 0 && level < static_cast<int>(hive::Level::Count_)) {
    parsed.level = static_cast<hive::Level>(level);
  } else {
    parsed.level = hive::Level::Medium;
  }
  parsed.playAs = (playAs == hive::kBlack) ? hive::kBlack : hive::kWhite;

  // Checkpoint 2: ornament (optional if older/short save).
  int hasHist = 0;
  int lastRes = 0;
  if (readInt(p, hasHist) && readInt(p, lastRes)) {
    hive::PiecePos histPieces[hive::kPieceCount];
    bool histOk = true;
    for (int i = 0; i < hive::kPieceCount; ++i) {
      int q = 0, r = 0, lvl = 0;
      if (!readInt(p, q) || !readInt(p, r) || !readInt(p, lvl) || !validPiecePos(q, r, lvl)) {
        histOk = false;
        break;
      }
      histPieces[i] = hive::PiecePos{static_cast<int8_t>(q), static_cast<int8_t>(r), static_cast<int8_t>(lvl)};
    }
    if (histOk) {
      parsed.hasHistory = (hasHist != 0);
      parsed.lastResult = (lastRes == kLastWin || lastRes == kLastDraw) ? static_cast<uint8_t>(lastRes) : kLastLoss;
      for (int i = 0; i < hive::kPieceCount; ++i) parsed.lastPieces[i] = histPieces[i];
    } else {
      save = parsed;
      return true;
    }
  } else {
    save = parsed;
    return true;
  }

  // Checkpoint 3: mid-game auto-save (optional).
  int inProg = 0;
  if (readInt(p, inProg) && inProg != 0) {
    int seat = 0;
    hive::Game g;
    hive::reset(g);
    bool ok = readInt(p, seat);
    for (int i = 0; ok && i < hive::kPieceCount; ++i) {
      int q = 0, r = 0, lvl = 0;
      if (!readInt(p, q) || !readInt(p, r) || !readInt(p, lvl) || !validPiecePos(q, r, lvl)) {
        ok = false;
        break;
      }
      g.pieces[i] = hive::PiecePos{static_cast<int8_t>(q), static_cast<int8_t>(r), static_cast<int8_t>(lvl)};
    }
    int toMove = 0, winner = 0, wTurns = 0, bTurns = 0, ply = 0;
    int lfQ = 0, lfR = 0, ltQ = 0, ltR = 0, lPiece = 0, lPlace = 0, hCount = 0, hHead = 0;
    if (ok && readInt(p, toMove) && readInt(p, winner) && readInt(p, wTurns) && readInt(p, bTurns) &&
        readInt(p, ply) && readInt(p, lfQ) && readInt(p, lfR) && readInt(p, ltQ) && readInt(p, ltR) &&
        readInt(p, lPiece) && readInt(p, lPlace) && readInt(p, hCount) && readInt(p, hHead)) {
      if ((toMove != hive::kWhite && toMove != hive::kBlack) ||
          (winner != hive::kOngoing && winner != hive::kWhite && winner != hive::kBlack && winner != hive::kDraw) ||
          wTurns < 0 || wTurns > 255 || bTurns < 0 || bTurns > 255 || ply < 0 || ply > 65535 ||
          hCount < 0 || hCount > hive::kRepetitionHistory || hHead < 0 || hHead >= hive::kRepetitionHistory) {
        ok = false;
      } else {
        g.toMove = static_cast<uint8_t>(toMove);
        g.winner = static_cast<uint8_t>(winner);
        g.whiteTurns = static_cast<uint8_t>(wTurns);
        g.blackTurns = static_cast<uint8_t>(bTurns);
        g.ply = static_cast<uint16_t>(ply);
        g.lastFromQ = static_cast<int8_t>(lfQ);
        g.lastFromR = static_cast<int8_t>(lfR);
        g.lastToQ = static_cast<int8_t>(ltQ);
        g.lastToR = static_cast<int8_t>(ltR);
        g.lastPiece = (lPiece >= 0 && lPiece < hive::kPieceCount) ? static_cast<uint8_t>(lPiece) : hive::kNoPiece;
        g.lastWasPlace = (lPlace >= 0 && lPlace <= hive::kMovePass) ? static_cast<uint8_t>(lPlace) : hive::kMovePass;
        g.historyCount = static_cast<uint8_t>(hCount);
        g.historyHead = static_cast<uint8_t>(hHead);
        for (int i = 0; i < hCount; ++i) {
          uint32_t hv = 0;
          if (!readUint(p, hv)) {
            ok = false;
            break;
          }
          g.history[i] = hv;
        }
      }
      if (ok) {
        parsed.inProgress = true;
        parsed.seat = (seat == hive::kBlack) ? hive::kBlack : hive::kWhite;
        parsed.game = g;
      }
    }
  }

  save = parsed;
  return true;
}

}  // namespace hivesave

// Wire-state round-trip and hostile-link soak test for Hive Play Nearby.

#include <cstdio>
#include <cstring>
#include <vector>

#include "FakeLink.h"
#include "HiveCore.h"
#include "LinkPlay.h"

#ifdef HIVE_STUB_RADIO
namespace linkplay {
Radio::~Radio() = default;
bool Radio::begin() { return false; }
void Radio::end() {}
bool Radio::send(const Address&, const uint8_t*, size_t) { return false; }
bool Radio::receive(Address&, uint8_t*, size_t, size_t&) { return false; }
}  // namespace linkplay
#endif

namespace {

int checksRun = 0;
int checksFailed = 0;

void check(const bool condition, const char* what, const int line) {
  ++checksRun;
  if (condition) return;
  ++checksFailed;
  std::printf("FAIL test_hivelink.cpp:%d  %s\n", line, what);
}

#define CHECK(expr) check((expr), #expr, __LINE__)

using namespace linkplay;
using namespace linktest;
using Phase = PlayBase::Phase;

uint32_t rng = 0x51A7F00Du;
uint32_t nextRandom() {
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return rng;
}

struct Device {
  Device(Medium& medium, const uint8_t last) : transport(medium, addressOf(last)), play(&transport) {}

  FakeTransport transport;
  Play<hive::Game> play;
  hive::Game game{};
  uint8_t seat = hive::kWhite;
  int moves = 0;
  bool refused = false;
  bool sawTheEnd = false;
  int endingsCounted = 0;

  bool start() { return play.start(GameId::Hive, nullptr); }

  void pump(const uint32_t nowMs) {
    const Phase phase = play.update(nowMs);

    if (play.takeMatchStart()) {
      seat = play.goesFirst() ? hive::kWhite : hive::kBlack;
      hive::reset(game);
      moves = 0;
      sawTheEnd = false;
    }

    hive::Game incoming{};
    if (play.takeOpponent(incoming)) {
      game = incoming;
      if (hive::over(game) && !sawTheEnd) {
        sawTheEnd = true;
        ++endingsCounted;
      }
    }

    if (phase != Phase::YourTurn) return;
    if (hive::over(game)) return;

    hive::Move all[hive::kMaxMoves];
    const int n = hive::generateMoves(game, all);
    if (n <= 0) return;

    // Prefer moves near opponent's Queen so games finish quickly during soak.
    int chosen = static_cast<int>(nextRandom() % static_cast<uint32_t>(n));
    const hive::PiecePos& oppQ = game.pieces[hive::queenId(hive::other(game.toMove))];
    if (oppQ.level >= 0) {
      for (int i = 0; i < n; ++i) {
        if (all[i].isPlace != hive::kMovePass &&
            hive::hexDist(all[i].toQ, all[i].toR, oppQ.q, oppQ.r) == 1) {
          chosen = i;
          break;
        }
      }
    }

    if (!hive::applyMove(game, all[chosen])) refused = true;
    ++moves;
    if (hive::over(game) && !sawTheEnd) {
      sawTheEnd = true;
      ++endingsCounted;
    }
    if (!play.play(game)) refused = true;
  }
};

void run(Medium& medium, std::vector<Device*>& devices, const uint32_t durationMs) {
  const uint32_t until = medium.nowMs + durationMs;
  while (medium.nowMs < until) {
    for (Device* d : devices) d->pump(medium.nowMs);
    medium.collect();
    medium.nowMs += 10;
  }
}

void testWireStateRoundTrip() {
  CHECK(sizeof(hive::Game) <= kMaxPayloadBytes);
  CHECK(std::is_trivially_copyable<hive::Game>::value);
  CHECK(std::has_unique_object_representations<hive::Game>::value);

  hive::Game g;
  hive::reset(g);
  CHECK(hive::applyMove(g, hive::Move::place(hive::kWhiteQueen, 0, 0)));
  CHECK(hive::applyMove(g, hive::Move::place(hive::kBlackQueen, 1, 0)));
  CHECK(hive::applyMove(g, hive::Move::place(1, -1, 0)));
  CHECK(hive::applyMove(g, hive::Move::place(12, 2, 0)));
  CHECK(hive::applyMove(g, hive::Move::slide(1, 0, 0)));  // Beetle climb!

  hive::Game wireCopy;
  std::memcpy(&wireCopy, &g, sizeof(hive::Game));
  CHECK(std::memcmp(&wireCopy, &g, sizeof(hive::Game)) == 0);
  CHECK(hive::stackHeight(wireCopy, 0, 0) == 2);
  CHECK(hive::topPieceAt(wireCopy, 0, 0) == 1);
  CHECK(wireCopy.toMove == g.toMove);
  CHECK(wireCopy.ply == g.ply);
}

void testHostileLinkSoak() {
  Medium medium;
  medium.lossPercent = 25;
  medium.duplicatePercent = 20;
  medium.maxJitterMs = 60;

  Device a(medium, 1);
  Device b(medium, 2);
  CHECK(a.start());
  CHECK(b.start());
  std::vector<Device*> devices = {&a, &b};

  run(medium, devices, 180000);

  CHECK(!a.refused);
  CHECK(!b.refused);
  CHECK(a.seat != b.seat);
  CHECK(a.moves > 0 && b.moves > 0);
  // Both devices agree byte-for-byte on the entire Hive state.
  CHECK(std::memcmp(&a.game, &b.game, sizeof(hive::Game)) == 0);
  CHECK(hive::over(a.game));
  CHECK(hive::over(b.game));
  CHECK(a.endingsCounted == 1);
  CHECK(b.endingsCounted == 1);
}

}  // namespace

int main() {
  testWireStateRoundTrip();
  testHostileLinkSoak();
  std::printf("test_hivelink: %d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}

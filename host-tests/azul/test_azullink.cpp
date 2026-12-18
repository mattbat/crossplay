// Wire-state round-trip & hostile LinkPlay soak for Azul.
// Plays complete multi-round 2-player Azul matches through real
// linkplay::Play<azul::Game> over a Medium that drops, duplicates, and reorders.

#include <cstdio>
#include <cstring>

#include "../../src/apps_local/azul/AzulAi.h"
#include "../../src/apps_local/azul/AzulCore.h"
#include "../../src/apps_local/link/LinkPlay.h"
#include "../link/FakeLink.h"

#if defined(_WIN32)
// LinkRadio.cpp uses POSIX sockets (<arpa/inet.h>) for the macOS/Linux host
// simulator; this test injects FakeTransport so Radio is never invoked.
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
  checksRun++;
  if (condition) return;
  checksFailed++;
  std::printf("FAIL test_azullink.cpp:%d  %s\n", line, what);
}

#define CHECK(expr) check((expr), #expr, __LINE__)

using namespace linkplay;
using namespace linktest;
using Phase = PlayBase::Phase;

struct Device {
  Device(Medium& medium, const uint8_t last, const uint32_t seedVal)
      : transport(medium, addressOf(last)), play(&transport), seed(seedVal), aiRng(seedVal ^ 0x13579BDFu) {}

  FakeTransport transport;
  Play<azul::Game> play;
  azul::Game game{};
  int seat = 0;
  uint32_t seed = 1;
  uint32_t aiRng = 1;
  bool refused = false;
  int movesSent = 0;
  int dealsSent = 0;
  int passesSent = 0;

  uint32_t nextSeed() {
    seed = seed * 1664525u + 1013904223u;
    return seed == 0 ? 1u : seed;
  }

  bool start() { return play.start(GameId::Azul, nullptr); }

  void pump(const uint32_t nowMs) {
    play.update(nowMs);

    if (play.takeMatchStart()) {
      seat = play.goesFirst() ? 0 : 1;
      azul::newGame(game, nextSeed(), 0);
      if (play.goesFirst()) {
        if (!play.play(game)) refused = true;
      }
    }

    azul::Game incoming{};
    if (play.takeOpponent(incoming)) {
      game = incoming;
    }

    if (play.phase() != Phase::YourTurn) return;

    const azul::LinkAction act = azul::linkAction(game, seat, true);
    switch (act) {
      case azul::LinkAction::Wait:
        return;
      case azul::LinkAction::Pass:
        if (!play.play(game)) refused = true;
        passesSent++;
        return;
      case azul::LinkAction::Deal:
        if (!azul::dealNextRound(game)) refused = true;
        if (!play.play(game)) refused = true;
        dealsSent++;
        return;
      case azul::LinkAction::Move: {
        azul::Move mv{};
        if (!azul::chooseAiMove(game, azul::Difficulty::Medium, aiRng, mv)) {
          refused = true;
          return;
        }
        if (!azul::applyMove(game, mv)) {
          refused = true;
          return;
        }
        if (!play.play(game)) refused = true;
        movesSent++;
        return;
      }
    }
  }
};

void testWireRoundTrip() {
  azul::Game original{};
  azul::newGame(original, 98765u, 0);
  uint8_t wire[sizeof(azul::Game)] = {};
  std::memcpy(wire, &original, sizeof(azul::Game));
  azul::Game restored{};
  std::memcpy(&restored, wire, sizeof(azul::Game));
  CHECK(std::memcmp(&original, &restored, sizeof(azul::Game)) == 0);
  CHECK(sizeof(azul::Game) <= kMaxPayloadBytes);
}

void testHostileLinkSoak() {
  int totalPasses = 0;
  int totalDeals = 0;

  for (int match = 0; match < 8; ++match) {
    Medium medium;
    medium.random = 100u + static_cast<uint32_t>(match * 53);
    medium.lossPercent = 20;
    medium.duplicatePercent = 20;
    medium.maxJitterMs = 60;

    Device a(medium, 1, 2000u + static_cast<uint32_t>(match * 17));
    Device b(medium, 2, 3000u + static_cast<uint32_t>(match * 29));
    CHECK(a.start());
    CHECK(b.start());

    uint32_t now = 100;
    bool finished = false;
    for (int tick = 0; tick < 60000; ++tick) {
      now += 25;
      medium.nowMs = now;
      a.pump(now);
      b.pump(now);
      if (a.game.currentPhase() == azul::Phase::GameOver && b.game.currentPhase() == azul::Phase::GameOver) {
        finished = true;
        break;
      }
    }

    CHECK(finished);
    CHECK(!a.refused);
    CHECK(!b.refused);
    CHECK(a.seat != b.seat);
    CHECK(std::memcmp(&a.game, &b.game, sizeof(azul::Game)) == 0);
    CHECK(azul::tilesConserved(a.game));
    CHECK(a.game.winner == 0 || a.game.winner == 1 || a.game.winner == azul::kWinnerDraw);
    CHECK(a.movesSent > 0 && b.movesSent > 0);
    totalPasses += a.passesSent + b.passesSent;
    totalDeals += a.dealsSent + b.dealsSent;
  }

  // Verify the soak actually exercised round deals and turn-handback passes.
  CHECK(totalDeals >= 16);
  CHECK(totalPasses >= 8);
}

}  // namespace

int main() {
  testWireRoundTrip();
  testHostileLinkSoak();

  std::printf("%d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}

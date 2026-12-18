#!/bin/sh
# Builds and runs the Hive core rules, AI soak, save, link soak, and screen tests.
#
#   host-tests/hive/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-hive-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

HIVE=../../src/apps_local/hive
LINK=../../src/apps_local/link
SDK=../../freeink-sdk/libs/ui/FreeInkUI
ICONS=../../freeink-sdk/libs/assets/Icons

# 1. Core rules, AI self-play soak, and save round-trip.
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I"$HIVE" \
  test_hive.cpp "$HIVE/HiveCore.cpp" "$HIVE/HiveAi.cpp" "$HIVE/HiveSave.cpp" \
  -o "$BUILD_DIR/test_hive"
"$BUILD_DIR/test_hive"

# 2. Wire-state round-trip & hostile link soak.
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*) RADIO_ARG="-DHIVE_STUB_RADIO" ;;
  *) RADIO_ARG="$LINK/LinkRadio.cpp" ;;
esac
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I"$HIVE" -I"$LINK" -I../link \
  test_hivelink.cpp "$HIVE/HiveCore.cpp" \
  "$LINK/LinkProtocol.cpp" "$LINK/LinkSession.cpp" $RADIO_ARG "$LINK/LinkPlay.cpp" \
  -o "$BUILD_DIR/test_hivelink"
"$BUILD_DIR/test_hivelink"

# 3. Freestanding screen rendering & hit-testing (no src/ or Arduino).
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -Wno-comment \
  -I"$SDK/include" -I"$ICONS/include" \
  "$SDK/src/FreeInkUI.cpp" \
  "$HIVE/HiveCore.cpp" "$HIVE/HiveScreens.cpp" \
  "$LINK/LinkScreens.cpp" ../../src/apps_local/player/PlayerAvatar.cpp ../../src/apps_local/player/PlayerName.cpp \
  test_hivescreens.cpp -o "$BUILD_DIR/test_hivescreens"
"$BUILD_DIR/test_hivescreens"

#!/bin/sh
# Builds and runs the Azul host tests (rules, AI, save, LinkPlay soak, screens).
#
#   host-tests/azul/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-azul-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

SRC=../../src/apps_local/azul
LINK=../../src/apps_local/link
PLAYER=../../src/apps_local/player
SDK=../../freeink-sdk/libs/ui/FreeInkUI
ICONS=../../freeink-sdk/libs/assets/Icons

"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 \
  "$SRC/AzulCore.cpp" "$SRC/AzulAi.cpp" "$SRC/AzulSave.cpp" \
  test_azul.cpp -o "$BUILD_DIR/test_azul"
"$BUILD_DIR/test_azul"

RADIO_SRC="$LINK/LinkRadio.cpp"
case "$(uname -s 2>/dev/null || true)" in
  MINGW*|MSYS*|CYGWIN*) RADIO_SRC="" ;;
esac

"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 \
  "$LINK/LinkProtocol.cpp" "$LINK/LinkSession.cpp" $RADIO_SRC "$LINK/LinkPlay.cpp" \
  "$SRC/AzulCore.cpp" "$SRC/AzulAi.cpp" \
  test_azullink.cpp -o "$BUILD_DIR/test_azullink"
"$BUILD_DIR/test_azullink"

"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -Wno-comment -O2 \
  -I"$SDK/include" -I"$ICONS/include" \
  "$SDK/src/FreeInkUI.cpp" \
  "$PLAYER/PlayerAvatar.cpp" "$PLAYER/PlayerName.cpp" \
  "$LINK/LinkScreens.cpp" \
  "$SRC/AzulCore.cpp" "$SRC/AzulScreens.cpp" \
  test_azulscreens.cpp -o "$BUILD_DIR/test_azulscreens"
"$BUILD_DIR/test_azulscreens"

#!/usr/bin/env bash
# Recompiles a disc with ps2-native-recomp into a native Windows build. The disc image is only read.
# Usage (Git Bash):  bash native/port.sh ce|xl|dw4|emp [extra port.sh options]     Log: native/port-<game>.log
# ce is the Complete Edition: Xtreme Legends with the raised limits built in (native/mods/build_mods.py), xl the game as it is on the disc.
set -uo pipefail
. "$(dirname "${BASH_SOURCE[0]}")/env.sh"
game="${1:?ce, xl, dw4 or emp}"; shift
case "$game" in
  ce) iso="$XL_ISO"; name=dw4ce ;;
  xl) iso="$XL_ISO"; name=dw4xl ;;
  dw4) iso="$DW4_ISO"; name=dw4 ;;
  emp) iso="$EMP_ISO"; name=dw4emp ;;
  emp0) iso="$EMP_ISO"; name=dw4emp0 ;;  # Empires as it is on the disc, to compare with
  *) echo "unknown game $game (use ce, xl, dw4 or emp)" >&2; exit 2 ;;
esac
log="$DW4_NATIVE/port-$game.log"
{
  echo "== toolchain: $(command -v clang++) | $(cmake --version | head -1) | ninja $(ninja --version) | $(python --version) | PS2_JOBS=$PS2_JOBS"
  echo "== started $(date '+%Y-%m-%d %H:%M:%S')"
  python -I "$DW4_NATIVE/game.py" "$game" || exit 1  # everything the translation needs from the disc
  # The Complete Edition has Empires' program built in as well, once port.sh emp has translated it (runtime/include/ps2/programs.hpp)
  if [ "$game" = ce ] && [ -f "$R/generated/dw4emp/table.cpp" ]; then
    export PS2_SECOND_GENERATED="$(windows_path "$R/generated/dw4emp")" PS2_SECOND_NAME=prog_SLUS_209_38
  fi
  cd "$R" && bash scripts/port.sh "$name" "$iso" --native-only "$@"
  code=$?
  echo "== finished $(date '+%Y-%m-%d %H:%M:%S') with exit code $code"
  exit $code
} > "$log" 2>&1

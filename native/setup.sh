#!/usr/bin/env bash
# Everything from the discs to the finished game: bash native/setup.sh [disc image or folder with them] ...
# Without anything named it uses the discs found last time (discs.txt), else it looks beside this project. What is done already is not
# done again, so it can be stopped and started at any time. The discs are only read. Lines that begin with "==" are the steps.
set -uo pipefail
. "$(dirname "${BASH_SOURCE[0]}")/env.sh"
stop() { echo; echo "$1"; exit 1; }
for tool in clang++ cmake ninja python; do
  command -v $tool > /dev/null || stop "$tool is missing. Run first: powershell -ExecutionPolicy Bypass -File native\\ps2-native-recomp\\scripts\\portable.ps1"
done

echo "== 1 of 4: the discs"
if [ $# -gt 0 ] || [ ! -f "$DW4_NATIVE/discs.txt" ]; then
  [ $# -gt 0 ] || set -- "$(windows_path "$DW4_ROOT")"
  python -I "$DW4_NATIVE/discs.py" find "$DW4_NATIVE" "$@" || stop "Dynasty Warriors 4 and Xtreme Legends are both needed. Name the folder they are in: bash native/setup.sh \"D:/My games\""
fi
python -I "$DW4_NATIVE/discs.py" plain "$DW4_NATIVE" "$(windows_path "$DW4_NATIVE/discs")" || stop "A .chd file could not be unpacked."
python -I "$DW4_NATIVE/discs.py" unpack "$DW4_NATIVE" "$DW4_ROOT/extracted" || stop "The discs could not be unpacked."
. "$DW4_NATIVE/env.sh"
have_empires=0; [ ! -f "$EMP_ISO" ] || have_empires=1

port() {  # <what for the player> <game> <options>
  echo "$1"; local game=$2; shift 2
  bash "$DW4_NATIVE/port.sh" "$game" "$@" && return
  tail -n 15 "$DW4_NATIVE/port-$game.log"; stop "This step did not work. The whole log is in native/port-$game.log"
}
if [ $have_empires = 1 ]; then port "== 2 of 4: Empires, from machine code to C++" emp --translate-only
else echo "== 2 of 4: skipped, no disc of Empires"; fi
port "== 3 of 4: Dynasty Warriors 4 and Xtreme Legends, and the build (several minutes)" ce --no-explore
mkdir -p "$DW4_NATIVE/saves"
[ -f "$R/build/native-dw4ce/ps2run.exe" ] || stop "The build ended without a game. The whole log is in native/port-ce.log"
echo "== 4 of 4: done. Start the game with \"Play DW4 Complete Edition.cmd\""

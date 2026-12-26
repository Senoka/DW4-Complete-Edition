# Source this in Git Bash before running anything under native/:  . ./env.sh
# Finds the build tools, for this shell only, and the discs (discs.txt, which discs.py writes).
DW4_NATIVE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DW4_ROOT="$(cd "$DW4_NATIVE/.." && pwd)"
R="$DW4_NATIVE/ps2-native-recomp"
# local.sh: what is only true on one PC (where its tools are, how many cores to use). It is not part of the public files.
if [ -f "$DW4_NATIVE/local.sh" ]; then . "$DW4_NATIVE/local.sh"
elif [ -d "$R/tools/portable/llvm-mingw/bin" ]; then  # what scripts/portable.ps1 has fetched
  tools="$R/tools/portable"
  export PATH="$tools/llvm-mingw/bin:$tools/cmake/bin:$tools/ninja:$tools/python:$tools/mingit/cmd:$tools/mingit/usr/bin:$PATH:$tools/busybox"
fi
# D:/folder for a program of Windows (the small Git that portable.ps1 fetches has no cygpath)
windows_path() {
  if command -v cygpath > /dev/null; then cygpath -m "$1"; else printf '%s\n' "$1" | sed -E 's,^/([A-Za-z])(/|$),\U\1:/,'; fi
}
# lets git work on a drive that records no file owner (exFAT)
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=safe.directory GIT_CONFIG_VALUE_0='*'
export PYTHONNOUSERSITE=1
# Windows runs programs without a window in front slowly (EcoQoS); without this the tests take up to five times as long.
# The two helper threads are what the launcher uses too.
export PS2_QOS="${PS2_QOS:-1}" PS2_TILE_THREAD="${PS2_TILE_THREAD:-1}" PS2_GPU_SUBMIT_THREAD="${PS2_GPU_SUBMIT_THREAD:-1}"
# compilers at once: half of the processor's threads, so that the PC stays usable
if [ -z "${PS2_JOBS:-}" ]; then PS2_JOBS=$(( ${NUMBER_OF_PROCESSORS:-4} / 2 )); [ "$PS2_JOBS" -ge 1 ] || PS2_JOBS=1; fi
export PS2_JOBS
# the disc images: beside the project, or one folder up (the folder that holds the game and the work)
[ -f "$DW4_ROOT/Dynasty Warriors 4 - Xtreme Legends (USA).iso" ] && DW4_DISCS="$DW4_ROOT" || DW4_DISCS="$DW4_ROOT/.."
XL_ISO="$DW4_DISCS/Dynasty Warriors 4 - Xtreme Legends (USA).iso"
DW4_ISO="$DW4_DISCS/Dynasty Warriors 4 (USA).iso"
EMP_ISO="$DW4_DISCS/Dynasty Warriors 4 - Empires (USA).iso"
if [ -f "$DW4_NATIVE/discs.txt" ]; then
  while IFS='=' read -r key value; do
    case "$key" in XL) XL_ISO="$value" ;; DW4) DW4_ISO="$value" ;; EMPIRES) EMP_ISO="$value" ;; esac
  done < "$DW4_NATIVE/discs.txt"
fi

#!/usr/bin/env bash
# Rebuilds the runtime and the game programs after a change in native/ps2-native-recomp (runtime or host). Usage: bash native/rebuild.sh [ce] [xl] [dw4]
set -euo pipefail
. "$(dirname "${BASH_SOURCE[0]}")/env.sh"
[ $# -gt 0 ] || set -- ce
for d in "$R"/build/runtime-native-*/; do ninja -C "$d" -j"$PS2_JOBS" ps2runtime | grep -E "error|warning: unused|FAILED|Linking|no work" || true; done
for g in "$@"; do
  case "$g" in ce) name=dw4ce ;; xl) name=dw4xl ;; dw4) name=dw4 ;; emp) name=dw4emp ;; emp0) name=dw4emp0 ;; *) echo "ce, xl, dw4 or emp" >&2; exit 2 ;; esac
  ninja -C "$R/build/native-$name" -j"$PS2_JOBS" ps2run > "$DW4_NATIVE/rebuild-$g.log" 2>&1 || { grep -E "error|FAILED" "$DW4_NATIVE/rebuild-$g.log" | head -20; exit 1; }
  tail -1 "$DW4_NATIVE/rebuild-$g.log" | cut -c1-160
done

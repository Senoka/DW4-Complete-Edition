# play_build.sh <file to write>: "Play DW4 Complete Edition.exe" from play.cpp and play.rc, with nothing in it that depends on this PC or the time
. "$(dirname "${BASH_SOURCE[0]}")/../env.sh"; out="$(cygpath -ma "$1")"; cd "$DW4_NATIVE/launcher"; mkdir -p ../dev/build; r=../dev/build/play_rc.o
windres play.rc -O coff -o $r && clang++ -Os -s -std=c++20 -Wall -Wextra -static -municode -mwindows -ffile-prefix-map="$(cygpath -m "$PWD")"=play -Wl,--no-insert-timestamp play.cpp $r -o "$out" -lshell32

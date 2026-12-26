#!/bin/bash
# Arguments go to configure.py.
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cd "$dir"
python3 "$root/configure.py" --sm-path="$root/sourcemod" --mms-path="$root/metamod-source" --hl2sdk-path="$root/hl2sdk-csgo" \
	--enable-optimize --enable-tests "$@"
ambuild
LD_LIBRARY_PATH="$root/hl2sdk-csgo/lib/linux" tests/bsppeek_test/linux-x86/bsppeek_test "$root/gamedata/bsppeek.games.txt"

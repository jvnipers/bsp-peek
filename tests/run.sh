#!/bin/bash
# Arguments go to configure.py. On Windows (Git Bash, PYTHON=python) only collide_test.
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
dir=$(mktemp -d)
trap 'cd /; rm -rf "$dir"' EXIT
cd "$dir"
"${PYTHON:-python3}" "$root/configure.py" --sm-path="$root/sourcemod" --mms-path="$root/metamod-source" --hl2sdk-path="$root/hl2sdk-csgo" \
	--enable-optimize --enable-tests "$@"
ambuild
tests/bsppeek_collide_test/*-x86/bsppeek_collide_test
[ "$(uname -s)" = Linux ] || exit 0
for name in bsppeek_test bsppeek_catch_test bsppeek_native_test; do
	LD_LIBRARY_PATH="$root/hl2sdk-csgo/lib/linux" tests/$name/linux-x86/$name "$root/gamedata/bsppeek.games.txt"
done

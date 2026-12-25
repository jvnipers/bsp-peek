#!/bin/sh
# A release zip's files into <dir>: stage.sh <built .so or .dll> <dir>. For make release and CI.
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
sm=$2/addons/sourcemod
mkdir -p "$sm/extensions" "$sm/gamedata" "$sm/scripting/include"
cp "$1" "$sm/extensions/"
cp "$root"/gamedata/*.txt "$sm/gamedata/"
cp -r "$root"/include/* "$sm/scripting/include/"
cp "$root/LICENSE.txt" "$sm/bsppeek-LICENSE.txt"

#!/bin/bash
# tools/sigcheck.py on CS:GO's engine binaries, fetched from Steam (app 740, no account). By hand, after a gamedata edit.
# They stay in a temporary folder, which goes with the container in docker.
set -e
root=$(cd "$(dirname "$0")/.." && pwd)

# The last CS:GO build (1.38.8.1, 2023-10-12), which the gamedata is for.
manifest=6998097922547485721
version=3.4.0
sha256=a999dec66b4850fc961bd50366696d23c2d0fad7b18790e6a5647b2f19097a53

cd "$(mktemp -d)"
echo "sigcheck: in $PWD"
curl -fsSL --retry 3 -o dd.zip "https://github.com/SteamRE/DepotDownloader/releases/download/DepotDownloader_$version/DepotDownloader-linux-x64.zip"
echo "$sha256  dd.zip" | sha256sum -c --quiet
python3 -I -m zipfile -e dd.zip dd
chmod +x dd/DepotDownloader
printf 'bin/engine.%s\n' so dll >files.txt
DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 dd/DepotDownloader -app 740 -depot 740 -manifest $manifest -filelist files.txt -dir csgo
python3 -I "$root/tools/sigcheck.py" "$root/gamedata/bsppeek.games.txt" csgo/bin/engine.so csgo/bin/engine.dll

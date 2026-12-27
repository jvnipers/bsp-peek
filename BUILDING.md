# Building BSP-Peek

## Requirements

- git and make (on Windows, from Git Bash, cmd or PowerShell: outside Git Bash make reruns itself in it)
- Docker, or Python 3.9+ with AMBuild 2.2+ and:
  - **Windows**: Visual Studio Build Tools 2019+
  - **Linux**: gcc with `g++-multilib`, or clang with `libc6-dev:i386 libstdc++-<ver>-dev:i386`

## Make

```bash
git clone https://github.com/jvnipers/bsp-peek
cd bsp-peek
make
```

`make` runs `setup`, `build` and `release`:

| Target          | Does                                                                                                               |
| --------------- | ------------------------------------------------------------------------------------------------------------------ |
| `make setup`    | hl2sdk-csgo submodule, SourceMod and Metamod:Source (`SM_BRANCH` / `MMS_BRANCH`, default `1.12-dev`)               |
| `make update`   | SourceMod and Metamod:Source to the head of their branch (submodules stay on their pins)                           |
| `make build`    | Linux in Docker if it runs, else natively on Linux (`output/` / `build/`); Windows with MSVC on Windows (`build/`) |
| `make release`  | `dist/bsp-peek-{linux,windows}--sm-<SourceMod version>.zip` from the builds that exist                             |
| `make format`   | clang-format over `extension/` and `tests/` (`CLANG_FORMAT`, else PATH, else Visual Studio's); CI has 22.1.3       |
| `make plugin`   | `include/` against the extension and `scripting/bsppeek_test.sp` (`SPCOMP`, else `spcomp64`), as CI                |
| `make test`     | the tests that need no server, in Docker if it runs, else natively (on Windows one of the four)                    |
| `make sigcheck` | the gamedata's signatures and addresses against CS:GO's engine binaries, fetched from Steam: after a gamedata edit |
| `make docs`     | broken links and anchors in the Markdown files: the docs check CI runs                                             |

A release's version is its git tag.

`make setup` fetches only what the build reads, shallow and sparse, and never pulls what is already there.
`git -C <dir> sparse-checkout disable` gives a sparse checkout its whole tree.

## Without make

```bash
git clone --recursive https://github.com/jvnipers/bsp-peek
cd bsp-peek
git clone --depth 1 --branch 1.12-dev https://github.com/alliedmodders/sourcemod
git -C sourcemod submodule update --init --depth 1 public/amtl sourcepawn hl2sdk-manifests
git clone --depth 1 --branch 1.12-dev https://github.com/alliedmodders/metamod-source

# Docker (Linux):
docker compose run --rm build

# Native:
mkdir -p build && cd build
python ../configure.py --enable-optimize --targets=x86
ambuild
```

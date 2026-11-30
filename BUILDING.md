# Building BSP-Peek

## Make

```bash
git clone https://github.com/jvnipers/bsp-peek
cd bsp-peek
make
```

`make` runs, in order:

- `make setup`: the hl2sdk-csgo submodule shallow and sparse at its pinned commit (`public/` and the libraries the build links),
  and SourceMod and Metamod:Source cloned the same way at the repo root if missing (`SM_BRANCH` / `MMS_BRANCH`, default `1.12-dev`; never pulled).
  A submodule already checked out is left as it is; `git -C <submodule> sparse-checkout disable` gives a sparse one its whole tree.
- `make build`: Linux in Docker if it runs, else natively on a Linux host (`output/` / `build/`); Windows with MSVC on a Windows host (`build/`, `build-windows.cmd`)
- `make release`: `dist/bsp-peek-linux--sm-<major.minor>.zip` and `bsp-peek-windows--sm-<major.minor>.zip` (the SourceMod checkout's version), in the `addons/sourcemod` layout, from the builds that exist.

`make format` runs clang-format (`.clang-format`) over `extension/`: `CLANG_FORMAT=<path>`, else the one on PATH, else Visual Studio's C++ Clang tools.

On Windows it runs under Git Bash's `sh`.

## Sources

Without make: the repo cloned recursively (with submodules), SourceMod and Metamod:Source cloned at the repo root:

```bash
git clone --recursive https://github.com/jvnipers/bsp-peek
cd bsp-peek
git clone --depth 1 --branch 1.12-dev https://github.com/alliedmodders/sourcemod
git -C sourcemod submodule update --init --depth 1 public/amtl sourcepawn hl2sdk-manifests
git clone --depth 1 --branch 1.12-dev https://github.com/alliedmodders/metamod-source
```

## Docker

```bash
docker compose run --rm build
```

## Native

```bash
mkdir -p build && cd build
python ../configure.py --enable-optimize --targets=x86
ambuild
```

Required toolchain:

- **Windows**: Visual Studio Build Tools 2019+
- **Linux**: clang or gcc, with 32-bit libc and libstdc++ dev packages (`g++-multilib`, or `libc6-dev:i386 libstdc++-<ver>-dev:i386`)
- Both: Python 3.9+ and AMBuild 2.2+

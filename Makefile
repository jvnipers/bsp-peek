# make            setup, build, release
# make setup      hl2sdk-csgo submodule; SourceMod and Metamod:Source cloned into the repo root if missing (never pulled)
# make build      Linux in docker if it runs, else natively on a Linux host; Windows natively (MSVC) on a Windows host
# make release    dist/bsp-peek-<platform>--sm-<SourceMod major.minor>.zip from the builds that exist, as CI's release job packs them
# make format     clang-format -i on extension/ (CLANG_FORMAT, else PATH, else Visual Studio's C++ Clang tools)
# Recipes are POSIX sh and GNU make 3.81 (GnuWin32's make on Windows runs them in Git Bash's sh).

SM_BRANCH ?= 1.12-dev
MMS_BRANCH ?= 1.12-dev
# The SourceMod submodules the build reads, as CI inits them.
SM_SUBMODULES := public/amtl sourcepawn hl2sdk-manifests

LINUX_DOCKER_SO := output/extension/bsppeek.ext/linux-x86/bsppeek.ext.so
LINUX_NATIVE_SO := build/extension/bsppeek.ext/linux-x86/bsppeek.ext.so
WINDOWS_DLL := build/extension/bsppeek.ext/windows-x86/bsppeek.ext.dll

ifeq ($(OS),Windows_NT)
PYTHON ?= python
else
PYTHON ?= python3
endif

.PHONY: all setup build build-linux build-windows release clean-dist format

all: setup build release

setup:
	git submodule update --init hl2sdk-csgo
	[ -d sourcemod ] || git clone --depth 1 --branch $(SM_BRANCH) https://github.com/alliedmodders/sourcemod
	git -C sourcemod submodule update --init --depth 1 $(SM_SUBMODULES)
	[ -d metamod-source ] || git clone --depth 1 --branch $(MMS_BRANCH) https://github.com/alliedmodders/metamod-source

build: build-linux build-windows

build-linux:
	@if docker info >/dev/null 2>&1; then \
		docker compose run --rm build; \
	elif [ "$$(uname -s)" = Linux ]; then \
		mkdir -p build && cd build && $(PYTHON) ../configure.py --enable-optimize --targets=x86 && ambuild; \
	else \
		echo "build-linux: skipped, docker isn't running and this isn't a Linux host"; \
	fi

build-windows:
ifeq ($(OS),Windows_NT)
	MSYS_NO_PATHCONV=1 cmd.exe /c "$(CURDIR)/build-windows.cmd"
else
	@echo "build-windows: skipped, not a Windows host"
endif

# As CI: addons/sourcemod/{extensions,gamedata,scripting/include} zipped as bsp-peek-<platform>--sm-<label>.zip.
release: clean-dist
	@found=0; smver=$$(cut -d. -f1,2 sourcemod/product.version); \
	for plat in linux windows; do \
		if [ $$plat = linux ]; then \
			bin=$(LINUX_DOCKER_SO); [ -f $$bin ] || bin=$(LINUX_NATIVE_SO); \
		else \
			bin=$(WINDOWS_DLL); \
		fi; \
		[ -f $$bin ] || continue; \
		found=1; \
		if [ -n "$$(find extension include gamedata -newer $$bin -type f | head -n 1)" ]; then \
			echo "release: warning, $$bin is older than the sources: run make build"; \
		fi; \
		stage=dist/stage-$$plat/addons/sourcemod; \
		mkdir -p $$stage/extensions $$stage/gamedata $$stage/scripting/include; \
		cp $$bin $$stage/extensions/; \
		cp gamedata/*.txt $$stage/gamedata/; \
		cp -r include/* $$stage/scripting/include/; \
		$(PYTHON) -c "import shutil, sys; print(shutil.make_archive(*sys.argv[1:]))" \
			dist/bsp-peek-$$plat--sm-$$smver zip dist/stage-$$plat addons; \
		rm -rf dist/stage-$$plat; \
	done; \
	if [ $$found = 0 ]; then echo "release: no build found, run make build"; exit 1; fi

clean-dist:
	rm -rf dist

format:
	@cf="$(CLANG_FORMAT)"; \
	[ -n "$$cf" ] || cf=$$(command -v clang-format 2>/dev/null); \
	vswhere="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"; \
	if [ -z "$$cf" ] && [ -f "$$vswhere" ]; then \
		vs=$$("$$vswhere" -latest -products '*' -property installationPath); \
		[ -z "$$vs" ] || cf="$$(cygpath -u "$$vs")/VC/Tools/Llvm/x64/bin/clang-format.exe"; \
		[ -f "$$cf" ] || cf=; \
	fi; \
	if [ -z "$$cf" ]; then echo "format: no clang-format (CLANG_FORMAT, PATH, or Visual Studio's C++ Clang tools)"; exit 1; fi; \
	"$$cf" --version; \
	find extension \( -name '*.cpp' -o -name '*.h' \) -not -path 'extension/sdk/*' -exec "$$cf" -i {} +

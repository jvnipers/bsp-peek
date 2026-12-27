# make            setup, build, release
# make setup      hl2sdk-csgo submodule sparse and shallow (only what the build reads); SourceMod and Metamod:Source cloned likewise into the repo root if missing (never pulled)
# make build      Linux in docker if it runs, else natively on a Linux host; Windows natively (MSVC) on a Windows host
# make release    dist/bsp-peek-<platform>--sm-<SourceMod major.minor>.zip from the builds that exist, as CI's release job packs them
# make update     SourceMod and Metamod:Source pulled to the head of their branch (the submodules stay on their pins)
# make format     clang-format -i on extension/ and tests/ (CLANG_FORMAT, else PATH, else Visual Studio's C++ Clang tools), in CI with FORMAT_ARGS="--dry-run -Werror"
# make plugin     tools/inccheck.py, then scripting/bsppeek_test.sp against include/ into build/ (SPCOMP, else spcomp64), as CI
# make test       tests/run.sh in docker if it runs, else natively (on a Windows host only the test that needs no tier0)
# make sigcheck   tools/sigcheck.sh (the gamedata against CS:GO's engine binaries, fetched from Steam) in docker if it runs, else natively on a Linux host
# make docs       broken links and anchors in the Markdown files (CI's docs check)
# Recipes are POSIX sh and GNU make 3.81 (GnuWin32's make on Windows runs them in Git Bash's sh).

# From cmd or PowerShell (no MSYSTEM, which Git Bash sets) each goal reruns in Git Bash.
ifeq ($(OS)$(MSYSTEM),Windows_NT)

# Phony, or a goal named like a folder (build, docs) counts as up to date.
.PHONY: $(or $(MAKECMDGOALS),all)
$(or $(MAKECMDGOALS),all):
	@"$(subst /libexec/git-core,/../bin/bash.exe,$(shell git --exec-path))" -c "make --no-print-directory $@"

else

SM_BRANCH ?= 1.12-dev
MMS_BRANCH ?= 1.12-dev
SPCOMP ?= spcomp64
FORMAT_ARGS ?= -i
# What the build reads of SourceMod, Metamod:Source and each submodule (submodule:path,path), as CI checks them out: only that is fetched.
SM_PATHS := '/*' '!/*/' /public/ /sourcepawn /hl2sdk-manifests
MMS_PATHS := '/*' '!/*/' /core/
SM_SUBMODULES := public/amtl sourcepawn hl2sdk-manifests
SPARSE_SUBMODULES := hl2sdk-csgo:/public/,/lib/linux/,/lib/public/tier0.lib,/lib/public/tier1.lib,/lib/public/mathlib.lib

LINUX_DOCKER_SO := output/extension/bsppeek.ext/linux-x86/bsppeek.ext.so
LINUX_NATIVE_SO := build/extension/bsppeek.ext/linux-x86/bsppeek.ext.so
WINDOWS_DLL := build/extension/bsppeek.ext/windows-x86/bsppeek.ext.dll

ifeq ($(OS),Windows_NT)
PYTHON ?= python
else
PYTHON ?= python3
endif

.PHONY: all setup update build build-linux build-windows plugin test sigcheck release clean-dist format docs

all: setup build release

# The cloned dependencies (not the submodules, which follow their pins) to their branch's head.
update:
	@f=$$(git -C sourcemod config remote.origin.partialclonefilter); \
	git -C sourcemod fetch -q --depth 1 $${f:+--filter=$$f} origin $(SM_BRANCH) && \
	git -C sourcemod checkout -q --detach FETCH_HEAD && \
	echo "update: sourcemod $$(git -C sourcemod log --oneline -1)"
	git -C sourcemod submodule update --init --depth 1 $(SM_SUBMODULES)
	@f=$$(git -C metamod-source config remote.origin.partialclonefilter); \
	git -C metamod-source fetch -q --depth 1 $${f:+--filter=$$f} origin $(MMS_BRANCH) && \
	git -C metamod-source checkout -q --detach FETCH_HEAD && \
	echo "update: metamod-source $$(git -C metamod-source log --oneline -1)"

# A submodule already checked out is left as it is (git -C <it> sparse-checkout disable gives a sparse one its whole tree).
setup:
	@for spec in $(SPARSE_SUBMODULES); do \
		sub=$${spec%%:*}; \
		[ -e $$sub/.git ] && continue; \
		echo "setup: $$sub (sparse, at the pinned commit)"; \
		git submodule init $$sub && \
		git init -q $$sub && \
		git -C $$sub remote add origin "$$(git config submodule.$$sub.url)" && \
		MSYS_NO_PATHCONV=1 git -C $$sub sparse-checkout set --no-cone $$(echo "$${spec#*:}" | tr , ' ') && \
		git -C $$sub fetch -q --depth 1 --filter=blob:none origin "$$(git rev-parse HEAD:$$sub)" && \
		git -C $$sub checkout -q --detach FETCH_HEAD && \
		git submodule absorbgitdirs $$sub || exit 1; \
	done
	@if [ ! -e sourcemod/.git ]; then \
		git clone -q --depth 1 --filter=blob:none --sparse --branch $(SM_BRANCH) https://github.com/alliedmodders/sourcemod && \
		MSYS_NO_PATHCONV=1 git -C sourcemod sparse-checkout set --no-cone $(SM_PATHS) || exit 1; \
	fi
	git -C sourcemod submodule update --init --depth 1 $(SM_SUBMODULES)
	@if [ ! -e metamod-source/.git ]; then \
		git clone -q --depth 1 --filter=blob:none --sparse --branch $(MMS_BRANCH) https://github.com/alliedmodders/metamod-source && \
		MSYS_NO_PATHCONV=1 git -C metamod-source sparse-checkout set --no-cone $(MMS_PATHS) || exit 1; \
	fi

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
	PYTHON="$(PYTHON)" MSYS_NO_PATHCONV=1 cmd.exe /c "$(CURDIR)/build-windows.cmd"
else
	@echo "build-windows: skipped, not a Windows host"
endif

# As CI: tools/stage.sh's layout zipped as bsp-peek-<platform>--sm-<label>.zip.
release: clean-dist
	@found=0; smver=$$(cut -d. -f1,2 sourcemod/product.version); \
	for plat in linux windows; do \
		if [ $$plat = linux ]; then \
			bin=$$(ls -t $(LINUX_DOCKER_SO) $(LINUX_NATIVE_SO) 2>/dev/null | head -n 1); \
		else \
			bin=$(WINDOWS_DLL); \
		fi; \
		[ -f "$$bin" ] || continue; \
		found=1; \
		if [ -n "$$(find extension -newer $$bin -type f | head -n 1)" ]; then \
			echo "release: warning, $$bin is older than the sources: run make build"; \
		fi; \
		sh tools/stage.sh $$bin dist/stage-$$plat || exit 1; \
		$(PYTHON) -c "import shutil, sys; print(shutil.make_archive(*sys.argv[1:]))" \
			dist/bsp-peek-$$plat--sm-$$smver zip dist/stage-$$plat addons; \
		rm -rf dist/stage-$$plat; \
	done; \
	if [ $$found = 0 ]; then echo "release: no build found, run make build"; exit 1; fi

plugin:
	$(PYTHON) -I tools/inccheck.py .
	mkdir -p build
	$(SPCOMP) scripting/bsppeek_test.sp -iinclude -obuild/bsppeek_test.smx

test:
	@if docker info >/dev/null 2>&1; then \
		docker compose run --rm build bash tests/run.sh; \
	else \
		PYTHON="$(PYTHON)" bash tests/run.sh; \
	fi

sigcheck:
	@if docker info >/dev/null 2>&1; then \
		docker compose run --rm build bash tools/sigcheck.sh; \
	elif [ "$$(uname -s)" = Linux ]; then \
		bash tools/sigcheck.sh; \
	else \
		echo "sigcheck: docker isn't running and this isn't a Linux host"; exit 1; \
	fi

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
	find extension tests \( -name '*.cpp' -o -name '*.h' \) -exec "$$cf" $(FORMAT_ARGS) {} +

docs:
	$(PYTHON) -I tools/doccheck.py . $(wildcard *.md docs/*.md)

endif

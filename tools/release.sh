#!/usr/bin/env bash
# Builds the desktop program's release, for Windows and for Linux, and publishes both as one GitHub release. CI has no
# ROM (none is ever uploaded), so it can't recompile the game; a release is built where the ROM is, from
# roms/sm64.us.z64, and holds nothing from it: the player picks theirs with Load ROM, as on the page.
#
#     tools/release.sh windows   # Git Bash on Windows, with the README's toolchain: out/<name>-windows-x64.zip
#     tools/release.sh linux     # Linux with Docker: out/<name>-linux-x64.tar.gz
#     tools/release.sh boot windows   # Git Bash on Windows: boots that archive from a new folder, out/boot-windows
#     tools/release.sh boot linux     # Linux with Docker: the same for the Linux archive, out/boot-linux
#     tools/release.sh publish   # both archives, built from this commit: the GitHub release (gh signed in)
#
# One release carries every change merged since the last: each change's PR adds what the player gets to
# releases/next.md, and a release is a PR titled "Release v<version>" that bumps version_string in src/main/main.cpp and
# moves releases/next.md to releases/v<version>.md: what a player gets, not a list of merged PRs. The tag is
# v<version_string>. Both builds and the publish run on that PR's merge commit, checked out with a clean tree: each
# build moves the submodules onto their pins (unpatch, below), refuses a tree with changes and records the commit it was
# built from (out/<archive>.commit), and publish refuses archives from another one, a Linux archive that hasn't booted
# or a Windows zip whose boot doesn't match it (boot), a tree with changes, a commit not on origin/main or still holding
# releases/next.md, or a tag that exists. A change merged meanwhile goes in the next release and doesn't stop this one.
#
# Windows: Release (CMakeLists.txt makes that a windowed program, with no console), the DLLs beside the exe as the
# build leaves them (SDL2, dxcompiler, dxil). It needs the Visual C++ 2015-2022 redistributable (x64).
# Windows builds through ccache when it is on PATH (CMakeLists.txt says how): its cache is the user's, outside the
# tree, so a release built in a fresh clone compiles only what changed since the last one built here (the shaders dxc
# builds always build). A clone kept from one release to the next keeps build/release-windows as well, so there only
# what changed builds, the shaders included (tools/recompile.sh keeps the times of the files that come out the same).
# boot runs $BOOT_RELEASE on the archive, which unpacks it into a new folder with the ROM stored as Load ROM stores it,
# runs it with --boot (and any arguments after the OS) for 30 s with its own window captured, and writes the
# <archive>.booted publish asks for. Publish needs the Linux archive's, and the Windows zip's too when
# lib/N64Recomp-browser's pin moved since the last release (or there is none yet): a change to the web support can break
# a Windows build alone (a name Windows' headers define), which the Linux boot doesn't see. Otherwise the zip's boot is
# optional, but a .booted beside the zip must match it.
# Linux: in the image tools/docker/Dockerfile.linux, Ubuntu 22.04, so the binary needs glibc 2.35 or newer. It carries
# the libSDL2 it was built with and libatomic (not on every system) beside the binary (RUNPATH $ORIGIN), as the Windows
# zip carries SDL2.dll, and is a .tar.gz so the binary stays executable. GTK 3, FreeType and a Vulkan driver are the
# system's. Run from another folder, the program works from its own (src/main/main.cpp).
# Either build can come from elsewhere: with WINDOWS_BUILD naming a folder that holds a Release build of
# SuperMario64Recompiled from this commit (a cross-build, say), windows packs that instead of building, and run inside a
# container of tools/docker/Dockerfile.linux's image (where there is no Docker), linux builds right there.
# Both hold assets/ (the launcher's), recompcontrollerdb.txt, recomplauncher.json and COPYING beside the program.
# v0.1.0's Linux archive was checked by running it in distribution containers under Xvfb with Mesa's software Vulkan
# (lavapipe), from another folder, the ROM stored beside it, --boot: on Ubuntu 24.04 and Debian 12 it drew the title's
# Mario head for 2 minutes. No Linux GPU has run it.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

# Windows' paths stop at 260 characters, and the submodules' deepest files (rt64's spirv-cross tests) are 184 long
# inside the clone, so a clone in a deep folder can't check them out. core.longpaths set in the clone doesn't reach
# the submodules' own clones; set in the environment, it reaches every git command below, theirs included. Elsewhere
# than Windows it changes nothing.
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.longpaths GIT_CONFIG_VALUE_0=true

version=$(sed -n 's/^const std::string version_string = "\(.*\)";$/\1/p' src/main/main.cpp)
[ -n "$version" ] || { echo "no version_string in src/main/main.cpp" >&2; exit 1; }
tag="v$version"
name="SuperMario64Recompiled-$tag"
commit=$(git rev-parse HEAD)

clean() {
    [ -z "$(git status --porcelain --ignore-submodules=dirty)" ] || { echo "the tree has uncommitted changes" >&2; exit 1; }
}

# Each configure patches the submodules' files (N64Recomp-browser's patches/apply.cmake, from CMakeLists.txt), so a
# clone kept from one release to the next holds the last build's patches. Where the pins or the patches have moved
# since, the files go back to their commits before the submodules move, so the new patches go onto pinned files as in
# a fresh clone and never merge over the old ones. The commit that last moved them is kept in .git, outside the tree.
unpatch() {
    local stamp moved
    stamp=$(git rev-parse --git-path release-patched-for)
    moved=$(git log -1 --format=%H -- .gitmodules lib runtime-patches)
    if [ "$(cat "$stamp" 2> /dev/null)" != "$moved" ]; then
        git submodule foreach -q --recursive 'git checkout -q -- . && git clean -qfd'
        echo "$moved" > "$stamp"
    fi
}

setup() {
    [ -f roms/sm64.us.z64 ] || { echo "no roms/sm64.us.z64 (README, Building)" >&2; exit 1; }
    unpatch
    git submodule sync -q --recursive
    git submodule update --init --recursive
    clean
}

case "${1:-}" in
windows)
    if [ -n "${WINDOWS_BUILD:-}" ]; then
        build=$WINDOWS_BUILD
        [ -f "$build/SuperMario64Recompiled.exe" ] || { echo "no $build/SuperMario64Recompiled.exe" >&2; exit 1; }
    else
        setup
        # tools/env.sh is one machine's toolchain: a PATH that already has clang-cl and a MIPS_CC keeps its own.
        if [ -z "${MIPS_CC:-}" ]; then source tools/env.sh; fi
        bash tools/recompile.sh -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl
        build=build/release-windows
        cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl \
            -DPATCHES_C_COMPILER="$MIPS_CC" -DPATCHES_LD="$MIPS_LD" > "$build.log" 2>&1 || { tail -20 "$build.log"; exit 1; }
        ninja -C "$build" SuperMario64Recompiled > "$build/build.log" 2>&1 ||
            { grep -E " error|FAILED|undefined" "$build/build.log" | head -20; exit 1; }
    fi
    stage="out/$name-windows-x64"
    rm -rf "$stage" "$stage.zip"
    mkdir -p "$stage"
    cp "$build"/{SuperMario64Recompiled.exe,SDL2.dll,dxil.dll,dxcompiler.dll} recompcontrollerdb.txt recomplauncher.json COPYING "$stage"/
    # The Leia SR weaver binding, loaded at run time (absent where SR-lib wasn't built).
    if [ -e "$build/sm64_leia_sr.dll" ]; then cp "$build/sm64_leia_sr.dll" "$stage"/; fi
    cp -r assets "$stage"/
    # CMake's own zip, so packing needs nothing the build doesn't.
    # The files sit at the zip's root: Extract All makes the folder named after the zip, so a folder inside it would
    # unpack as <name>/<name>/.
    (cd "$stage" && cmake -E tar cf "../$name-windows-x64.zip" --format=zip -- *)
    echo "$commit" > "$stage.zip.commit"
    echo "$stage.zip ($(du -h "$stage.zip" | cut -f1))"
    ;;
linux)
    # The build, in tools/docker/Dockerfile.linux's image: in this host's Docker, or right here when already in it.
    linux_build="set -euo pipefail
        git config --global --add safe.directory '*'
        bash tools/recompile.sh -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
        build=build/release-linux
        cmake -S . -B \$build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
            -DPATCHES_C_COMPILER=clang -DPATCHES_LD=ld.lld -DCMAKE_C_COMPILER_LAUNCHER=ccache \
            -DCMAKE_CXX_COMPILER_LAUNCHER=ccache > \$build.log 2>&1 || { tail -20 \$build.log; exit 1; }
        ninja -C \$build SuperMario64Recompiled > \$build/build.log 2>&1 ||
            { grep -E ' error|FAILED|undefined' \$build/build.log | head -20; exit 1; }
        stage=out/$name-linux-x64
        rm -rf \$stage \$stage.tar.gz
        mkdir -p \$stage
        cp \$build/SuperMario64Recompiled recompcontrollerdb.txt recomplauncher.json COPYING \$stage/
        cp -L /usr/local/lib/libSDL2-2.0.so.0 /usr/lib/x86_64-linux-gnu/libatomic.so.1 \$stage/
        patchelf --set-rpath '\$ORIGIN' \$stage/SuperMario64Recompiled
        cp -r assets \$stage/
        tar -C out -czf \$stage.tar.gz $name-linux-x64"
    if [ -f /.dockerenv ] && ! command -v docker > /dev/null; then
        clean
        bash -c "$linux_build"
    else
        setup
        image=sm64-linux:$(sha256sum tools/docker/Dockerfile.linux | cut -c1-12)
        mkdir -p build/home build/ccache
        docker image inspect "$image" > /dev/null 2>&1 || docker build -t "$image" -f tools/docker/Dockerfile.linux tools/docker
        docker run --rm -u "$(id -u):$(id -g)" -v "$ROOT:/src" -w /src -e CCACHE_DIR=/src/build/ccache -e HOME=/src/build/home \
            "$image" bash -c "$linux_build"
    fi
    echo "$commit" > "out/$name-linux-x64.tar.gz.commit"
    echo "out/$name-linux-x64.tar.gz ($(du -h "out/$name-linux-x64.tar.gz" | cut -f1))"
    ;;
boot)
    case "${2:-}" in
    windows) archive="out/$name-windows-x64.zip" ;;
    linux) archive="out/$name-linux-x64.tar.gz" ;;
    *) echo "usage: tools/release.sh boot windows|linux [program args...]" >&2; exit 1 ;;
    esac
    boot=${BOOT_RELEASE:-}
    [ -n "$boot" ] && [ -f "$boot" ] || {
        echo "set BOOT_RELEASE to the script that boots a release archive: <archive> <rom> <game id> <dir> [args...]" >&2
        exit 1
    }
    bash "$boot" "$archive" roms/sm64.us.z64 sm64.n64.us.1.0 "out/boot-$2" "${@:3}"
    ;;
publish)
    notes="releases/$tag.md"
    [ -s "$notes" ] || { echo "no $notes: write the release notes for players first" >&2; exit 1; }
    clean
    git fetch -q origin main
    git merge-base --is-ancestor "$commit" origin/main || { echo "HEAD is not on origin/main" >&2; exit 1; }
    [ ! -e releases/next.md ] || { echo "releases/next.md is still there: move it to $notes in the release's PR" >&2; exit 1; }
    ! gh release view "$tag" > /dev/null 2>&1 || { echo "release $tag exists: bump version_string first" >&2; exit 1; }
    # N64Recomp-browser's pin against the last release's: moved (or no release yet), the Windows zip has to boot too.
    last=$(git describe --tags --abbrev=0 --match 'v*' 2> /dev/null || true)
    browser=moved pin=lib/N64Recomp-browser
    [ -z "$last" ] || [ "$(git rev-parse "$last:$pin")" != "$(git rev-parse "HEAD:$pin")" ] || browser=same
    files=("out/$name-windows-x64.zip" "out/$name-linux-x64.tar.gz")
    for f in "${files[@]}"; do
        [ -f "$f" ] || { echo "no $f: run tools/release.sh windows and linux first" >&2; exit 1; }
        [ "$(cat "$f.commit" 2> /dev/null)" = "$commit" ] || { echo "$f wasn't built from $commit" >&2; exit 1; }
        if [ "$f" = "out/$name-windows-x64.zip" ] && [ ! -e "$f.booted" ]; then
            [ "$browser" = moved ] || continue  # its boot is optional unless N64Recomp-browser moved (above)
            echo "$f hasn't booted, and N64Recomp-browser moved since ${last:-no release}: boot it first" >&2
            exit 1
        fi
        [ "$(cat "$f.booted" 2> /dev/null)" = "$(sha256sum "$f" | cut -d' ' -f1)" ] ||
            { echo "$f hasn't booted as it is now: run tools/release.sh boot on its OS first" >&2; exit 1; }
    done
    gh release create "$tag" "${files[@]}" --target "$commit" --title "Super Mario 64: Recompiled $tag" --notes-file "$notes"
    ;;
*)
    echo "usage: tools/release.sh windows|linux|boot <os>|publish" >&2
    exit 1
    ;;
esac

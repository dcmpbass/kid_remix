#!/usr/bin/env bash
# v1.08 — Refresh public release comments.
# v1.07 (12-05, patch set v1.02 without the p9 WAV tee unless --wavtee; p10 needs --wavtee --wavstats) — Bootstrap the Linux SDK with the release PE and shared FFmpeg changes.
set -euo pipefail

usage() {
    cat <<'USAGE'
Usage: bootstrap_sdk_v1_08.sh [--wavtee [--wavstats]] PREFIX
       bootstrap_sdk_v1_08.sh [--wavtee [--wavstats]] --apply-only CHECKOUT
Applies the PE32 reader and shared FFmpeg integration in addition to the pinned runtime patches.
SDK_REPOSITORY may point to an offline mirror of the pinned commit.
Build settings: CC=clang-21, CXX=clang++-21, LLD=ld.lld-20,
SDK_JOBS=2. For Jammy set SDK_TOOLCHAIN_FILE, JAMMY_SYSROOT and
JAMMY_LIBCXX_PREFIX. SDK_WORK_DIR may name a new build workspace.
The prefix and apply-only checkout must be new paths with existing parents.
USAGE
}

wavstats=0
wavtee=0
apply_only=0
while (($#)); do
    case "$1" in
        --wavstats) wavstats=1 ;;
        --wavtee) wavtee=1 ;;
        --apply-only) apply_only=1 ;;
        -h|--help) usage; exit 0 ;;
        --) shift; break ;;
        -*) usage >&2; exit 2 ;;
        *) break ;;
    esac
    shift
done
if ((wavstats && !wavtee)); then echo 'error: --wavstats requires --wavtee' >&2; exit 2; fi
if (($# != 1)); then usage >&2; exit 2; fi

die() { printf '%s\n' "$*" >&2; exit 1; }
resolve_tool() {
    local path
    path=$(command -v -- "$1") && [[ -f $path && -x $path ]] ||
        die "Required tool not found or not executable: $1"
    [[ $path = /* ]] || path=$PWD/$path
    printf '%s\n' "$path"
}
git=$(resolve_tool git)
destination=$(cd -- "$(dirname -- "$1")" && printf '%s/%s\n' "$PWD" "$(basename -- "$1")")
[[ ! -e $destination && ! -L $destination ]] || die "Destination already exists: $destination"
patch_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/sdk-patches-v1.02" && pwd -P)
pin=f160828dc5e17be9bcb54c059794009bcaeb0514
repository=${SDK_REPOSITORY:-https://github.com/rexglue/rexglue-sdk.git}

if ((apply_only)); then
    mkdir -- "$destination"
    src=$destination
else
    [[ $(uname -s) = Linux && $(uname -m) = x86_64 ]] || die "This bootstrap targets Linux x86-64."
    cc=$(resolve_tool "${CC:-clang-21}")
    cxx=$(resolve_tool "${CXX:-clang++-21}")
    lld=$(resolve_tool "${REXGLUE_LLD:-${LLD:-ld.lld-20}}")
    cmake=$(resolve_tool cmake)
    ninja=$(resolve_tool ninja)
    python=$(resolve_tool python3)
    jobs=${SDK_JOBS:-2}
    [[ $jobs = 1 || $jobs = 2 ]] || die 'SDK_JOBS must be 1 or 2.'
    for compiler in "$cc" "$cxx"; do
        version=$("$compiler" --version) && [[ $version =~ clang\ version\ 21\. ]] ||
            die "Clang 21 is required: $compiler"
    done
    version=$("$lld" --version) && [[ $version =~ (^|[[:space:]])LLD\ 20\.1\.8([[:space:]]|$) ]] ||
        die "LLD 20.1.8 is required: $lld"
    if [[ -n ${SDK_WORK_DIR:-} ]]; then
        mkdir -- "$SDK_WORK_DIR"
        work=$(cd -- "$SDK_WORK_DIR" && pwd -P)
    else
        work=$(mktemp -d "${TMPDIR:-/tmp}/rexglue-sdk.XXXXXXXX")
    fi
    printf 'SDK build workspace: %s\n' "$work"
    src=$work/source
    mkdir -- "$src"
fi

nice -n 19 "$git" -C "$src" init --quiet
nice -n 19 "$git" -C "$src" -c fetch.recurseSubmodules=false fetch --no-tags --depth=1 "$repository" "$pin"
actual=$("$git" -C "$src" rev-parse --verify 'FETCH_HEAD^{commit}')
[[ $actual = "$pin" ]] || die "Unexpected SDK commit: $actual"
nice -n 19 "$git" -C "$src" checkout --quiet --detach "$pin"
applied_patches=()
for patch in "$patch_dir"/0*.patch "$patch_dir"/10-wavstats.patch; do
    if [[ $patch = */10-wavstats.patch ]] && ((!wavstats)); then continue; fi
    if [[ $patch = */09-wavtee.patch ]] && ((!wavtee)); then continue; fi
    "$git" -C "$src" apply --check --index --whitespace=error-all "$patch"
    "$git" -C "$src" apply --index --whitespace=error-all "$patch"
    applied_patches+=("$patch")
    printf 'Applied %s\n' "${patch##*/}"
done
for patch in "$patch_dir/../sdk-provenance-v1.00/pe32-reader-v1.00.patch" \
             "$patch_dir/../ffmpeg-lgpl-v1.00/sdk-shared-ffmpeg-v1.01.patch"; do
    "$git" -C "$src" apply --check --index --whitespace=error-all "$patch"
    "$git" -C "$src" apply --index --whitespace=error-all "$patch"
    applied_patches+=("$patch")
    printf 'Applied %s\n' "${patch##*/}"
done
"$git" -C "$src" diff --cached --check
printf 'Verified SDK base %s\n' "$actual"
if ((apply_only)); then exit 0; fi

# Relative submodule URLs resolve against the public SDK or its configured mirror.
"$git" -C "$src" remote add origin "$repository"
nice -n 19 "$git" -C "$src" submodule update --init --recursive --jobs "$jobs"

build=$work/build
flags='-march=x86-64-v2'
add_map() {
    local from=$1 to=$2
    [[ $from =~ ^[[:alnum:]_./+@-]+$ ]] || die "Unsupported characters in compiler path map: $from"
    flags+=" -ffile-prefix-map=$from=$to -fmacro-prefix-map=$from=$to -fdebug-prefix-map=$from=$to"
}
add_map "$work" .
add_map "$src" ./sdk-source
add_map "$build" ./sdk-build
if [[ -n ${JAMMY_SYSROOT:-} ]]; then
    [[ -n ${JAMMY_LIBCXX_PREFIX:-} && -n ${SDK_TOOLCHAIN_FILE:-} ]] ||
        die 'The Jammy SDK needs the Jammy toolchain and libc++ 21 built against the sysroot.'
    add_map "$JAMMY_SYSROOT" ./sysroot
    add_map "$JAMMY_LIBCXX_PREFIX" ./cxx-runtime
fi
toolchain=()
if [[ -n ${SDK_TOOLCHAIN_FILE:-} ]]; then
    toolchain=("-DCMAKE_TOOLCHAIN_FILE=$(realpath -- "$SDK_TOOLCHAIN_FILE")")
    if [[ -n ${JAMMY_SYSROOT:-} ]]; then
        toolchain+=("-DWAYLAND_SCANNER=$patch_dir/../../tools/jammy_wayland_scanner_v1_00.sh"
                    -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON)
    fi
fi

CFLAGS="$flags" CXXFLAGS="$flags" nice -n 19 "$cmake" -S "$src" -B "$build" -G 'Ninja Multi-Config' "${toolchain[@]}" \
    "-DCMAKE_C_COMPILER:FILEPATH=$cc" "-DCMAKE_CXX_COMPILER:FILEPATH=$cxx" \
    "-DCMAKE_MAKE_PROGRAM:FILEPATH=$ninja" "-DREXGLUE_LLD=$lld" \
    -DCMAKE_CXX_STANDARD=23 -DCMAKE_INSTALL_LIBDIR=lib \
    -DCMAKE_CONFIGURATION_TYPES=Release -DREXGLUE_FFMPEG_SHARED=ON -DREXGLUE_BUILD_TESTS=OFF -DBUILD_TESTING=OFF \
    "-DCMAKE_INSTALL_PREFIX=$destination"
nice -n 19 "$cmake" --build "$build" --config Release --parallel "$jobs"

# The pin writes a package registry entry directly from cmake_install.cmake.
# Remove that block from a scratch copy of the generated install script.
"$python" -I - "$build" <<'PY'
from pathlib import Path
import sys

build = Path(sys.argv[1])
script = (build / "cmake_install.cmake").read_text()
start = "    # A relative prefix, as in cmake --install --prefix ../x"
finish = 'message(STATUS "  -> ${_reg_prefix}")'
if script.count(start) != 1 or script.count(finish) != 1:
    sys.exit("Unexpected ReXGlue package registry install block")
begin = script.index(start)
end = script.index(finish, begin) + len(finish)
with (build / "cmake_install_local_sdk.cmake").open("x") as output:
    output.write(script[:begin] + script[end:])
PY
mkdir -- "$destination"
nice -n 19 "$cmake" "-DCMAKE_INSTALL_PREFIX=$destination" -DCMAKE_INSTALL_CONFIG_NAME=Release \
    -P "$build/cmake_install_local_sdk.cmake"
if [[ -n ${JAMMY_LIBCXX_PREFIX:-} ]]; then
    for library in libc++.so.1 libc++abi.so.1 libunwind.so.1; do
        cp -L -- "$JAMMY_LIBCXX_PREFIX/lib/$library" "$destination/lib/$library"
    done
    license=${JAMMY_LIBCXX_LICENSE:?Set JAMMY_LIBCXX_LICENSE to the combined LLVM runtimes license notice}
    cp -- "$license" "$destination/lib/LLVM-RUNTIMES-LICENSE.txt"
    # Rebuilt development prefixes can differ in embedded build timestamps.
    # Record the stable inputs required to pair one with a shipped runtime.
    {
        printf '%s\n' 'remix_sdk_abi=v1.00' "sdk_commit=$actual" 'sdk_configuration=Release'
        printf '%s\n' 'target=linux-x86_64-v2' 'cxx_library=libc++-21.1.8'
        for patch in "${applied_patches[@]}"; do
            hash=$(sha256sum < "$patch")
            printf 'patch_%s=%s\n' "${patch##*/}" "${hash%% *}"
        done
        for input in "$SDK_TOOLCHAIN_FILE" "$patch_dir/../../sysroot-jammy/fetch_list_v1_00.tsv" \
                     "$destination/include/rex/version.h"; do
            hash=$(sha256sum < "$input")
            printf 'input_%s=%s\n' "${input##*/}" "${hash%% *}"
        done
    } > "$destination/lib/REMIX-SDK-ABI-v1.00.txt"
fi

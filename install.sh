#!/usr/bin/env bash
# v1.01 - One command for players: check the PC and the disc, fetch the build kit, then build the game on this PC. Needs no root rights.
set -euo pipefail
export LC_ALL=C.UTF-8
die() { printf '\n%s\n' "$*" >&2; exit 1; }
usage() { cat <<'U'
Usage: bash install.sh GAME.iso [--output NEW_DIR] [--jobs N] [--kit-file FILE] [--check-only]
  GAME.iso        image of your own disc, or a folder with the files of the disc
  --output        new folder for the game (default: local-install in the current folder)
  --jobs          how many files to compile at the same time (default: chosen for this PC)
  --kit-file      use a build kit archive that you already downloaded
  --check-only    check the PC and the disc, fetch the kit and try the compiler, but do not build the game
U
}
wrong() { usage >&2; exit 2; }
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
disc='' output=$PWD/local-install kitfile=() check=0 jobs=${REMIX_JOBS:-}
while (($#)); do case $1 in
    -h|--help) usage; exit 0 ;;
    --output) [[ -n ${2-} ]] || wrong; output=$2; shift 2 ;;
    --jobs) [[ ${2-} =~ ^[1-9][0-9]?$ ]] || wrong; jobs=$2; shift 2 ;;
    --kit-file) [[ -n ${2-} ]] || wrong; kitfile=(--file "$2"); shift 2 ;;
    --check-only) check=1; shift ;;
    -*) wrong ;;
    *) [[ -z $disc ]] || wrong; disc=$1; shift ;;
esac; done
[[ -n $disc ]] || wrong
[[ $EUID != 0 || -z ${SUDO_USER-} ]] || die 'Please start this without sudo. It needs no administrator rights.'

echo '1/4 Checking this PC'
[[ $(uname -s) = Linux && $(uname -m) = x86_64 ]] || die 'This release needs Linux on a 64-bit Intel or AMD PC.'
glibc=$(getconf GNU_LIBC_VERSION 2> /dev/null || true); glibc=${glibc#glibc }
[[ $(printf '%s\n' 2.35 "${glibc:-0}" | sort -V | head -1) = 2.35 ]] ||
    die "This Linux is too old or of another kind: glibc 2.35 or newer is needed, this PC has ${glibc:-none}. Ubuntu 22.04, Debian 12 and everything newer will do."
for flag in ssse3 sse4_1 sse4_2 popcnt cx16; do grep -qw -- "$flag" /proc/cpuinfo || die "The processor is too old for this game: it lacks $flag."; done

# The parts of the system that are needed, with the package that holds them on Debian and Ubuntu, Fedora, Arch, and openSUSE.
parts='cmp:diffutils:diffutils:diffutils:diffutils
grep:grep:grep:grep:grep
sed:sed:sed:sed:sed
python3:python3:python3:python:python3
libstdc++.so.6:libstdc++6:libstdc++:libstdc++:libstdc++6
libgcc_s.so.1:libgcc-s1:libgcc:libgcc:libgcc_s1
libX11.so.6:libx11-6:libX11:libx11:libX11-6
libX11-xcb.so.1:libx11-xcb1:libX11-xcb:libx11:libX11-xcb1
libxcb.so.1:libxcb1:libxcb:libxcb:libxcb1
libwayland-client.so.0:libwayland-client0:libwayland-client:wayland:libwayland-client0'
have() {
    case $1 in
        *.so.*) python3 -I -c 'import ctypes, sys; ctypes.CDLL(sys.argv[1])' "$1" 2> /dev/null ;;
        *) command -v -- "$1" > /dev/null ;;
    esac
}
family=$(. /etc/os-release 2> /dev/null; echo " ${ID-} ${ID_LIKE-} ")
case $family in
    *' debian '*|*' ubuntu '*) column=2 command='sudo apt install' ;;
    *' fedora '*|*' rhel '*) column=3 command='sudo dnf install' ;;
    *' arch '*) column=4 command='sudo pacman -S --needed' ;;
    *suse*) column=5 command='sudo zypper install' ;;
    *) column=2 command='' ;;
esac
# Print the packages for the given parts, each one once.
packages() { local part; for part in "$@"; do grep -F -- "$part:" <<< "$parts" | cut -d: -f"$column"; done | sort -u | tr '\n' ' '; }
missing=()
for tool in cmp grep sed python3; do have "$tool" || missing+=("$tool"); done
# Without Python the libraries cannot be looked up one by one, so all of them are named.
if have python3; then
    for lib in libstdc++.so.6 libgcc_s.so.1 libX11.so.6 libX11-xcb.so.1 libxcb.so.1 libwayland-client.so.0; do have "$lib" || missing+=("$lib"); done
else
    missing+=(libstdc++.so.6 libgcc_s.so.1 libX11.so.6 libX11-xcb.so.1 libxcb.so.1 libwayland-client.so.0)
fi
if ((${#missing[@]})); then
    [[ $family != *' steamos '* ]] || die "SteamOS normally has everything that is needed, but these parts were not found: ${missing[*]}. Please report this at the page of the game."
    [[ -n $command ]] || die "These parts of the system are missing: ${missing[*]}. Install the packages that hold them, then start again."
    die "Some system packages are missing. Install them with this command, then start again:
  $command $(packages "${missing[@]}")"
fi
python3 -I -c 'import lzma, ssl, sys; sys.exit(sys.version_info < (3, 8))' 2> /dev/null || die 'Python 3.8 or newer with its modules lzma and ssl is needed.'

[[ -e $disc ]] || die "Disc image not found: $disc"
if [[ -d $disc ]]; then kind=--disc-dir; size=$(du -sb -- "$disc" | cut -f1); else kind=--iso; size=$(stat -Lc %s -- "$disc"); fi
disc=$(realpath -e -- "$disc")
installers=("$root"/*/installer/install_v*.sh)
[[ ${#installers[@]} = 1 && -f ${installers[0]} ]] || die 'This folder is not a complete game package. Download the package again and unpack all of it.'
overrides=("$root"/decomp "$root"/override-publish-v*/*/)
for folder in "${overrides[@]}"; do [[ ! -d $folder ]] || { decomp=${folder%/}; break; }; done
[[ -n ${decomp-} ]] || die 'This folder is not a complete game package. Download the package again and unpack all of it.'
[[ ! -f $root/SHA256SUMS ]] || (cd -- "$root" && sha256sum --check --quiet --strict SHA256SUMS) || die 'Files of the game package are missing or damaged. Download the package again and unpack all of it.'

parent=$(cd -- "$(dirname -- "$output")" 2> /dev/null && pwd -P) || die "This folder does not exist: $(dirname -- "$output"). Create it first, or choose another one with --output."
output=$parent/$(basename -- "$output")
store=${REMIX_KIT_STORE:-${XDG_DATA_HOME:-$HOME/.local/share}/remix-build-kit}
if [[ -e $output/.install-incomplete && ! -e $output/state ]]; then
    die "In this folder an installation stopped before it was finished. It cannot be played and holds no saves. Remove it, then start again:
  rm -r -- '$output'"
elif [[ -e $output || -L $output ]]; then
    die "This folder exists already, and nothing in it was changed: $output
Choose a new folder with --output. Your saves are in the folder 'state' of an older install. To keep them, copy that folder into the new install before you start the new game."
fi
for path in "$output" "$store" "$root"; do
    [[ $path =~ ^[[:alnum:]_./+@-]+$ ]] ||
        die "This path has a space or a special character, and the build cannot work with it: $path
Use a folder whose whole path has only letters, digits and . _ - + @ (game folder: --output, build kit: REMIX_KIT_STORE)."
done
mkdir -p -- "$store" || die "The folder for the build kit cannot be created: $store"
try() { # Some drives cannot hold Linux programs, for example with exFAT or NTFS, or mounted without the right to start programs.
    local folder ok=0
    folder=$(mktemp -d -- "$1/.remix-test.XXXXXX" 2> /dev/null) || die "You cannot write into this folder: $1"
    ln -s nothing "$folder/link" 2> /dev/null && printf '#!/bin/sh\nexit 0\n' > "$folder/run" && chmod 700 "$folder/run" && "$folder/run" 2> /dev/null && ok=1
    rm -r -- "$folder"
    ((ok)) || die "The drive of this folder cannot hold Linux programs (often exFAT, FAT or NTFS): $1
Choose a folder on a Linux drive, for example in your home folder."
}
try "$parent"; try "$store"
need=$(((size + 1500000000) / 1024))
free=$(df -k --output=avail -- "$parent" | tail -n 1)
((free >= need)) || die "Not enough free disk space in $parent: the build needs $((need / 976563 + 1)) GB, and $((free / 976563)) GB are free."

# One job for each 2 GB of free memory, and never all processors, so that the PC stays usable.
if [[ -z $jobs ]]; then
    cores=$(nproc) memory=0
    [[ ! $(< /proc/meminfo) =~ MemAvailable:\ +([0-9]+) ]] || memory=$((BASH_REMATCH[1] / 2000000))
    jobs=$((cores > 4 ? cores - 2 : cores > 1 ? cores - 1 : 1))
    ((jobs <= memory)) || jobs=$memory
    ((jobs >= 1)) || { jobs=1; echo 'Note: little memory is free. Close other programs, or the build may stop.'; }
fi

echo '2/4 Checking the disc image. This reads all of it and can take some minutes.'
bash "${installers[0]}" "$kind" "$disc" --verify-only || die 'This disc image cannot be used. Nothing was downloaded or installed.'

echo '3/4 Build kit'
kit=$(python3 -I "$root/common/get_build_kit_v1_01.py" --record "$root/common/build-kit-v1.00.json" --store "$store" "${kitfile[@]}") || exit 1
# Compile and start a very small program, so that a problem of this PC shows now and not in the middle of the build.
export PATH=$kit/tools/bin:$PATH JAMMY_SYSROOT=$kit/sysroot JAMMY_LIBCXX_PREFIX=$kit/cxx-runtime REXGLUE_LLD=$kit/tools/bin/ld.lld-20 REMIX_JOBS=$jobs
unset CC CXX CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CPATH CPLUS_INCLUDE_PATH LIBRARY_PATH REMIX_TOOLCHAIN_FILE REXGLUE_PREFIX CMAKE_GENERATOR CMAKE_PREFIX_PATH
trial=$(mktemp -d -- "$store/.trial.XXXXXX"); trap 'rm -rf -- "$trial"' EXIT
printf '#include <format>\n#include <iostream>\nint main() { std::cout << std::format("{}", 6 * 7); }\n' > "$trial/a.cpp"
if ! { cmake --version && ninja --version && "$kit/sdk/bin/rexglue" --version &&
       clang++-21 -std=c++23 -march=x86-64-v2 "--sysroot=$kit/sysroot" "--gcc-install-dir=$kit/sysroot/usr/lib/gcc/x86_64-linux-gnu/12" -nostdinc++ -isystem "$kit/cxx-runtime/include/c++/v1" \
           -stdlib=libc++ "--ld-path=$REXGLUE_LLD" "-L$kit/cxx-runtime/lib" "-Wl,-rpath,$kit/sdk/lib" "$trial/a.cpp" -o "$trial/a" &&
       [[ $("$trial/a") = 42 ]]; } > "$trial/log" 2>&1; then
    tail -n 5 -- "$trial/log" >&2
    die 'The tools of the build kit do not work on this PC. The game was not built. Please report the lines above at the page of the game.'
fi
rm -r -- "$trial"; trap - EXIT
if ((check)); then echo "Everything is ready. Run the same command without --check-only to build the game."; exit 0; fi

printf '4/4 Building the game on this PC, %s files at a time. This takes 5 to 30 minutes, longer on a slow PC.\n' "$jobs"
log=$store/last-install.log
stopped() {
    printf '\n%s\nThe full log is in %s\nRemove the unfinished folder before you start again:\n  rm -r -- %s\n' "$1" "$log" "'$output'" >&2
    exit 1
}
trap 'stopped "Stopped by you."' INT
bash "${installers[0]}" "$kind" "$disc" --sdk "$kit/sdk" --overrides-dir "$decomp" --output "$output" 2>&1 | tee -- "$log" ||
    stopped "The build stopped with an error. If the log says 'Killed' or 'out of memory', try again with --jobs $((jobs > 1 ? jobs / 2 : 1)). If the disk is full, make some room."
trap - INT
# The C++ library of the game needs this file, and a plain Ubuntu does not have it.
[[ -e $output/libatomic.so.1 ]] || cp -- "$kit/sdk/lib/libatomic.so.1" "$output/libatomic.so.1"
title=$(< "$output/.title"); sums=$root/common/program-sha256-v1.00.txt
if [[ -f $sums ]]; then
    if (cd -- "$output" && grep -E "  $title\$" "$sums" | sha256sum --check --strict --status); then echo 'The game program is identical to the tested one.'
    else echo 'Note: the game program differs from the tested one. It may still work. Please mention this when you report a problem.'; fi
fi
have libvulkan.so.1 || echo 'Note: Vulkan was not found on this PC. The game needs it. Install the Vulkan driver of your graphics card (on Ubuntu: libvulkan1 and mesa-vulkan-drivers).'
printf '\nDone. Start the game with:\n  %s/launch.sh\n' "$output"
printf '\nThe game no longer needs the build kit. Keep it for updates and our other games, or free 0.6 GB with:\n  rm -r -- %s\n' "'$store'"

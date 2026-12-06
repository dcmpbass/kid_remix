#!/usr/bin/env bash
# v1.09 — Local regeneration from a title-specific, hash-pinned retail input.
set -euo pipefail
die() { printf '%s\n' "$*" >&2; exit 1; }
resolve_tool() {
    local path
    path=$(command -v -- "$1") && [[ -f $path && -x $path ]] ||
        die "Required tool not found or not executable: $1"
    [[ $path = /* ]] || path=$PWD/$path
    printf '%s\n' "$path"
}
if (($# < 5)); then exit 2; fi
title=$1
public=$2
installer=$3
integer=$4
floating=$5
shift 5
case $title in
    kid) override_checksums=$installer/override-sha256-v1.03.txt ;;
    capam) override_checksums=$installer/override-sha256-v1.01.txt ;;
    im2) override_checksums=$installer/override-sha256-v1.01.txt ;;
    *) die "Unknown title: $title" ;;
esac
root=$(cd -- "$installer/../.." && pwd -P)
descriptor=$installer/supported-disc-v1.00.json

usage() {
    local entrypoint
    case $title in
        capam) entrypoint=install_v1_09.sh ;;
        im2) entrypoint=install_v1_10.sh ;;
        kid) entrypoint=install_v1_11.sh ;;
    esac
    printf 'Usage: %s (--disc-dir DIR | --iso FILE) [--verify-only | --output NEW_DIR] [--sdk %s] [--overrides-dir DIR]\n' "$entrypoint" SDK_PREFIX
    printf 'Title: %s. With --verify-only, writes no files.\n' "$public"
}

kind='' input='' output='' sdk='' overrides='' verify=0
while (($#)); do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --verify-only) verify=1; shift ;;
        --disc-dir|--iso|--output|--sdk|--overrides-dir)
            if (($# < 2)) || [[ -z $2 || $2 = --* ]]; then usage >&2; exit 2; fi
            case "$1" in
                --disc-dir|--iso)
                    if [[ -n $kind ]]; then usage >&2; exit 2; fi
                    kind=${1#--}
                    input=$2
                    ;;
                --output) output=$2 ;;
                --sdk) sdk=$2 ;;
                --overrides-dir)
                    [[ -z $overrides ]] || die 'Specify one production override directory.'
                    overrides=$2
                    ;;
            esac
            shift 2
            ;;
        *) usage >&2; exit 2 ;;
    esac
done
if [[ -z $kind ]] || { ((verify)) && [[ -n $output ]]; } || { ((!verify)) && [[ -z $output ]]; }; then
    usage >&2
    exit 2
fi

python=$(resolve_tool python3)
nice=$(resolve_tool nice)
disc=("$python" -I "$root/common/extract_owned_disc_v1_02.py"
      "$root/common/SUPPORTED-DISCS-v1.02.json" "$public" "$descriptor")
"$nice" -n 19 "${disc[@]}" "$kind" "$input"
if ((verify)); then exit 0; fi
[[ $(uname -s) = Linux && $(uname -m) = x86_64 ]] || die 'Local generation currently targets Linux x86-64.'
template=$root/$public/source-template-v1.04/recomp
[[ -f $template/CMakeLists.txt ]] || die 'The approved source template is required.'
# SDK v1.06 records the release patch set in its ABI manifest.
sdk=${sdk:-"${REXGLUE_PREFIX:-$root/sdk-release-jammy-v1.06}"}
sdk=$(cd -- "$sdk" && pwd -P)
[[ -x $sdk/bin/rexglue && -f $sdk/lib/cmake/rexglue/rexglueConfig.cmake ]] ||
    die 'The SDK prefix needs the rexglue tool, development package and runtime libraries.'
cxx=$(resolve_tool "${CXX:-clang++-21}")
lld=$(resolve_tool "${REXGLUE_LLD:-ld.lld-20}")
cmake=$(resolve_tool cmake)
ninja=$(resolve_tool ninja)
grep=$(resolve_tool grep)
sha256sum=$(resolve_tool sha256sum)
version=$("$cxx" --version) && [[ $version =~ clang\ version\ 21\. ]] ||
    die "Clang 21 is required: $cxx"
version=$("$lld" --version) && [[ $version =~ (^|[[:space:]])LLD\ 20\.1\.8([[:space:]]|$) ]] ||
    die "LLD 20.1.8 is required: $lld"
jobs=${REMIX_JOBS:-2}
[[ $jobs = 1 || $jobs = 2 ]] || die 'REMIX_JOBS must be 1 or 2.'
output=$(cd -- "$(dirname -- "$output")" && printf '%s/%s\n' "$PWD" "$(basename -- "$output")")
[[ ! -e $output && ! -L $output ]] || die 'The output directory must be new.'
toolchain=()
toolchain_file=${REMIX_TOOLCHAIN_FILE-$root/cmake/toolchain-jammy-x86-64-v2_v1_03.cmake}
if [[ -n $toolchain_file ]]; then
    resolved_toolchain=$(realpath -e -- "$toolchain_file") || die "Cannot resolve the Jammy toolchain file: $toolchain_file"
    toolchain=("-DCMAKE_TOOLCHAIN_FILE=$resolved_toolchain")
fi
runtime=$sdk/lib
archive_runtime=$root/runtime-v1.00
while IFS= read -r library; do
    [[ -f $sdk/lib/$library ]] || die "Release SDK is missing $library"
done < "$root/common/runtime-files-v1.00.txt"
if [[ -d $archive_runtime ]]; then
    abi=REMIX-SDK-ABI-v1.00.txt
    cmp -s -- "$archive_runtime/$abi" "$sdk/lib/$abi" ||
        die 'SDK build configuration differs from the archived runtime. Rebuild the matching release SDK.'
    (cd -- "$root" && "$grep" -F '  runtime-v1.00/' SHA256SUMS | "$nice" -n 19 "$sha256sum" --check --strict)
    runtime=$archive_runtime
fi
if [[ -n $overrides ]]; then
    overrides=$(cd -- "$overrides" && pwd -P)
    (cd -- "$overrides" && "$nice" -n 19 "$sha256sum" --check --strict "$override_checksums")
fi
umask 077
mkdir -- "$output"
touch "$output/.install-incomplete"
"$nice" -n 19 "${disc[@]}" "$kind" "$input" "$output/game"
mkdir "$output/work"
cp -R -- "$template" "$output/work/recomp"
# The manifests address ../game relative to recomp.
ln -s ../game "$output/work/game"

src=$output/work/recomp
build=$output/work/build
swapins=()
if [[ -n $overrides ]]; then
    for stem in "$integer" "$floating"; do
        cp -- "$overrides/$stem.cpp" "$src/src/$stem.cpp"
    done
    # Only the two inputs needed by CMake are copied. Recheck their bytes.
    (cd -- "$src/src" && "$grep" '\.cpp$' "$override_checksums" | "$sha256sum" --check --strict)
    option=${title^^}
    swapins=("-D${option}_SWAPIN=ON" "-D${option}_SWAPIN_FILE=$src/src/$integer.cpp"
             "-D${option}_SWAPIN_FLOAT=ON" "-D${option}_SWAPIN_FLOAT_FILE=$src/src/$floating.cpp")
fi
"$nice" -n 19 "$sdk/bin/rexglue" codegen "$src/${title}_manifest.toml"
export JAMMY_SDK_PREFIX="$sdk"
flags=''
for pair in "$output=." "$sdk=./sdk-prefix" "${JAMMY_SYSROOT:-}=./sysroot" "${JAMMY_LIBCXX_PREFIX:-}=./cxx-runtime"; do
    from=${pair%%=*}
    [[ -n $from ]] || continue
    [[ $from =~ ^[[:alnum:]_./+@-]+$ ]] || die "Unsupported characters in build path: $from"
    flags+=" -ffile-prefix-map=$pair -fmacro-prefix-map=$pair -fdebug-prefix-map=$pair"
done
CXXFLAGS="$flags" "$nice" -n 19 "$cmake" -S "$src" -B "$build" -G Ninja "${toolchain[@]}" "${swapins[@]}" \
    "-Drexglue_DIR=$sdk/lib/cmake/rexglue" "-DCMAKE_PREFIX_PATH=$sdk" -DCMAKE_BUILD_TYPE=Release \
    "-DCMAKE_CXX_COMPILER:FILEPATH=$cxx" "-DCMAKE_MAKE_PROGRAM:FILEPATH=$ninja" "-DREXGLUE_LLD=$lld" "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$output" \
    -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF
"$nice" -n 19 "$cmake" --build "$build" --parallel "$jobs" --target "$title"
[[ -x $output/$title ]] || die 'The locally generated executable is missing.'
# Include modules and transitive SDK runtimes under their loader-facing names.
while IFS= read -r library; do
    if [[ $runtime = "$archive_runtime" ]]; then
        cp -L --remove-destination -- "$runtime/$library" "$output/$library"
    elif [[ -e $output/$library ]]; then
        cmp -s -- "$runtime/$library" "$output/$library" ||
            die "Staged runtime mismatch: $library"
    else
        cp -L -- "$runtime/$library" "$output/$library"
    fi
done < "$root/common/runtime-files-v1.00.txt"
cat > "$output/launch.sh" <<'LAUNCH'
#!/usr/bin/env bash
# v1.00 — Launch from the private local installation.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
[[ ! -e $here/.install-incomplete ]] || { echo 'Installation incomplete.' >&2; exit 1; }
IFS= read -r executable < "$here/.title"
mkdir -p -- "$here/state/logs" "$here/cache"
cd -- "$here"
exec "$here/$executable" "$@" --game_data_root="$here/game" \
    --user_data_root="$here/state" --cache_root="$here/cache" --app.log_root="$here/state/logs"
LAUNCH
printf '%s\n' "$title" > "$output/.title"
chmod +x "$output/launch.sh"
unlink "$output/.install-incomplete"
printf 'Run %s/launch.sh\n' "$output"

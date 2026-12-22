#!/usr/bin/env bash
# v1.03 — Launch from the private installation with an optional graphics preset, frame rate choice and ultrawide mode.
set -euo pipefail

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
[[ ! -e $here/.install-incomplete ]] || { echo 'Installation incomplete.' >&2; exit 1; }
IFS= read -r executable < "$here/.title"

usage() {
    printf 'Usage: launch.sh [--preset original|performance|quality] [--fps 60|30] [--wide 21:9|32:9] [--print-command] [GAME OPTIONS...]\n'
}
need_value() {
    if (($# < 2)) || [[ -z $2 || $2 = --* ]]; then usage >&2; exit 2; fi
}

preset=original
fps=''
wide=''
print=0
while (($#)); do
    case $1 in
        --preset) need_value "$@"; preset=$2; shift 2 ;;
        --preset=*) preset=${1#*=}; shift ;;
        --fps) need_value "$@"; fps=$2; shift 2 ;;
        --fps=*) fps=${1#*=}; [[ -n $fps ]] || need_value "$1"; shift ;;
        --wide) need_value "$@"; wide=$2; shift 2 ;;
        --wide=*) wide=${1#*=}; shift ;;
        --print-command) print=1; shift ;;
        # Everything from the first other argument on goes to the game unchanged, as in v1.01.
        *) break ;;
    esac
done
[[ -z $fps || $fps = 60 || $fps = 30 ]] || { printf 'Use --fps 60 or --fps 30.\n' >&2; exit 2; }
[[ -z $wide || $wide = 21:9 || $wide = 32:9 ]] || { printf 'Use --wide 21:9 or --wide 32:9.\n' >&2; exit 2; }

settings=()
case $preset in
    original) ;;
    performance|quality)
        config="$here/presets/$executable-$preset-v1.00.toml"
        [[ -r $config ]] || { printf 'Preset file missing or unreadable: %s\n' "$config" >&2; exit 1; }
        settings=("--config_file=$config")
        ;;
    *)
        printf 'Use --preset original, performance, or quality.\n' >&2
        exit 2
        ;;
esac

# The capability list holds the settings this title always needs and the frame rates and ultrawide modes it offers.
capabilities=$here/launch-capabilities.txt
[[ -r $capabilities ]] || { printf 'This installation has no launcher capability list. Reinstall.\n' >&2; exit 1; }
add_settings() {
    local flag
    for flag in "$@"; do
        [[ $flag =~ ^--[a-z][a-z0-9_.]*=[A-Za-z0-9_.:]+$ ]] ||
            { printf 'Malformed setting in the launcher capability list.\n' >&2; exit 1; }
        settings+=("$flag")
    done
}
fps_entry=()
wide_entry=()
while IFS= read -r line; do
    [[ -z $line || $line = \#* ]] && continue
    read -r -a fields <<< "$line"
    case ${fields[0]} in
        setting) add_settings "${fields[@]:1}" ;;
        fps) [[ -z $fps || ${fields[1]-} != "$fps" ]] || fps_entry=("${fields[@]}") ;;
        wide) [[ -z $wide || ${fields[1]-} != "$wide" ]] || wide_entry=("${fields[@]}") ;;
        *) printf 'Unknown entry in the launcher capability list: %s\n' "${fields[0]}" >&2; exit 1 ;;
    esac
done < "$capabilities"

# Without --fps nothing about the frame rate is passed, so a config file of your own still decides.
if [[ -n $fps ]]; then
    [[ ${fps_entry[2]-} = enabled ]] ||
        { printf 'A frame rate choice of %s is not available for this title (%s). See the README.\n' "$fps" "${fps_entry[2]-not listed}" >&2; exit 1; }
    add_settings "${fps_entry[@]:3}"
fi

# Ultrawide is off unless --wide is given.
environment=()
if [[ -n $wide ]]; then
    [[ ${wide_entry[2]-} = enabled ]] ||
        { printf 'Ultrawide %s is not available for this title (%s). See the README.\n' "$wide" "${wide_entry[2]-not listed}" >&2; exit 1; }
    [[ -e $here/.wide-hooks ]] ||
        { printf 'This installation was built without the ultrawide hooks. Reinstall without --no-wide-hooks.\n' >&2; exit 1; }
    variable=${wide_entry[3]-}
    size=${wide_entry[4]-}
    [[ $variable =~ ^[A-Z][A-Z0-9_]*=[0-9]$ && $size =~ ^([1-9][0-9]{2,4})x([1-9][0-9]{2,4})$ ]] ||
        { printf 'Malformed capability entry for %s.\n' "$wide" >&2; exit 1; }
    environment=("$variable")
    settings+=("--ui.window_width=${BASH_REMATCH[1]}" "--ui.window_height=${BASH_REMATCH[2]}")
    add_settings "${wide_entry[@]:5}"
fi

# Your own game options come after the launcher's settings, so yours win.
command=("$here/$executable" "${settings[@]}" "$@" --game_data_root="$here/game"
    --user_data_root="$here/state" --cache_root="$here/cache" --app.log_root="$here/state/logs")
if ((${#environment[@]})); then
    command=(env "${environment[@]}" "${command[@]}")
fi
if ((print)); then
    printf '%q ' "${command[@]}"
    printf '\n'
    exit 0
fi
mkdir -p -- "$here/state/logs" "$here/cache"
cd -- "$here"
exec "${command[@]}"

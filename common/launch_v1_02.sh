#!/usr/bin/env bash
# v1.02 — Launch from the private installation with an optional graphics preset and optional ultrawide mode.
set -euo pipefail

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
[[ ! -e $here/.install-incomplete ]] || { echo 'Installation incomplete.' >&2; exit 1; }
IFS= read -r executable < "$here/.title"

usage() {
    printf 'Usage: launch.sh [--preset original|performance|quality] [--wide 21:9|32:9] [--print-command] [GAME OPTIONS...]\n'
}
need_value() {
    if (($# < 2)) || [[ -z $2 || $2 = --* ]]; then usage >&2; exit 2; fi
}

preset=original
wide=''
print=0
while (($#)); do
    case $1 in
        --preset) need_value "$@"; preset=$2; shift 2 ;;
        --preset=*) preset=${1#*=}; shift ;;
        --wide) need_value "$@"; wide=$2; shift 2 ;;
        --wide=*) wide=${1#*=}; shift ;;
        --print-command) print=1; shift ;;
        # Everything from the first other argument on goes to the game unchanged, as in v1.01.
        *) break ;;
    esac
done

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

# Ultrawide is off unless --wide is given. The capability manifest lists what this title offers.
environment=()
if [[ -n $wide ]]; then
    [[ $wide = 21:9 || $wide = 32:9 ]] || { printf 'Use --wide 21:9 or --wide 32:9.\n' >&2; exit 2; }
    capabilities=$here/launch-capabilities-v1.00.txt
    [[ -r $capabilities ]] || { printf 'This installation has no launcher capability list.\n' >&2; exit 1; }
    entry=()
    while IFS= read -r line; do
        [[ -z $line || $line = \#* ]] && continue
        read -r -a fields <<< "$line"
        if [[ ${fields[0]} = wide && ${fields[1]-} = "$wide" ]]; then
            entry=("${fields[@]}")
            break
        fi
    done < "$capabilities"
    if ((${#entry[@]} == 0)) || [[ ${entry[2]-} != enabled ]]; then
        printf 'Ultrawide %s is not available for this title (%s). See the README.\n' "$wide" "${entry[2]-not listed}" >&2
        exit 1
    fi
    [[ -e $here/.wide-hooks ]] ||
        { printf 'This installation was built without the ultrawide hooks. Reinstall without --no-wide-hooks.\n' >&2; exit 1; }
    ((${#entry[@]} >= 5)) || { printf 'Malformed capability entry for %s.\n' "$wide" >&2; exit 1; }
    variable=${entry[3]}
    size=${entry[4]}
    [[ $variable =~ ^[A-Z][A-Z0-9_]*=[0-9]$ && $size =~ ^([1-9][0-9]{2,4})x([1-9][0-9]{2,4})$ ]] ||
        { printf 'Malformed capability entry for %s.\n' "$wide" >&2; exit 1; }
    environment=("$variable")
    settings+=("--ui.window_width=${BASH_REMATCH[1]}" "--ui.window_height=${BASH_REMATCH[2]}")
    for flag in "${entry[@]:5}"; do
        [[ $flag =~ ^--[a-z][a-z0-9_.]*=[A-Za-z0-9_.:]+$ ]] ||
            { printf 'Malformed capability flag for %s.\n' "$wide" >&2; exit 1; }
        settings+=("$flag")
    done
fi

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

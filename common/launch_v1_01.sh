#!/usr/bin/env bash
# v1.01 — Launch from the private installation with an optional graphics preset.
set -euo pipefail

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
[[ ! -e $here/.install-incomplete ]] || { echo 'Installation incomplete.' >&2; exit 1; }
IFS= read -r executable < "$here/.title"

preset=original
case ${1-} in
    --preset)
        if (($# < 2)); then
            printf 'Use --preset original, performance, or quality.\n' >&2
            exit 2
        fi
        preset=$2
        shift 2
        ;;
    --preset=*)
        preset=${1#*=}
        shift
        ;;
esac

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

mkdir -p -- "$here/state/logs" "$here/cache"
cd -- "$here"
exec "$here/$executable" "${settings[@]}" "$@" --game_data_root="$here/game" \
    --user_data_root="$here/state" --cache_root="$here/cache" --app.log_root="$here/state/logs"

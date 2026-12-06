#!/usr/bin/env bash
# v1.11 — Regenerate kid_remix locally.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)

default_overrides=(--overrides-dir "$here/../../override-publish-v1.02/kid")
for arg in "$@"; do
    if [[ $arg == --overrides-dir ]]; then
        default_overrides=()
        break
    fi
done
exec bash "$here/../../common/install_owned_disc_v1_09.sh" kid kid_remix "$here" \
    kid_overrides_v1_05 kid_overrides_float_v1_02 "${default_overrides[@]}" "$@"

#!/usr/bin/env bash
set -euo pipefail

engine_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
quackle_dir=$(cd -- "${QUACKLE_DIR:-$engine_dir/../quackle}" && pwd)
quackle_app="$quackle_dir/build-qt/Quackle"
if [[ ! -x "$quackle_app" ]]; then
    printf 'Build the patched Qt app first (see README.md): %s\n' "$quackle_app" >&2
    exit 1
fi
make -C "$engine_dir" "QUACKLE=$quackle_dir" "QUACKLE_LIB=$quackle_dir/build-qt/libquackle/libquackle.a" build/engine build/nwl23.txt

export QUACKLE_INDEPENDENT_ENGINE="$engine_dir/build/engine"
export QUACKLE_INDEPENDENT_WORDS="$engine_dir/build/nwl23.txt"
export QUACKLE_NATIVE_MATCH=1
cd -- "$quackle_dir"
exec flock --nonblock --no-fork "$engine_dir/build/batch.lock" "$quackle_app"

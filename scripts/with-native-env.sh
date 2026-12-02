#!/bin/sh
# Compatibility convenience only. All shared tools use Python directly.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
exec python3 "$ROOT/scripts/native_env.py" "$@"

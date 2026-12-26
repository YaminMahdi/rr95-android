#!/usr/bin/env bash
# Build rr95 for Android. Run scripts/setup_android.py once first.
# Without arguments this builds the release APK; use --both for releases with and without assets/data.
set -euo pipefail
cd "$(dirname "$0")"
if command -v python3 >/dev/null 2>&1 && python3 -c '' >/dev/null 2>&1; then
    python=python3
elif command -v python >/dev/null 2>&1 && python -c '' >/dev/null 2>&1; then
    python=python
else
    echo "Python 3.11 or newer is required." >&2
    exit 1
fi
exec "$python" scripts/build_android.py "$@"

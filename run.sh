#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
bash build.sh
python3 tools/check.py | tee results/comparison.txt
if command -v gcc >/dev/null; then
    python3 tests/host.py | tee results/host.log
else
    echo "Host tests skipped. Install native GCC for tests/host.py."
fi

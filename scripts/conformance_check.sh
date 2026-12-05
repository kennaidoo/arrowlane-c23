#!/usr/bin/env bash
# Fail when docs/conformance.md no longer matches a fresh generation.
set -euo pipefail
cd "$(dirname "$0")/.."

reference="${ARROWLANE_REF:-../arrowlane}"
if [ ! -d "$reference/src" ]; then
    echo "RESULT: SKIP conformance=no-reference path=$reference"
    exit 0
fi

mkdir -p build
bash scripts/conformance.sh build/conformance-current.md >/dev/null
if cmp -s build/conformance-current.md docs/conformance.md; then
    echo "RESULT: PASS conformance=current"
    exit 0
fi
diff -u docs/conformance.md build/conformance-current.md | head -40 || true
echo "RESULT: FAIL conformance=drift"
exit 1

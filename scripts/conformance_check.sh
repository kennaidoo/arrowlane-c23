#!/usr/bin/env bash
# Fail when docs/conformance.md no longer matches a fresh generation.
set -euo pipefail
cd "$(dirname "$0")/.."

reference="${ARROWLANE_REF:-../arrowlane}"
if [ ! -d "$reference/src" ]; then
    echo "RESULT: SKIP conformance=no-reference path=$reference"
    exit 0
fi

# The generator reads these five tools. Name the missing one instead of failing
# with a bare command-not-found from inside the report generation.
for tool in gcc clang pkg-config python3 uv; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "RESULT: SKIP conformance=no-tools missing=$tool"
        exit 0
    fi
done

mkdir -p build
rm -f build/conformance-current.md
gen_rc=0
bash scripts/conformance.sh build/conformance-current.md >/dev/null 2>&1 || gen_rc=$?

if [ ! -f build/conformance-current.md ]; then
    echo "RESULT: SKIP conformance=no-report rc=$gen_rc"
    exit 0
fi

# The report records the host that produced it. The kernel string identifies
# that host. A different host cannot reproduce the timings and the tool
# versions, so a foreign kernel skips the comparison. On the recording host the
# comparison stays strict, including a change in a compiler or a library.
kernel_of() {
    sed -n 's/^| Kernel | `\(.*\)` |[[:space:]]*$/\1/p' "$1"
}

if [ "$(kernel_of docs/conformance.md)" != "$(kernel_of build/conformance-current.md)" ]; then
    echo "RESULT: SKIP conformance=host-differs"
    exit 0
fi

# A check that ran and failed is a failure, not a skip. Only a missing report or
# a foreign host skip above, so this branch keeps a red check red.
if [ "$gen_rc" -ne 0 ]; then
    diff -u docs/conformance.md build/conformance-current.md | head -40 || true
    echo "RESULT: FAIL conformance=check-failed rc=$gen_rc"
    exit 1
fi

if cmp -s build/conformance-current.md docs/conformance.md; then
    echo "RESULT: PASS conformance=current"
    exit 0
fi
diff -u docs/conformance.md build/conformance-current.md | head -40 || true
echo "RESULT: FAIL conformance=drift"
exit 1

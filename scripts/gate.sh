#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."

make clean
make
make test
python3 tests/test_perf_gate.py
make fuzz-deterministic
make asan-test

# The clang leg. gcc is the default compiler, so a construct only clang rejects
# would ship unnoticed. It ends on a gcc build because `make` does not track the
# compiler: leaving clang objects in build/ would generate docs/conformance.md
# from a clang binary, which is a silent falsehood in a tracked artefact.
make clean
make CC=clang
make CC=clang test
make clean
make

make conformance-check
REFERENCE="${ARROWLANE_REF:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/../arrowlane}"
# The reference interop needs a sibling checkout of arrowlane. A public clone has
# none, so skip it there and say so. A present reference still fails the gate.
ref_state=skipped
if [ -d "$REFERENCE/src" ]; then
    ref_state=checked
    ARROWLANE_SRC="${ARROWLANE_SRC:-$REFERENCE/src}"
    export ARROWLANE_SRC
    PY="uv run --project $REFERENCE python"
    $PY interop/check_wire.py --exe build/aln --lanes json,ipc,ipc-zstd
    $PY interop/check_schema.py --exe build/aln
    $PY interop/check_ipc_body.py --exe build/aln
    $PY interop/check_select.py --exe build/aln
else
    echo "RESULT: SKIP reference-interop reason=no-reference path=$REFERENCE"
fi
bash tests/test_cli.sh
./build/aln shm-roundtrip --rows 500

formal=not-run
CBMC_IMAGE=ghcr.io/diffblue/cbmc:6.11.0
docker_ok=0

if ! command -v docker >/dev/null 2>&1; then
    echo "formal: NOT RUN (docker not installed)"
elif ! docker info >/dev/null 2>&1; then
    echo "formal: NOT RUN (docker daemon unavailable)"
elif ! docker image inspect "$CBMC_IMAGE" >/dev/null 2>&1; then
    if ! docker pull "$CBMC_IMAGE" >/dev/null 2>&1; then
        echo "formal: NOT RUN (cannot pull $CBMC_IMAGE)"
    else
        docker_ok=1
    fi
else
    docker_ok=1
fi

if [ "$docker_ok" -eq 1 ]; then
    prefix_rc=0
    prefix_out=$(docker run --rm -v "$PWD":/src -w /src "$CBMC_IMAGE" cbmc --c23 \
        --function check_prefix --unwind 4 --bounds-check --pointer-check \
        -Iinclude tools/cbmc_harness.c src/aln_prefix.c src/aln_core.c 2>&1) \
        || prefix_rc=$?
    if [ "$prefix_rc" -eq 0 ] && grep -q 'VERIFICATION SUCCESSFUL' <<<"$prefix_out"; then
        token_rc=0
        token_out=$(docker run --rm -v "$PWD":/src -w /src "$CBMC_IMAGE" cbmc --c23 \
            --function check_tokenizer --unwind 12 --bounds-check --pointer-check \
            -Iinclude tools/cbmc_harness.c src/aln_json.c src/aln_core.c 2>&1) \
            || token_rc=$?
        if [ "$token_rc" -eq 0 ] && grep -q 'VERIFICATION SUCCESSFUL' <<<"$token_out"; then
            formal=pass
        elif grep -q 'PARSING ERROR\|syntax error' <<<"$token_out"; then
            echo "formal: NOT RUN (CBMC 6.11.0 cannot parse C23 static constexpr)"
        else
            echo "$token_out"
            echo "formal: FAILED"
            exit 1
        fi
    elif grep -q 'PARSING ERROR\|syntax error' <<<"$prefix_out"; then
        echo "formal: NOT RUN (CBMC 6.11.0 cannot parse C23 static constexpr)"
    else
        echo "$prefix_out"
        echo "formal: FAILED"
        exit 1
    fi
fi

if [ "$ref_state" = checked ]; then
    bash scripts/conformance.sh
else
    echo "RESULT: SKIP conformance-report reason=no-reference"
fi

echo "RESULT: PASS formal=${formal} reference=${ref_state}"

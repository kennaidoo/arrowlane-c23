#!/usr/bin/env bash
# Print the commit the formatting ratchet diffs against.
#
# `git clang-format --diff HEAD` is a no-op in a fresh checkout, because the
# working tree equals HEAD. The base must name the commit this work started
# from, so the ratchet sees exactly the lines the branch introduced.
#
# CI passes LINT_BASE from the push event. Never point CI at origin/main: on a
# push to main that equals HEAD and reproduces the no-op this script exists to
# prevent.
set -uo pipefail

base="${LINT_BASE:-}"

# A zero SHA means a new branch: there is no previous commit to diff against.
case "$base" in
    '' | 0000000000000000000000000000000000000000) base='' ;;
esac

if [ -z "$base" ]; then
    for candidate in origin/main origin/HEAD; do
        if git rev-parse --verify --quiet "$candidate^{commit}" >/dev/null 2>&1; then
            base="$candidate"
            break
        fi
    done
fi

if [ -z "$base" ] || ! git rev-parse --verify --quiet "$base^{commit}" >/dev/null 2>&1; then
    echo "SKIP"
    exit 0
fi

echo "$base"

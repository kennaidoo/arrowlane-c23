#!/usr/bin/env bash
# Run every lint and hygiene rule this repository enforces.
#
#   scripts/lint.sh            the whole tree
#   scripts/lint.sh --staged   only the files staged for commit
#
# Exit 0 when clean, 1 when any rule fails. A missing tool prints SKIP and does
# not fail the run, so a fresh clone is never blocked by a tool the contributor
# has not installed yet.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1

PATH="$HOME/.local/bin:$PATH"
export PATH

staged=0
[ "${1:-}" = "--staged" ] && staged=1

files=()
if [ "$staged" -eq 1 ]; then
    while IFS= read -r f; do files+=("$f"); done < <(git diff --cached --name-only --diff-filter=ACMR)
    [ "${#files[@]}" -eq 0 ] && exit 0
fi

fail=0
fails=()

note() { printf '%s\n' "$*"; }
bad() { fails+=("$*"); fail=1; }

# ---------------------------------------------------------------- C formatting
# A changed-lines ratchet, never a whole-file reformat. The tree carries about
# 1350 lines of disagreement with the house style, most of it in hot loops.
# git clang-format prints "no modified files to format" when there is nothing to
# do, so only a real unified diff counts as a failure.
clang_diff() {
    local out base
    if [ "$staged" -eq 1 ]; then
        out=$(git clang-format --diff --staged 2>&1) || true
    else
        # Not HEAD. In a fresh checkout the worktree equals HEAD, so diffing
        # against HEAD reports nothing and the ratchet silently stops working.
        base=$(bash scripts/lint_base.sh)
        if [ "$base" = "SKIP" ]; then
            note "SKIP C formatting: no base commit to diff against"
            return 1
        fi
        if [ "$(git rev-parse "$base")" = "$(git rev-parse HEAD)" ]; then
            # The guard below cannot see anything when base is HEAD. Say so,
            # so a green run is not mistaken for a checked one.
            note "NOTE: formatting base equals HEAD, the C leg proves nothing"
        fi
        out=$(git clang-format --diff "$base" 2>&1) || true
    fi
    case "$out" in
        *"diff --git"*) return 0 ;;
        *) return 1 ;;
    esac
}

if command -v git-clang-format >/dev/null 2>&1 || [ -x /usr/bin/git-clang-format ]; then
    note "C formatting tool: $(clang-format --version 2>/dev/null | head -1)"
    if clang_diff; then
        bad "C formatting: changed lines do not match .clang-format (run 'git clang-format')"
    fi
else
    note "SKIP C formatting: git-clang-format absent"
fi

# ------------------------------------------------------------------------ Python
if command -v ruff >/dev/null 2>&1; then
    if [ "$staged" -eq 1 ]; then
        py=()
        for f in "${files[@]}"; do case "$f" in *.py) py+=("$f") ;; esac; done
        if [ "${#py[@]}" -gt 0 ]; then
            ruff check "${py[@]}" >/dev/null || bad "ruff check failed"
            ruff format --check "${py[@]}" >/dev/null || bad "ruff format: run 'ruff format'"
        fi
    else
        ruff check . >/dev/null || bad "ruff check failed"
        ruff format --check . >/dev/null || bad "ruff format: run 'ruff format'"
    fi
else
    note "SKIP python: ruff absent (uv tool install ruff)"
fi

# ------------------------------------------------------------------------- Shell
# Severity is pinned here, not in .shellcheckrc: "severity" is not a valid
# directive there and shellcheck ignores it with SC1107.
if command -v shellcheck >/dev/null 2>&1; then
    sh=()
    if [ "$staged" -eq 1 ]; then
        for f in "${files[@]}"; do case "$f" in *.sh|.githooks/*) sh+=("$f") ;; esac; done
    else
        while IFS= read -r f; do sh+=("$f"); done < <(git ls-files '*.sh')
        # The hooks in .githooks/ carry no .sh suffix, so git ls-files '*.sh'
        # misses them. They are shell scripts and are linted like the rest.
        while IFS= read -r f; do sh+=("$f"); done < <(git ls-files '.githooks/*')
    fi
    if [ "${#sh[@]}" -gt 0 ]; then
        shellcheck -x -S warning "${sh[@]}" || bad "shellcheck failed"
    fi
else
    note "SKIP shell: shellcheck absent"
fi

# -------------------------------------------------------------------------- YAML
if command -v yamllint >/dev/null 2>&1; then
    yml=()
    if [ "$staged" -eq 1 ]; then
        for f in "${files[@]}"; do case "$f" in *.yml|*.yaml) yml+=("$f") ;; esac; done
    else
        while IFS= read -r f; do yml+=("$f"); done < <(git ls-files '*.yml' '*.yaml')
    fi
    if [ "${#yml[@]}" -gt 0 ]; then
        yamllint "${yml[@]}" || bad "yamllint failed"
    fi
else
    note "SKIP yaml: yamllint absent (uv tool install yamllint)"
fi

# ----------------------------------------------------------------------- Hygiene
# These rules currently measure zero on the tree, so the check starts green.
if [ "$staged" -eq 1 ]; then
    hyg=("${files[@]}")
else
    hyg=()
    while IFS= read -r f; do hyg+=("$f"); done < <(git ls-files)
fi

for f in "${hyg[@]}"; do
    case "$f" in
        tests/fixtures/*) continue ;;   # hash pinned, binary, never normalised
        *.aln|*.ipc|*.payload|*.frame|*.schema) continue ;;
    esac
    [ -f "$f" ] || continue

    if grep -Iq . "$f" 2>/dev/null; then
        if grep -qU $'\r' "$f" 2>/dev/null; then
            bad "$f: CRLF line ending, this repository uses LF"
        fi
        if grep -nE ' +$' "$f" >/dev/null 2>&1; then
            bad "$f: trailing whitespace"
        fi
        if grep -q $'\u2014' "$f" 2>/dev/null; then
            bad "$f: em dash, use a comma, a colon or a full stop"
        fi
        if [ -s "$f" ] && [ -n "$(tail -c 1 "$f")" ]; then
            bad "$f: missing final newline"
        fi
    fi
done

if [ "$fail" -eq 0 ]; then
    echo "RESULT: PASS lint"
    exit 0
fi
printf '%s\n' "${fails[@]}"
echo "RESULT: FAIL lint failures=${#fails[@]}"
exit 1

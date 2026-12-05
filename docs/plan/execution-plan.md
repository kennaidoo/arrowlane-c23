# Execution plan: arrowlane-c23

**Goal:** Run the 36-task implementation plan at
`~/Work/.hermes/plans/2026-11-25_221437-arrowlane-c23-linux.md` to a
verified `make gate` PASS, one task per subagent, with a first-party check after
every task.

**Supersedes:** `~/Work/.hermes/plans/2026-11-25_223500-execute-arrowlane-c23.md`.
That draft puts the flatbuffer spike before Task 1, but the spike it names compiles
`src/aln_flatbuf.c`, which Task 16 creates. The order below is the one that can run.

## Current context, measured 2026-11-26 07:38 SAST

| Fact | Value | Check |
|---|---|---|
| Plan file | 215,264 bytes, 36 tasks, 10 phases | `wc -c` |
| Plan validator | PASS, 282 fences balanced, 0 em dashes | `validate_plan_blocks.py` |
| Target repo | absent | `test -d .../arrowlane-c23` |
| Reference repo | clean, `c364a76` | `git status`, `git log -1` |
| Reference venv | absent, `.venv/` is gitignored | `test -d`, `.gitignore` |
| Python reference | 3.14.9, pyarrow 26.0.0 pinned | `uv python list`, `uv.lock` |
| gcc | 16.2.1 | `gcc -dumpversion` |
| clang | 23.1.3 | `clang -dumpversion` |
| zstd | 1.5.7 | `pkg-config --modversion libzstd` |
| Docker | 29.9.2, server reachable | `docker info` |
| Disk | 118G free on `/home` | `df -h` |
| Git identity | Kennedy Naidoo, kennedynaidoo@outlook.com | `git config --global` |
| `/dev/shm` | writable, 7.8G | `df -h /dev/shm` |

### Readiness finding: the flatbuffer writer is a real gate, not a formality

During planning, a standalone one-field schema writer was built and tested
against pyarrow 26.0.0. It produced a 128 byte message with the correct
`FFFFFFFF` prefix and a 120 byte flatbuffer. pyarrow rejected it:

```text
OSError: Invalid flatbuffers message.
```

The cause is in the table, vtable or union offset layout. That probe is evidence
for two things:

1. The flatbuffer writer is the top risk in the plan, as the review said.
2. A 30 minute spike is optimistic. The gate below gives it 2 hours and a named
   fallback.

Do not start Task 17 until the spike prints `id: int64`.

## Architecture of the run

One subagent per task, sequential, on one local `main` branch. Each child gets
only its task slice plus the shared conventions, never the whole 215 KB plan. The
parent re-runs every expected command and records the observed output in a
ledger. A task is `verified` only after that second run. A failed task gets two
repair rounds, then the run stops and reports BLOCKED.

## Step 0: Preflight, 10 minutes

Run these exactly. Stop on the first mismatch.

```bash
cd ~/projects/personal-projects
test ! -e arrowlane-c23 && echo "repo absent"
test -f ~/Work/.hermes/plans/2026-11-25_221437-arrowlane-c23-linux.md && echo "plan present"
gcc -dumpversion
clang -dumpversion
pkg-config --modversion libzstd
docker info --format '{{.ServerVersion}}'
df -h /home | tail -1
```

Expected: `repo absent`, `plan present`, `16`, `23.1.3`, `1.5.7`, `29.9.2`, a
disk line with more than 50G available.

Create the Python reference environment. This is the only step that touches the
reference repository, and it only creates the gitignored `.venv`:

```bash
cd ~/projects/personal-projects/arrowlane
uv sync --frozen --extra dev
uv run python -c 'import pyarrow, orjson; print(pyarrow.__version__, orjson.__version__)'
```

Expected: `26.0.0 3.13.0` (orjson may be a later 3.x; pyarrow must be 26.0.0).

If `uv sync` fails, stop and report P5 unmet. Do not generate fixtures against a
different pyarrow.

## Step 1: Create the task extractor and the ledger, 10 minutes

**Files:**
- Create: `~/Work/.hermes/plans/arrowlane-c23-extract.py`
- Create: `~/Work/.hermes/plans/arrowlane-c23-ledger.md`

### 1a. Extractor

```python
#!/usr/bin/env python3
"""Print one task slice plus the shared conventions from the arrowlane plan."""

from __future__ import annotations

import argparse
import re
from pathlib import Path

PLAN = Path.home() / "Work/.hermes/plans/2026-11-25_221437-arrowlane-c23-linux.md"


def section(text: str, heading: str) -> str:
    start = text.index(heading)
    body = text[start + len(heading):]
    match = re.search(r"(?m)^(## |### Task )", body)
    return heading + (body[: match.start()] if match else body)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("task", type=int)
    args = parser.parse_args()
    text = PLAN.read_text(encoding="utf-8")
    marker = f"### Task {args.task}:"
    if marker not in text:
        raise SystemExit(f"task {args.task} not found")
    body = text[text.index(marker):]
    match = re.search(r"(?m)^(### Task \d+:|## )", body[4:])
    end = 4 + match.start() if match else len(body)
    print("# Execution slice")
    print(f"Plan: {PLAN}")
    print()
    print(section(text, "## Conventions for every task"))
    print(section(text, "## Lookup tables and pre-baked math"))
    print(body[:end])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
```

Verify:

```bash
python3 ~/Work/.hermes/plans/arrowlane-c23-extract.py 3 > /tmp/task03.md
head -5 /tmp/task03.md
grep -c '^### Task ' /tmp/task03.md
grep -c '^### Task 3:' /tmp/task03.md
```

Expected: the header lines, then `1`, then `1`. A slice must contain exactly one
task heading. If it contains `### Task 4`, the slice is too wide; stop and fix the
extractor.

### 1b. Ledger

Create `~/Work/.hermes/plans/arrowlane-c23-ledger.md` with this header:

```markdown
# arrowlane-c23 execution ledger

One row per task. `verified` requires a second run by the parent, with the exact
command and its raw output pasted into Observed.

| Task | Status | Commit | Command | Observed | Reviewer |
|---|---|---|---|---|---|
```

Status values: `pending`, `red`, `green`, `verified`, `blocked`.

Rule: no row moves to `verified` on a child's claim. The parent runs the command.

## Step 2: Tranche A, Tasks 1 to 16, about 4 hours

For each task number in 1..16, run the per-task loop in Step 6. Tasks 1 and 2
create the repository and the C23 matrix, so run them first and check the build
before any other task.

Gate at the end of Task 16:

```bash
cd ~/projects/personal-projects/arrowlane-c23
make clean && make test
```

Expected: `RESULT: PASS` with `failures=0`, including the golden frame test, the
eight digests and the schema read tests.

## Step 3: The flatbuffer spike, Task 17 Step 0, timebox 2 hours

Extract Task 17 and execute only Step 0. It builds a one-field `Schema` with
`Int(64, signed)` and reads it back with pyarrow.

```bash
python3 ~/Work/.hermes/plans/arrowlane-c23-extract.py 17 > /tmp/task17.md
```

Follow Step 0 exactly. Gate:

```bash
uv run --project ~/projects/personal-projects/arrowlane \
  python -c "import pyarrow as pa; s=pa.ipc.read_schema(pa.BufferReader(open('/tmp/spike.schema','rb').read())); print(s)"
```

Expected: one field, `id: int64`.

If pyarrow rejects the message:

1. Fix only `/tmp/spike_schema.c`. Do not touch committed sources.
2. Compare the spike's vtable and union offsets with the 480 byte reference
   schema message at `tests/fixtures/golden3.schema` (base64; decode it first).
3. After 2 hours without a pass, stop. Do not start Task 17. Report the exact
   pyarrow error and the last spike bytes.
4. Fallback option, only with Kennedy's approval: port
   `arrowlane-cpp/src/flatbuf.cpp` and `src/schema_message.cpp` line by line into
   C, then retest the spike.

## Step 4: Tranche B, Tasks 17 to 26, about 6 hours

Same per-task loop. Task 17 implements the schema writer that the spike proved.
Task 19 must match the measured IPC buffer offsets exactly. Task 23 must match
the 388 selector cases.

Gate at the end of Task 26:

```bash
cd ~/projects/personal-projects/arrowlane-c23
bash scripts/gate.sh
```

Expected: `RESULT: PASS`, with the wire check, schema check, 18 of 18 IPC buffers
and `OK: 388 cases`.

Stop line: if `check_wire.py` fails on schema alone, run `check_schema.py` first
to separate a flatbuffer defect from a value defect. Do not weaken either check.

## Step 5: Tranches C and D, Tasks 27 to 36, about 6 hours

Same loop.

- Task 28, CBMC: if the image pulls and the check runs, it must pass. Record
  `NOT RUN` only when Docker or the image is unavailable, with the exact error.
- Task 29: adopt a candidate only on a median ratio at or under 0.90 with the
  range under 1.00, and only when the 606 byte payload and all digests are
  unchanged.
- Task 33: zero `al-*` files left in `/dev/shm` after the run.
- Task 35: the baseline is recorded on this host; another host needs its own.

Final gate:

```bash
cd ~/projects/personal-projects/arrowlane-c23
make gate
```

Expected: `RESULT: PASS`, and `formal=` reflects what actually ran.

## Step 6: The per-task loop, used by Steps 2, 4 and 5

1. Extract the slice:
   `python3 ~/Work/.hermes/plans/arrowlane-c23-extract.py N > /tmp/taskNN.md`
2. Dispatch one child with this exact context block plus the slice:

```text
Repo: ~/projects/personal-projects/arrowlane-c23
Branch: main
Do only the task in the slice. Use TDD: run the failing test first and keep its
output. Touch only the files in the task's Files list. Do not push, do not amend,
do not edit the plan. One commit with the exact message from the task.
Return: the commit SHA, the RED command and output, the GREEN command and output,
and any deviation from the task.
```

3. Verify first-party:

```bash
cd ~/projects/personal-projects/arrowlane-c23
git log -1 --format='%h %s'
git show --stat --oneline HEAD
git diff --check HEAD^ HEAD
```

Expected: one commit, the message from the task, only the listed files, no
whitespace errors.

4. Re-run the task's `Expected:` command and paste the raw output into the ledger.
5. For code tasks, also run `make asan-test`. A failure is a task failure.
6. Mark `verified` only when 3, 4 and 5 pass. Otherwise repair.

Repair rules:

- Two rounds per task. The child fixes, commits again (or the parent reverts with
  `git revert` and re-dispatches).
- Never `git reset --hard` without Kennedy's explicit approval.
- After two failed rounds, mark `blocked`, stop the run, and report observed
  against expected.
- If Tasks 16 to 20 exceed 15 minutes or two repair rounds, split the task at its
  step boundaries and record the split in the ledger. Those tasks are larger than
  the 5 minute rule.

## Tests and validation per task

| Check | Command | Pass condition |
|---|---|---|
| Build | `make` | exit 0, `built build/aln` |
| Unit suite | `make test` | `RESULT: PASS`, `failures=0` |
| Sanitizers | `make asan-test` | `RESULT: PASS`, no ASan report |
| Commit shape | `git show --stat HEAD` | only the task's files |
| Message | `git log -1 --format=%s` | the task's commit line |
| Task oracle | the task's `Expected:` command | the exact recorded output |
| Ledger | `grep '| N |' ledger` | status `verified`, observed output present |

## Risks and stop lines

| Risk | Signal | Response |
|---|---|---|
| Reference env fails | `uv sync` non-zero | Stop at Step 0, report P5 unmet |
| Flatbuffer spike fails | pyarrow `Invalid flatbuffers message` | 2 hour timebox, then stop or port the C++ builder with approval |
| Golden frame mismatch | Task 13 `CHECK_BYTES` fails | Stop: prefix, header order or base64 is wrong |
| IPC buffer mismatch | `check_ipc_body.py` names a buffer | Fix padding before contents; compare buffer by buffer |
| Schema mismatch | `check_schema.py` fails | Fix the writer; do not weaken the check |
| Selector mismatch | `check_select.py` fails | Fix the model or order; do not edit the cases |
| CBMC cannot parse C23 | front-end error | Record `NOT RUN`, keep V4, continue |
| Two tasks fail the same way | repeated error signature | Stop and re-interrogate the plan |
| Timebox reached | after Task 16, 26 or 32 | Stop at that gate, report what ran and what did not |

## Deliverables

- The repository at `~/projects/personal-projects/arrowlane-c23`.
- One commit per task, 36 in total, each with the plan's message.
- `execution-ledger.md` with every task `verified` and the raw output.
- `make gate` printing `RESULT: PASS`.
- `docs/conformance.md` with no unexpected `NOT RUN`.
- A final report: tasks verified, tasks blocked, checks not run, and the exact
  commands behind each claim.

## Scope decision, recorded 2026-11-26

Kennedy commits to all 36 tasks. The run proceeds through Task 36 and the final
`make gate`, including the differential fuzz, allocation injection, perf budgets
and the conformance report. The stop lines and timeboxes still gate each tranche:
a failed spike, a persistent mismatch, or a timebox can halt the run, but the
commitment is the full plan.

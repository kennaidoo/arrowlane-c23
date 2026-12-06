# Contributing

## Build

```bash
make
```

The build needs gcc 15 or later, or clang 19 or later, and `libzstd`. The code
is ISO C23: the makefile passes `-std=c23` and `-Werror`. The tests use
`#embed`, which gcc 14 does not implement, so an older compiler fails the build
with `invalid preprocessing directive #embed`. That failure is intended.

## Test

```bash
make test          # unit, property and deterministic fuzz tests
make alloc-test    # allocation failure injection
make lint          # every lint and hygiene rule
make gate          # the full proof, see below
make coverage      # gcov meter with a 70 percent floor
make lib           # static archive build/libaln.a
make install       # stage headers, archive, binary and pkg-config
```

`make gate` runs a clean build, the unit tests, AddressSanitizer and
UndefinedBehaviorSanitizer, the deterministic fuzz loop, the CLI test, the
shared memory round trip, the performance gate against `bench/baseline.json`,
and the conformance report.

The interop stage compares this implementation against the Arrowlane reference
implementation. That stage needs a sibling checkout:

```bash
git clone https://github.com/kennaidoo/arrowlane ../arrowlane
```

Set `ARROWLANE_REF` to use a checkout at another path. When the sibling is
absent, the interop stage prints `RESULT: SKIP reference-interop
reason=no-reference` and the rest of the gate still runs. A present reference
that fails still fails the gate.

`make conformance-check` regenerates the conformance report into `build/` and
compares it with `docs/conformance.md`. The report records the host it ran on,
so this check is meaningful on the recording host and skips elsewhere.

## Code rules

- ISO C23 only. No GNU extensions. `-Wpedantic` is on and it is an error.
- Every public function returns a typed status. No `exit`, no `abort`, and no
  global error variable in library code.
- One owner per allocation. Every free is idempotent.
- Validate a declared length against its cap before you use it.
- The library does not set process-wide allocator policy. No `mallopt`, no
  `M_MMAP_THRESHOLD`.
- A change to a hot path lands only with a measured median win of at least
  10 percent, measured in the same round as the change.

## Lint rules and the pre-commit hook

Enable the hooks once per clone:

```bash
git config core.hooksPath .githooks
```

Two hooks run from that path:

| Hook | Runs | Cost |
|---|---|---|
| `pre-commit` | `scripts/lint.sh --staged`, formatting and lint on the files you are committing | 0.07 s for one staged file |
| `pre-push` | `make clean` then `make test`, so a red suite cannot leave the machine | 3.56 s |

`make lint` over the whole tree costs 0.87 s. A full `make gate` is minutes and
belongs in CI and in a deliberate local run, not in a hook.

`pre-push` starts with `make clean` for a measured reason. A `make coverage` run
leaves gcov instrumented objects in `build/`, and a later plain build then fails
to link with `undefined reference to __gcov_init`. That is a stale artifact, not
a code failure, so the hook always starts clean.

The pre-commit hook runs `scripts/lint.sh --staged`, so it checks only the files
you are committing. `make lint` runs the same rules over the whole tree.

What the gate enforces:

| Rule | Tool | Scope |
|---|---|---|
| C formatting | `git clang-format --diff` | Changed lines only |
| Python lint and format | `ruff check`, `ruff format --check` | Every `.py` file |
| Shell | `shellcheck -x -S warning` | Every `.sh` file |
| YAML | `yamllint` | Workflows |
| No CRLF, no trailing whitespace, final newline present | `scripts/lint.sh` | Every text file |
| No em dash character | `scripts/lint.sh` | Every text file |

C formatting is a **changed-lines ratchet**. The tree predates `.clang-format`
by about 1,350 lines, most of it inside hot loops, so a whole-file reformat is
not allowed. Format the lines you touch:

```bash
git clang-format          # working tree
git clang-format --staged # the index
```

A missing tool prints `SKIP` and does not fail the run, so a fresh clone is
never blocked. Install the tools with:

```bash
uv tool install ruff
uv tool install yamllint
```

`shellcheck` comes from the distribution package of the same name. Run
`uv tool install shellcheck-py` or install the package, whichever your platform
makes easier.

`clang-format` and `git-clang-format` must be version `23.1.5`, the version that
produced the committed formatting:

```bash
uv tool install clang-format==23.1.5
```

That puts both commands in `~/.local/bin`, which `scripts/lint.sh` already adds
to `PATH`. CI pins the same version and fails the job when the resolved
formatter is anything else, so a mismatch shows up as a red lint job rather
than as a silent pass.

`clang-tidy` is **advisory, not gating**. The current tree reports 183 findings,
dominated by 119 `bugprone-signed-bitwise` inside the CRC and hex hot paths, and
5 findings remain even with the narrow `clang-analyzer` subset. Fixing them is a
code change to a hot path and needs the measured win above. Run it by hand:

```bash
clang-tidy src/aln_crc32.c -- -std=c23 -Iinclude -D_GNU_SOURCE
```

## Performance baseline

`bench/baseline.json` is re-recorded only when the host or the toolchain
changes. Do not re-record it to make a red gate green after a code change.
Prove the cause first.

## Commits

- One logical change per commit.
- The message says what changed and why, in the imperative mood.
- Run `make test` before you commit. Run `make gate` before you open a pull
  request.
- Do not use the em dash character in code, comments or documentation.

## Pull requests

- Keep a pull request focused on one change.
- State the commands you ran and their result.
- A behaviour change needs a test. A documentation, comment or formatting
  change does not.

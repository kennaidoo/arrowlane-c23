# Bounded model checking

## Scope

Two parsers are in scope:

- `aln_prefix_read` in `src/aln_prefix.c`: the 38 byte wire prefix reader.
- `aln_json_next` in `src/aln_json.c`: the bounded pull tokenizer used for the
  header and NDJSON.

The harness is `tools/cbmc_harness.c`. It is not part of the shipped binary.

## Bounds

- Prefix: every input of up to 64 bytes (`uint8_t wire[64]`, `len <= 64`).
- Tokenizer: every input of up to 16 bytes plus a terminating NUL, up to eight
  tokens.

## Properties

Prefix reader:

1. It returns only a typed status: `ALN_OK`, `ALN_ERR_INVALID`,
   `ALN_ERR_TRUNCATED`, `ALN_ERR_BAD_MAGIC`, `ALN_ERR_BAD_VERSION`,
   `ALN_ERR_UNKNOWN_LANE` or `ALN_ERR_OVERSIZE`.
2. On `ALN_OK`, the header starts at `ALN_PREFIX_BYTES`, the header lies inside
   the input, and the declared payload and uncompressed lengths are capped.

Tokenizer:

1. It returns only `ALN_OK`, `ALN_ERR_BAD_HEADER` or `ALN_ERR_TRUNCATED`.
2. The cursor stays inside the input buffer.
3. A string token lies inside the input buffer.

## Image

`ghcr.io/diffblue/cbmc@sha256:d9fe087b098c5295280a0245d7b653c3485f5a6efc9c034bb3c1854455757d93`

CBMC version 6.11.0.

## Commands

```bash
docker run --rm -v "$PWD":/src -w /src ghcr.io/diffblue/cbmc:6.11.0 \
  cbmc --c23 --function check_prefix --unwind 4 --bounds-check --pointer-check \
  -Iinclude tools/cbmc_harness.c src/aln_prefix.c src/aln_core.c

docker run --rm -v "$PWD":/src -w /src ghcr.io/diffblue/cbmc:6.11.0 \
  cbmc --c23 --function check_tokenizer --unwind 12 --bounds-check --pointer-check \
  -Iinclude tools/cbmc_harness.c src/aln_json.c src/aln_core.c
```

The plan's commands omit `--c23`. Without it CBMC defaults to C11 and rejects the
C23 digit separators in `include/aln.h`.

## Observed output

```text
CBMC version 6.11.0 (n/a) 64-bit x86_64 linux
file include/aln.h line 11: syntax error before 'constexpr'
PARSING ERROR
```

The same parse error stops `check_prefix` and `check_tokenizer` before
verification starts. Without `--c23` the default C11 front end also reports
`missing terminating ' character` for `65'535u`, `1'073'741'824u` and
`0xEDB8'8320u`, then `syntax error before 'size_t'`.

## Status

`NOT RUN`. This is not a V5 claim. No counterexample was produced. CBMC 6.11.0's
C23 front end does not parse `static constexpr` in `include/aln.h`; the harness
and gate remain in place for a CBMC release that does.

## What the bound excludes

Inputs longer than 64 bytes for the prefix reader and longer than 16 bytes for
the tokenizer are outside the harness. The checks do not cover the IPC, zstd or
shared memory decoders.

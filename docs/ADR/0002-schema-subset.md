# ADR 0002: The eight type schema subset

## Context

The fixture and every existing port use eight types: int64, float64, bool,
utf8, binary, date32, decimal128 and timestamp with microsecond precision in
UTC. pyarrow supports many more.

## Decision

The C reader, writer and digest accept exactly these eight types. A dictionary,
list, struct, map or union returns `ALN_ERR_UNSUPPORTED` before any table is
built.

## Consequences

The supported surface is small and testable. A caller with a nested table gets
one typed rejection, not a partial decode. A new type needs one branch in the
reader, writer and digest.

## Reversal

Reverse this decision when a caller needs a nested type and a fixture exists
for it.

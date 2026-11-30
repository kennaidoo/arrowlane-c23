# ADR 0005: C23 and verified lookup tables

## Context

The project targets ISO C23. Float text must match the reference in every
locale. Several hot paths use small lookup tables.

## Decision

The build uses `-std=c23` and rejects any other standard with a static
assertion. Lookup tables are allowed only when a test recomputes the table or
checks a known entry. Float formatting and parsing use the C locale. Every
table entry that changes a wire byte has a test.

## Consequences

The code uses `constexpr`, `#embed`, `nullptr` and checked integer arithmetic.
An older compiler cannot build it. A wrong table entry fails a named test, not
a whole frame comparison.

## Reversal

Reverse this decision only with a new compiler floor and a rewritten table
test.

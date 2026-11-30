# ADR 0004: Compiled selector cost model

## Context

The reference selector reads a JSON model. The C library ships as one binary
with no data files.

## Decision

The model is compiled into `src/aln_select.c`. The order of the model file is
part of the contract. An optimisation is accepted only when it gains at least
10 percent and every parity case still passes.

## Consequences

The selector has no runtime file dependency. The model is host specific, so a
different host needs a new measurement round. The 388 case parity check is the
oracle for a model change.

## Reversal

Reverse this decision if the model must change without a rebuild.

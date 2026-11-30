# ADR 0001: Format version 1 framing

## Context

The reference writes a 38 byte prefix, a compact JSON header and an opaque
payload. The prefix carries magic, version, lane, rows, columns, lengths and a
CRC32. The CRC covers the payload only.

## Decision

The C implementation reads and writes exactly that layout. Every declared
length is checked against a cap before allocation. The prefix stays 38 bytes.

## Consequences

A reference frame decodes here, and a C frame decodes in the reference for the
tested lanes. A new prefix field needs format version 2 and a new golden frame.

## Reversal

Reverse this decision only with a new format version and a new golden frame.

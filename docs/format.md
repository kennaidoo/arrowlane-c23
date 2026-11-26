# Arrowlane format, version 1

## Prefix

The frame starts with a 38 byte little endian prefix.

| Offset | Bytes | Field |
|---:|---:|---|
| 0 | 4 | magic `ALN1` |
| 4 | 1 | format version, 1 |
| 5 | 1 | lane: 1 json, 2 ipc, 3 ipc-zstd, 4 shm |
| 6 | 2 | flags |
| 8 | 8 | payload length |
| 16 | 8 | uncompressed length |
| 24 | 8 | row count |
| 32 | 4 | CRC32 of the payload |
| 36 | 2 | header length |

The CRC covers the payload only.

## Header

The header is canonical JSON with sorted keys. The key order is:

1. `chunk` object, when present
2. `codec`
3. `media_type`
4. `ncols`
5. `producer`
6. `schema`
7. `segment`
8. `zstd_level`

The minimum header is 92 bytes. A chunked header is 164 bytes. A zstd header is
137 bytes. The fixture header is 728 bytes.

Media types:

| Lane | Media type |
|---|---|
| json | `application/x-ndjson` |
| ipc | `application/vnd.apache.arrow.stream` |
| ipc-zstd | `application/vnd.apache.arrow.stream` |
| shm | `application/vnd.arrowlane.shm` |

## JSON lane

The payload is NDJSON: one JSON object per row, with no trailing newline.

- A null value is `null`.
- A date is `{"$":"date","v":"2026-01-01"}`.
- A decimal is `{"$":"dec","v":"12.34"}`.
- A timestamp is `{"$":"ts","v":"2026-10-28T12:00:00+00:00"}`.
- A binary value is `{"$":"bin","v":"AAEC"}`.
- A float uses the shortest representation that round trips to the same
  binary64 value.

The schema in the header tells the reader how to revive the tagged values.

## Chunk rules

A chunk stream is a concatenation of complete frames.

- The `chunk` object is the first header key.
- The chunk id is 32 lowercase hex characters and is the same for every chunk
  in the stream.
- Chunk indexes start at 0 and have no gaps.
- Exactly one chunk has `"last":true`.
- No chunk follows the last chunk.
- One lane serves the whole stream.
- A chunk payload over `ALN_MAX_PAYLOAD_BYTES` is split in half. A single row
  that does not fit is `ALN_ERR_OVERSIZE`.

`aln_chunks_open` validates the whole stream before `aln_chunks_next` yields
the frames.

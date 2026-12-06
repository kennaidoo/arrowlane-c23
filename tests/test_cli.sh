#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.." || exit 1

# Each command output is captured first, then matched. Piping into grep -q under
# pipefail is a race: grep exits at the first match, the writer takes SIGPIPE, and
# the pipeline reports the writer's failure instead of the match.
version=$(./build/aln --version)
[ "$version" = "arrowlane-c23 0.1.0" ]

selected=$(./build/aln select --rows 200000 --bytes 13380000 --topology same_network)
grep -Eq '^lane=ipc reason=BEST predicted_ms=[0-9.]+ predicted_bytes=[0-9]+$' <<<"$selected"

./build/aln select --rows 200000 --bytes 13380000 --topology same_network --json \
  | python3 -c 'import json,sys; d=json.load(sys.stdin); assert d["lane"]=="ipc"; assert d["reason"]=="BEST"'

./build/aln pack --lane json --rows 3 --out /tmp/cli3.aln
./build/aln unpack /tmp/cli3.aln --json \
  | python3 -c 'import json,sys; d=json.load(sys.stdin); assert d["rows"]==3 and d["columns"]==8; assert len(d["schema"])==8'

payload_sha=$(./build/aln payload /tmp/cli3.aln | sha256sum)
payload_sha=${payload_sha%% *}
[ "$payload_sha" = "4d0de5db74e8693d12fa14a7ed38f78cc6440232f94adb847c55143d254cc1b8" ]

./build/aln bench --rows 1000 --repeats 1 --json \
  | python3 -c 'import json,sys; d=json.load(sys.stdin); assert d["repeats"]==1; assert set(d["lanes"])=={"json","ipc","ipc-zstd"}; assert len(d["lanes"]["json"]["encode_ms"])==1'

./build/aln bench --rows 1000 --repeats 1 --json \
  | python3 -c 'import json,sys; d=json.load(sys.stdin); assert all("peak_rss_kb" in lane for lane in d["lanes"].values()); assert all(lane["peak_rss_kb"] > 0 for lane in d["lanes"].values())'

# The C schema builder emits a 496 byte schema-equal message; the pyarrow
# golden is 480 bytes. See the ledger note for Task 25.
schema_bytes=$(./build/aln debug-schema fixture | wc -c)
[ "$schema_bytes" -eq 496 ]

echo "RESULT: PASS cli"

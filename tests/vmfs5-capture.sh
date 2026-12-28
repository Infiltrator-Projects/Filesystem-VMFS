#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Only test data, never third-party code. The commit and SHA-256 come
# from tests/_data/vmfs/vmfs5.bin.gz in the upstream Git LFS tree.
set -euo pipefail
path=${1:?supply a new image path}
test ! -e "$path"
revision=c7d6768060f7351b164e9b8a1ae8dc2254cdf8d6
hash=0adf9733e5dd29984334bb91000d01093343880e0c959b8af4dec0af3630a831
gz=$(mktemp)
trap 'rm -f "$gz"' EXIT
curl -fsSL --retry 4 --max-time 120 --proto '=https' --proto-redir '=https' \
    "https://media.githubusercontent.com/media/fox-it/dissect.vmfs/$revision/tests/_data/vmfs/vmfs5.bin.gz" -o "$gz"
test "$(wc -c < "$gz")" -eq 2457372
echo "$hash  $gz" | sha256sum -c -
gzip -dc "$gz" | dd of="$path" bs=1M iflag=fullblock conv=sparse,excl status=none
chmod 0444 "$path"
python3 tests/vmfs5-geometry.py "$path"

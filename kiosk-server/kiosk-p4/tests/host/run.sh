#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
for TEST in transaction_state users reports time; do
  OUT="${TMPDIR:-/tmp}/insaf-air-v15-${TEST}-test"
  g++ -std=c++17 -Wall -Wextra -Werror \
    -I"$ROOT/tests/host/stubs" -I"$ROOT" \
    "$ROOT/src/app/insaf_services.cpp" \
    "$ROOT/tests/host/test_${TEST}.cpp" \
    -o "$OUT"
  "$OUT"
done

OUT="${TMPDIR:-/tmp}/insaf-air-v16-advertising-test"
g++ -std=c++17 -Wall -Wextra -Werror -I"$ROOT" \
  "$ROOT/src/advertising/ins_advertising.cpp" \
  "$ROOT/tests/host/test_advertising.cpp" -o "$OUT"
"$OUT"

OUT="${TMPDIR:-/tmp}/insaf-air-v18-ad-storage-test"
g++ -std=c++17 -Wall -Wextra -Werror -I"$ROOT" \
  "$ROOT/src/advertising/ins_advertising.cpp" \
  "$ROOT/src/advertising/ins_ad_storage.cpp" \
  "$ROOT/tests/host/test_ad_storage.cpp" -o "$OUT"
"$OUT"

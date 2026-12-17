#!/usr/bin/env bash
# Development compile matrix. No upload, release publishing or activation.
set -euo pipefail
: "${USP_MATRIX_ROOT:?Set USP_MATRIX_ROOT to the isolated build workspace}"
D=$(realpath "$USP_MATRIX_ROOT")
cd "$D/source"
source_id=$(git rev-parse HEAD)
test "$source_id" = "$(git rev-parse dev/universal-stage8)"
test -z "$(git status --porcelain)"
out="$D/artifacts/matrix-$source_id"
mkdir -p "$out"
export PLATFORMIO_CORE_DIR="$D/pio-core" PIP_CONSTRAINT="$D/pio-constraints.txt"
free_kib(){ df -Pk "$D" | awk 'NR==2 {print $4}'; }

collect(){
  local board="$1" variant="$2" env="$3" b="$4" a="$5"
  if [ "$board" = esp8266 ]; then
    python3 tools/verify_usp_mini_image.py "$b/firmware.bin" > "$a/VERIFY.json"
    test "$(stat -c %s "$b/firmware.bin")" -le 1036272
  else
    python3 tools/verify_esp32_app.py --board "$board" --variant "$variant" "$b/firmware.bin" > "$a/VERIFY.json"
    python3 - "$b" "$board" <<'PY'
from pathlib import Path
import struct
import sys
b, board = Path(sys.argv[1]), sys.argv[2]
factory = (b/"firmware.factory.bin").read_bytes()
app = (b/"firmware.bin").read_bytes()
part = (b/"partitions.bin").read_bytes()
assert factory[0x10000:0x10000+len(app)] == app
assert factory[0x8000:0x8000+len(part)] == part
assert factory[0 if board in ("c2","sdc2") else 0x1000] == 0xe9
slot = 0x220000 if board=="pro" else 0x180000
flash = 0x800000 if board=="pro" else 0x400000
entries = {}
for i in range(0,len(part)-31,32):
    magic, typ, subtype, off, size, label, flags = struct.unpack_from("<HBBII16sI",part,i)
    if magic != 0x50aa:
        break
    entries[label.rstrip(b"\0").decode()] = (off,size)
assert entries["app0"] == (0x10000,slot)
assert entries["app1"] == (0x10000+slot,slot)
assert entries["spiffs"] == (0x10000+2*slot,flash-0x10000-2*slot)
assert entries["otadata"] == (0xe000,0x2000)
print("PASS: factory and partition layout",board)
PY
    cp "$b"/firmware.factory.bin "$b"/bootloader.bin "$b"/partitions.bin "$a/"
  fi
  readelf -h -A "$b/firmware.elf" > "$a/ELF.txt"
  if [ "$board" = c2 ] || [ "$board" = sdc2 ]; then
    grep -q RISC-V "$a/ELF.txt"
    if grep 'Tag_RISCV_arch:' "$a/ELF.txt" | grep -Eq '(^|_)a[0-9]'; then
      echo "FAIL: RISC-V A extension"; exit 1
    fi
  else
    grep -qi Xtensa "$a/ELF.txt"
  fi
  cp "$b"/firmware.{bin,elf} "$a/"
  if [ "$board" = esp8266 ]; then
    (cd "$a"; LC_ALL=C readelf -SWs firmware.elf > ELF_SECTIONS.txt)
  else
    cp "$b"/firmware.map "$a/"
  fi
  printf '%s\n' "$source_id" > "$a/SOURCE.txt"
  printf '%s\n' "$env" > "$a/ENV.txt"
  local layout_receipt=firmware.map
  if [ "$board" = esp8266 ]; then layout_receipt=ELF_SECTIONS.txt; fi
  (cd "$a"; sha256sum -- *.bin firmware.elf "$layout_receipt" BUILD.log VERIFY.json ELF.txt SOURCE.txt ENV.txt > SHA256SUMS; sha256sum -c SHA256SUMS)
}
build(){
  local board="$1" variant="$2" env="$3" a="$out/$2" b=".pio/build/$3" pid rc=0
  if [ -f "$a/SHA256SUMS" ]; then
    (cd "$a"; sha256sum -c SHA256SUMS)
    test "$(cat "$a/SOURCE.txt")" = "$source_id"
    test "$(cat "$a/ENV.txt")" = "$env"
    return
  fi
  # Never erase arbitrary paths. Each environment is one fixed matrix item.
  if [ "$(free_kib)" -lt 10485760 ]; then
    echo "BLOCKED: less than 10 GiB before $env"; exit 2
  fi
  mkdir -p "$a"
  echo "START $variant $env $(date -Is)"
  setsid nice -n 15 "$D/venv/bin/pio" run -e "$env" -j 2 > "$a/BUILD.log" 2>&1 &
  pid=$!
  while kill -0 "$pid" 2>/dev/null; do
    if [ "$(free_kib)" -lt 6291456 ]; then
      echo "BLOCKED: disk reserve below 6 GiB; terminating own build"
      kill -TERM -- "-$pid" 2>/dev/null || true
      wait "$pid" || true
      exit 2
    fi
    sleep 5
  done
  wait "$pid" || rc=$?
  tail -12 "$a/BUILD.log"
  test "$rc" -eq 0
  test "$(git rev-parse HEAD)" = "$source_id"
  test -z "$(git status --porcelain)"
  collect "$board" "$variant" "$env" "$b" "$a"
  # Only remove this environment's generated build outputs after preservation.
  test -d "$b" && test ! -L "$b"
  rm -rf -- "$b"
  echo "PASS: $variant; archived and generated objects cleaned"
}
# The list of standard variants comes from tools/universal_inventory.py,
# so builds that are no longer made (RETIRED_BUILDS) are never compiled.
# Classic ESP32 first: keep the SDK from the touch compilation hot.
plan=$(python3 - <<'PY'
import sys
sys.path.insert(0, "tools")
from universal_inventory import matrix
order = ("pro", "nmtv", "c2", "sdc2", "esp8266")
rows = sorted(matrix().items(), key=lambda item: order.index(item[1]["board"]))
for variant, row in rows:
    print(row["board"], variant, row["environment"])
PY
)
args=()
count=0
# Read the list on its own channel (3), so no build step can consume it.
while read -r board variant env <&3; do
  build "$board" "$variant" "$env"
  args+=(--artifact "$variant" "$out/$variant")
  count=$((count + 1))
done 3<<< "$plan"
python3 tools/universal_inventory.py --source "$source_id" "${args[@]}" --out "$out/universal-qualification.json"
echo "PASS: $count standard variants, offline qualification only"

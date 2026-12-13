#!/usr/bin/env bash
set -euo pipefail

# Automated QEMU headless boot & screenshot verification for Arento OS Live ISO
ISO_PATH="${1:-}"
OUT_PPM="${2:-qemu-boot-screenshot.ppm}"
BOOT_WAIT="${3:-45}"

if [ -z "${ISO_PATH}" ] || [ ! -f "${ISO_PATH}" ]; then
    echo "Usage: $0 <path-to-arento-os.iso> [output.ppm] [boot-wait-seconds]"
    exit 1
fi

MON_SOCK="/tmp/arento-qemu-mon-$$.sock"
rm -f "${MON_SOCK}" "${OUT_PPM}"

KVM_ARGS=""
if [ -r /dev/kvm ] && [ -w /dev/kvm ]; then
    KVM_ARGS="-enable-kvm"
fi

echo "=== Starting QEMU headless boot test for ${ISO_PATH} ==="
qemu-system-x86_64 \
    ${KVM_ARGS} \
    -m 2048 \
    -smp 2 \
    -cdrom "${ISO_PATH}" \
    -boot d \
    -vga std \
    -display none \
    -monitor "unix:${MON_SOCK},server,nowait" \
    -no-reboot &
QEMU_PID=$!

cleanup() {
    if kill -0 "${QEMU_PID}" 2>/dev/null; then
        kill "${QEMU_PID}" 2>/dev/null || true
    fi
    rm -f "${MON_SOCK}"
}
trap cleanup EXIT

echo "Waiting ${BOOT_WAIT}s for Arento OS Live ISO to boot..."
sleep "${BOOT_WAIT}"

if ! kill -0 "${QEMU_PID}" 2>/dev/null; then
    echo "ERROR: QEMU exited unexpectedly before boot completed!"
    exit 1
fi

echo "Capturing framebuffer screenshot to ${OUT_PPM}..."
printf 'screendump %s\nquit\n' "${OUT_PPM}" | socat - "UNIX-CONNECT:${MON_SOCK}" || true
sleep 2

if [ ! -s "${OUT_PPM}" ]; then
    echo "ERROR: Screenshot ${OUT_PPM} was not created or is empty!"
    exit 1
fi

# Verify the framebuffer is not completely blank (single solid color)
python3 - "${OUT_PPM}" <<'PY'
import sys
path = sys.argv[1]
with open(path, "rb") as f:
    header = f.readline().strip()
    assert header == b"P6", f"Unexpected PPM header: {header}"
    line = f.readline()
    while line.startswith(b"#"):
        line = f.readline()
    w, h = map(int, line.split())
    maxval = int(f.readline().strip())
    data = f.read()
# Sample evenly across the full framebuffer so centered Plymouth splash graphics are included
step = max(3, (len(data) // 3 // 5000) * 3)
unique_samples = set(data[i:i+3] for i in range(0, len(data) - 2, step))
print(f"QEMU framebuffer captured: {w}x{h} (maxval={maxval}, distinct sampled colors={len(unique_samples)})")
if len(unique_samples) < 2:
    print("ERROR: Framebuffer appears completely blank/single-color!", file=sys.stderr)
    sys.exit(1)
print("QEMU_BOOT_TEST_PASSED")
PY

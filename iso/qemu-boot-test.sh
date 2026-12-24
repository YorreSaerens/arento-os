#!/usr/bin/env bash
set -euo pipefail

# Boots the Arento OS Live ISO in QEMU and checks that the desktop really appears:
#  1. the live system reports over the serial port that the session runs (iso/arento-boot-report);
#  2. the screenshot shows the taskbar: a calm strip along the bottom, below a colourful wallpaper.
ISO_PATH="${1:-}"
OUT_PPM="${2:-qemu-boot-screenshot.ppm}"
BOOT_WAIT="${3:-600}" # at most; the test goes on as soon as the desktop is ready

if [ "${ISO_PATH}" = "--check-screenshot" ]; then # only step 2, for a picture you already have
    python3 "$(dirname "$0")/check-screenshot.py" "${OUT_PPM}"
    exit
fi
if [ -z "${ISO_PATH}" ] || [ ! -f "${ISO_PATH}" ]; then
    echo "Usage: $0 <path-to-arento-os.iso> [output.ppm] [max-wait-seconds]"
    exit 1
fi

MON_DIR="$(mktemp -d)"
MON_SOCK="${MON_DIR}/mon.sock"
SERIAL_LOG="${OUT_PPM}.serial.log"
rm -f "${OUT_PPM}" "${SERIAL_LOG}"
touch "${SERIAL_LOG}"

KVM_ARGS=()
if [ -r /dev/kvm ] && [ -w /dev/kvm ]; then
    KVM_ARGS=(-enable-kvm)
fi

echo "=== Starting QEMU headless boot test for ${ISO_PATH} ==="
qemu-system-x86_64 \
    "${KVM_ARGS[@]}" \
    -m 4096 \
    -smp 2 \
    -cdrom "${ISO_PATH}" \
    -boot d \
    -vga std \
    -display none \
    -serial "file:${SERIAL_LOG}" \
    -monitor "unix:${MON_SOCK},server,nowait" \
    -no-reboot &
QEMU_PID=$!

cleanup() {
    if kill -0 "${QEMU_PID}" 2>/dev/null; then
        kill "${QEMU_PID}" 2>/dev/null || true
    fi
    rm -rf "${MON_DIR}"
}
trap cleanup EXIT

screenshot() {
    printf 'screendump %s\n' "$(realpath -m "${OUT_PPM}")" | socat - "UNIX-CONNECT:${MON_SOCK}" >/dev/null || true
    sleep 2
}

echo "Waiting at most ${BOOT_WAIT}s for the desktop..."
READY=0
for ((i = 0; i < BOOT_WAIT; i += 3)); do
    if ! kill -0 "${QEMU_PID}" 2>/dev/null; then
        echo "ERROR: QEMU exited before the desktop was ready!"
        exit 1
    fi
    if grep -q "ARENTO DESKTOP_READY" "${SERIAL_LOG}"; then
        READY=1
        break
    fi
    if grep -q "ARENTO NO_DESKTOP" "${SERIAL_LOG}"; then
        break
    fi
    sleep 3
done
grep -a "ARENTO" "${SERIAL_LOG}" || echo "(no report from the live system)"
[ "${READY}" = 1 ] && sleep 5 # animations of the first start
screenshot
if [ "${READY}" != 1 ]; then
    echo "ERROR: the Arento desktop did not start within ${BOOT_WAIT}s, see ${OUT_PPM}"
    exit 1
fi
if grep -q "ARENTO MISSING" "${SERIAL_LOG}"; then
    echo "ERROR: a part of the session does not run"
    exit 1
fi
if [ ! -s "${OUT_PPM}" ]; then
    echo "ERROR: Screenshot ${OUT_PPM} was not created or is empty!"
    exit 1
fi
python3 "$(dirname "$0")/check-screenshot.py" "${OUT_PPM}"
echo "QEMU_BOOT_TEST_PASSED"

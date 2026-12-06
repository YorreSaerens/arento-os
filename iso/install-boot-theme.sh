#!/usr/bin/env bash
set -euo pipefail

# Installs the Arento OS Plymouth boot splash & GRUB2 dark theme.
# Safe to run both inside the live ISO chroot and on an installed Arento OS system.
if [ "$(id -u)" -ne 0 ]; then
    echo "Run as root: sudo ./iso/install-boot-theme.sh"
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
PLY_DST="/usr/share/plymouth/themes/arento"
GRUB_DST="/boot/grub/themes/arento"

echo "=== 1/3 Installing Arento OS Plymouth theme ==="
mkdir -p "${PLY_DST}"
chmod 755 "${PLY_DST}"
install -m 644 "${SCRIPT_DIR}/plymouth/arento.plymouth" "${PLY_DST}/arento.plymouth"
install -m 644 "${SCRIPT_DIR}/plymouth/arento.script" "${PLY_DST}/arento.script"

# Generate crisp PNG assets for Plymouth (logo.png & dot.png)
python3 - "${PLY_DST}" <<'PYEOF'
import struct, zlib, sys, os

out_dir = sys.argv[1]

def write_png(path, w, h, rgba_bytes):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw.extend(rgba_bytes[y*w*4:(y+1)*w*4])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)

# 1. Generate 128x128 Arento 4-pane rounded Fluent logo
W, H = 128, 128
buf = bytearray(W * H * 4)
panes = [
    (12, 12, 58, 58, (56, 189, 248), (2, 132, 199)),
    (70, 12, 116, 58, (96, 165, 250), (37, 99, 235)),
    (12, 70, 58, 116, (2, 132, 199), (3, 105, 161)),
    (70, 70, 116, 116, (37, 99, 235), (29, 78, 216)),
]
rad = 9.0
for x0, y0, x1, y1, c0, c1 in panes:
    pw = x1 - x0
    ph = y1 - y0
    for y in range(y0, y1):
        for x in range(x0, x1):
            dx = max(0.0, max((x0 + rad) - x, x - (x1 - 1 - rad)))
            dy = max(0.0, max((y0 + rad) - y, y - (y1 - 1 - rad)))
            dist = (dx * dx + dy * dy) ** 0.5
            if dist <= rad + 0.5:
                alpha = 255 if dist <= rad - 0.5 else int(255 * max(0.0, rad + 0.5 - dist))
                t = ((x - x0) / pw + (y - y0) / ph) * 0.5
                r = int(c0[0] + (c1[0] - c0[0]) * t)
                g = int(c0[1] + (c1[1] - c0[1]) * t)
                b = int(c0[2] + (c1[2] - c0[2]) * t)
                idx = (y * W + x) * 4
                buf[idx:idx+4] = bytes([r, g, b, alpha])
write_png(os.path.join(out_dir, "logo.png"), W, H, buf)

# 2. Generate 8x8 anti-aliased white/sky spinner dot
DW, DH = 8, 8
dbuf = bytearray(DW * DH * 4)
for y in range(DH):
    for x in range(DW):
        dist = ((x - 3.5) ** 2 + (y - 3.5) ** 2) ** 0.5
        if dist <= 3.5:
            alpha = 255 if dist <= 2.5 else int(255 * (3.5 - dist))
            idx = (y * DW + x) * 4
            dbuf[idx:idx+4] = bytes([240, 248, 255, alpha])
write_png(os.path.join(out_dir, "dot.png"), DW, DH, dbuf)
PYEOF

if command -v plymouth-set-default-theme >/dev/null 2>&1; then
    plymouth-set-default-theme -R arento || true
fi

echo "=== 2/3 Installing Arento OS GRUB2 theme ==="
mkdir -p "${GRUB_DST}"
chmod 755 "${GRUB_DST}"
install -m 644 "${SCRIPT_DIR}/grub/theme.txt" "${GRUB_DST}/theme.txt"

if [ -f /etc/default/grub ]; then
    sed -i '/^GRUB_THEME=/d' /etc/default/grub
    echo 'GRUB_THEME="/boot/grub/themes/arento/theme.txt"' >> /etc/default/grub
    # Preserve existing kernel parameters (e.g. cryptdevice, nvidia-drm.modeset) while ensuring quiet splash
    CUR_CMDLINE=$(grep '^GRUB_CMDLINE_LINUX_DEFAULT=' /etc/default/grub | sed 's/^GRUB_CMDLINE_LINUX_DEFAULT="//; s/"$//' || true)
    for flag in quiet splash loglevel=3 rd.udev.log_priority=3 vt.global_cursor_default=0; do
        case " ${CUR_CMDLINE} " in
            *" ${flag} "*) ;;
            *) CUR_CMDLINE="${CUR_CMDLINE:+${CUR_CMDLINE} }${flag}" ;;
        esac
    done
    sed -i '/^GRUB_CMDLINE_LINUX_DEFAULT=/d' /etc/default/grub
    echo "GRUB_CMDLINE_LINUX_DEFAULT=\"${CUR_CMDLINE}\"" >> /etc/default/grub
    sed -i '/^GRUB_DISABLE_OS_PROBER=/d' /etc/default/grub
    echo 'GRUB_DISABLE_OS_PROBER=false' >> /etc/default/grub
    if command -v update-grub >/dev/null 2>&1; then
        update-grub || true
    fi
fi

echo "=== 3/3 Done! Arento OS silent boot splash & GRUB theme installed. ==="

#!/usr/bin/env bash
set -euo pipefail

# Installs the Arento OS Plymouth boot splash & GRUB2 dark theme.
# Safe to run both inside the live ISO chroot and on an installed Arento OS system.
#
# Boot experience modelled on Windows 11: black screen, the Arento logo centred,
# a ring of chasing white dots below it, no GRUB menu (hold Shift to show it).
if [ "$(id -u)" -ne 0 ]; then
    echo "Run as root: sudo ./iso/install-boot-theme.sh"
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PLY_DST="/usr/share/plymouth/themes/arento"
GRUB_DST="/boot/grub/themes/arento"

echo "=== 1/3 Installing Arento OS Plymouth theme ==="
if command -v python3 >/dev/null 2>&1; then
    mkdir -p "${PLY_DST}"
    chmod 755 "${PLY_DST}"
    install -m 644 "${SCRIPT_DIR}/plymouth/arento.plymouth" "${PLY_DST}/arento.plymouth"
    install -m 644 "${SCRIPT_DIR}/plymouth/arento.script" "${PLY_DST}/arento.script"

    # Generate the PNG assets for Plymouth with pure Python (zlib + struct only):
    #   logo.png  - 256x256 raster of assets/arento-logo.svg (same geometry, own artwork)
    #   dot.png   - 32x32 anti-aliased white dot for the progress ring (scaled by the script)
    #   field.png - 320x40 rounded password field (Windows 11 sign-in style)
    python3 - "${PLY_DST}" <<'PYEOF'
import math, os, struct, sys, zlib

out_dir = sys.argv[1]

def write_png(path, w, h, rgba):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw.extend(rgba[y * w * 4:(y + 1) * w * 4])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
                chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))

def rrect_sdf(px, py, x0, y0, x1, y1, r):
    # Signed distance to a rounded rectangle (negative inside).
    cx, cy = (x0 + x1) / 2.0, (y0 + y1) / 2.0
    bx, by = (x1 - x0) / 2.0 - r, (y1 - y0) / 2.0 - r
    qx, qy = abs(px - cx) - bx, abs(py - cy) - by
    outside = math.hypot(max(qx, 0.0), max(qy, 0.0))
    return outside + min(max(qx, qy), 0.0) - r

def lerp(a, b, t):
    return a + (b - a) * t

def grad(stops, t):
    t = min(1.0, max(0.0, t))
    for i in range(len(stops) - 1):
        p0, c0 = stops[i]
        p1, c1 = stops[i + 1]
        if t <= p1:
            u = 0.0 if p1 == p0 else (t - p0) / (p1 - p0)
            return tuple(lerp(c0[k], c1[k], u) for k in range(3))
    return stops[-1][1]

def over(dst, src, a):
    # Source-over compositing of premultiplied-free colours, a in 0..1.
    r, g, b, da = dst
    oa = a + da * (1.0 - a)
    if oa <= 0.0:
        return (0.0, 0.0, 0.0, 0.0)
    mix = lambda s, d: (s * a + d * da * (1.0 - a)) / oa
    return (mix(src[0], r), mix(src[1], g), mix(src[2], b), oa)

def hexc(h):
    return (int(h[1:3], 16), int(h[3:5], 16), int(h[5:7], 16))

A_POLY = [(128, 54), (66, 196), (94, 196), (128, 112), (162, 196), (190, 196)]

def in_poly(x, y, poly):
    inside = False
    j = len(poly) - 1
    for i in range(len(poly)):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
            inside = not inside
        j = i
    return inside

BG = [(0.0, hexc("#38bdf8")), (0.5, hexc("#0067c0")), (1.0, hexc("#1e3a8a"))]
BAR = [(0.0, hexc("#7dd3fc")), (1.0, hexc("#e0f2fe"))]

def logo_sample(x, y):
    # Mirrors assets/arento-logo.svg (viewBox 256x256).
    c = (0.0, 0.0, 0.0, 0.0)
    if rrect_sdf(x, y, 16, 16, 240, 240, 54) <= 0.0:
        c = over(c, grad(BG, ((x - 16) + (y - 16)) / 448.0), 1.0)
        sd = rrect_sdf(x, y, 18, 18, 238, 238, 52)
        if sd <= 0.0:
            sheen = 0.28 * max(0.0, 1.0 - ((y - 18) / 220.0) / 0.55)
            if sheen > 0.0:
                c = over(c, (255, 255, 255), sheen)
        if abs(sd) <= 1.0:
            c = over(c, (255, 255, 255), 0.22)
        if in_poly(x, y, A_POLY):
            c = over(c, (255, 255, 255), 1.0)
        if rrect_sdf(x, y, 96, 150, 160, 168, 9) <= 0.0:
            c = over(c, grad(BAR, (x - 96) / 64.0), 1.0)
    return c

def render(w, h, sampler, ss):
    buf = bytearray(w * h * 4)
    inv = 1.0 / (ss * ss)
    for y in range(h):
        for x in range(w):
            r = g = b = a = 0.0
            for sy in range(ss):
                for sx in range(ss):
                    cr, cg, cb, ca = sampler(x + (sx + 0.5) / ss, y + (sy + 0.5) / ss)
                    r += cr * ca; g += cg * ca; b += cb * ca; a += ca
            idx = (y * w + x) * 4
            if a > 0.0:
                buf[idx:idx + 4] = bytes([int(min(255, r / a + 0.5)), int(min(255, g / a + 0.5)),
                                          int(min(255, b / a + 0.5)), int(min(255, a * inv * 255 + 0.5))])
    return buf

# 1. Arento logo, 256x256 (the script scales it to ~1/6 of the screen height)
write_png(os.path.join(out_dir, "logo.png"), 256, 256, render(256, 256, logo_sample, 3))

# 2. Progress-ring dot: plain white disc, soft 1px edge
def dot_sample(x, y):
    d = math.hypot(x - 16.0, y - 16.0)
    return (255, 255, 255, 1.0) if d <= 15.0 else (0, 0, 0, 0.0)
write_png(os.path.join(out_dir, "dot.png"), 32, 32, render(32, 32, dot_sample, 4))

# 3. Password field: translucent dark fill, subtle border, accent underline
def field_sample(x, y):
    sd = rrect_sdf(x, y, 0.5, 0.5, 319.5, 39.5, 4)
    if sd > 0.0:
        return (0, 0, 0, 0.0)
    if y >= 37.5:
        return (96, 205, 255, 1.0)            # #60cdff, Windows 11 dark accent
    if sd >= -1.0:
        return (255, 255, 255, 0.40)
    return (255, 255, 255, 0.07)
write_png(os.path.join(out_dir, "field.png"), 320, 40, render(320, 40, field_sample, 2))
PYEOF

if command -v plymouth-set-default-theme >/dev/null 2>&1; then
    plymouth-set-default-theme -R arento || true
fi
else
    echo "Warning: python3 not found; skipping Plymouth theme generation." >&2
fi

echo "=== 2/3 Installing Arento OS GRUB2 theme ==="
mkdir -p "${GRUB_DST}"
chmod 755 "${GRUB_DST}"
install -m 644 "${SCRIPT_DIR}/grub/theme.txt" "${GRUB_DST}/theme.txt"

# Generate the .pf2 bitmap fonts referenced by iso/grub/theme.txt
if command -v grub-mkfont >/dev/null 2>&1; then
    SANS_TTF=""
    for candidate in \
        /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf \
        /usr/share/fonts/truetype/arento/selawk.ttf \
        /usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf; do
        if [ -f "${candidate}" ]; then
            SANS_TTF="${candidate}"
            break
        fi
    done
    MONO_TTF=""
    for candidate in \
        /usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf \
        /usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf \
        "${SANS_TTF}"; do
        if [ -n "${candidate}" ] && [ -f "${candidate}" ]; then
            MONO_TTF="${candidate}"
            break
        fi
    done
    if [ -n "${SANS_TTF}" ]; then
        grub-mkfont -s 20 -n "DejaVu Sans" -o "${GRUB_DST}/dejavu_sans_20.pf2" "${SANS_TTF}" || true
        grub-mkfont -s 14 -n "DejaVu Sans" -o "${GRUB_DST}/dejavu_sans_14.pf2" "${SANS_TTF}" || true
        grub-mkfont -s 11 -n "DejaVu Sans" -o "${GRUB_DST}/dejavu_sans_11.pf2" "${SANS_TTF}" || true
    fi
    if [ -n "${MONO_TTF}" ]; then
        grub-mkfont -s 12 -n "DejaVu Sans Mono" -o "${GRUB_DST}/dejavu_sans_mono_12.pf2" "${MONO_TTF}" || true
    fi
    chmod 644 "${GRUB_DST}"/*.pf2 2>/dev/null || true
fi

# Windows-style quiet boot: no menu, no countdown. Holding Shift while GRUB
# starts reveals the menu (dual boot, recovery, snapshots) without a timeout.
if [ -d /etc/grub.d ]; then
    cat > /etc/grub.d/01_arento_shift <<'EOF'
#!/bin/sh
cat <<'GRUBEOF'
# Arento OS: hold Shift during start-up to show the boot menu
if keystatus; then
  if keystatus --shift; then
    set timeout_style=menu
    set timeout=-1
  fi
fi
GRUBEOF
EOF
    chmod 755 /etc/grub.d/01_arento_shift
fi

set_grub_var() {
    local target="$1" key="$2" val="$3"
    sed -i "/^${key}=/d" "${target}"
    printf '%s=%s\n' "${key}" "${val}" >> "${target}"
}

if [ -f /etc/default/grub ]; then
    GRUB_TMP="$(mktemp /etc/default/grub.arento.XXXXXX)"
    trap 'rm -f "${GRUB_TMP}"' EXIT
    cp -p /etc/default/grub "${GRUB_TMP}"

    # Preserve existing kernel parameters (last definition, strip trailing comment and single/double quotes)
    CUR_CMDLINE="$(grep '^GRUB_CMDLINE_LINUX_DEFAULT=' /etc/default/grub | tail -n 1 \
        | sed -E "s/^GRUB_CMDLINE_LINUX_DEFAULT=//; s/[[:space:]]*#.*$//; s/^[[:space:]]+//; s/[[:space:]]+$//; s/^['\"]//; s/['\"]$//" || true)"
    for flag in quiet splash loglevel=3 rd.udev.log_priority=3 vt.global_cursor_default=0; do
        case " ${CUR_CMDLINE} " in
            *" ${flag} "*) ;;
            *) CUR_CMDLINE="${CUR_CMDLINE:+${CUR_CMDLINE} }${flag}" ;;
        esac
    done

    set_grub_var "${GRUB_TMP}" GRUB_THEME '"/boot/grub/themes/arento/theme.txt"'
    set_grub_var "${GRUB_TMP}" GRUB_TIMEOUT 0
    set_grub_var "${GRUB_TMP}" GRUB_TIMEOUT_STYLE hidden
    set_grub_var "${GRUB_TMP}" GRUB_GFXPAYLOAD_LINUX keep
    set_grub_var "${GRUB_TMP}" GRUB_BACKGROUND '""'
    set_grub_var "${GRUB_TMP}" GRUB_CMDLINE_LINUX_DEFAULT "\"${CUR_CMDLINE}\""
    set_grub_var "${GRUB_TMP}" GRUB_DISABLE_OS_PROBER false

    chmod 0644 "${GRUB_TMP}"
    mv "${GRUB_TMP}" /etc/default/grub
    trap - EXIT
    if command -v update-grub >/dev/null 2>&1; then
        update-grub || true
    fi
fi

echo "=== 3/3 Done! Arento OS silent boot splash & GRUB theme installed. ==="

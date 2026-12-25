#include "accesssettings.h"
#include "settingsui.h"
#include "sysbackends.h"
#include "useraccount.h"
#include "uxoobe.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFormLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <pwd.h>
#include <unistd.h>

using namespace SettingsUi;

namespace AccessSettings {

static const QString kScreenTimePath = QStringLiteral("/etc/arento/schermtijd.conf");
static const QString kGuestMarker = QStringLiteral("/etc/tmpfiles.d/arento-gast.conf");
static const QString kKioskSession = QStringLiteral("/usr/share/xsessions/arento-kiosk.desktop");
static const QString kSafeModePath = QStringLiteral("/etc/grub.d/42_arento_veilig");
static const QString kPinHashDir = QStringLiteral("/var/lib/arento-pin");
static const QString kPinProgram = QStringLiteral("/usr/local/lib/arento/pin-check");

using Done = std::function<void(bool, const QString &)>;

// A script of ours as administrator. Secrets and file contents go through stdin, not through the arguments.
static void asRoot(QObject *context, const QString &program, const QString &script, const QStringList &args, const QByteArray &input, const Done &done)
{
    QStringList cmd{program};
    if (program == QLatin1String("python3"))
        cmd << "-I" << "-c" << script;
    else
        cmd << "-c" << script << "sh";
    AsyncProc::run("pkexec", cmd + args, context, [done](int code, const QString &, const QString &err) { done(code == 0, err); }, 180000, input);
}

// ---------------------------------------------------------------------------
// Logic
// ---------------------------------------------------------------------------
QList<ScreenTime> parseScreenTime(const QString &text)
{
    QList<ScreenTime> out;
    for (const QString &line : text.split('\n')) {
        const QStringList f = line.simplified().split(' ');
        if (f.size() != 5 || !SysBackends::isValidUserName(f.first()))
            continue;
        ScreenTime t;
        t.user = f.at(0);
        t.minutes = qBound(0, f.at(1).toInt(), 24 * 60);
        t.from = qBound(0, f.at(2).toInt(), 23);
        t.until = qBound(0, f.at(3).toInt(), 23);
        t.age = qBound(0, f.at(4).toInt(), 18);
        out << t;
    }
    return out;
}

QString screenTimeFile(const QList<ScreenTime> &rules)
{
    QString out = QStringLiteral("# Arento OS schermtijd: gebruiker, minuten per dag, vanaf uur, tot uur, leeftijd\n");
    for (const ScreenTime &t : rules) {
        if (t.minutes > 0 || t.from != t.until || t.age > 0)
            out += QString("%1 %2 %3 %4 %5\n").arg(t.user).arg(t.minutes).arg(t.from).arg(t.until).arg(t.age);
    }
    return out;
}

static QList<ScreenTime> readScreenTime()
{
    QFile f(kScreenTimePath);
    return f.open(QIODevice::ReadOnly) ? parseScreenTime(QString::fromUtf8(f.readAll())) : QList<ScreenTime>();
}

int childAge()
{
    const passwd *pw = getpwuid(getuid());
    const QString me = pw ? QString::fromLocal8Bit(pw->pw_name) : QString();
    for (const ScreenTime &t : readScreenTime()) {
        if (t.user == me)
            return t.age;
    }
    return 0;
}

bool isValidSignInPin(const QString &pin)
{
    static const QRegularExpression digits(QStringLiteral("^[0-9]{6,12}$"));
    return digits.match(pin).hasMatch() && pin.count(pin.at(0)) != pin.size();
}

bool isValidWebAddress(const QString &address)
{
    const QUrl url(address, QUrl::StrictMode);
    return url.isValid() && !url.host().isEmpty() && (url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http"))
        && !address.contains(QRegularExpression(QStringLiteral("[\\s'\"\\\\`$]")));
}

QStringList installedVpnTypes(const QString &pluginDir)
{
    QStringList out;
    const QDir dir(pluginDir);
    if (dir.exists("nm-strongswan-service.name"))
        out << "strongswan";
    if (dir.exists("nm-l2tp-service.name"))
        out << "l2tp";
    if (dir.exists("nm-sstp-service.name"))
        out << "sstp";
    return out;
}

QStringList vpnArguments(const QString &type, const QString &name, const QString &server, const QString &user)
{
    static const QRegularExpression host(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9.:-]{0,252}$"));
    static const QRegularExpression login(QStringLiteral("^[^,=\\s\\\\][^,=\\s]{0,127}$")); // "," and "=" separate the values of vpn.data
    if (name.trimmed().isEmpty() || name.startsWith('-') || !host.match(server).hasMatch() || !login.match(user).hasMatch())
        return {};
    QString data;
    // Flag 2: the password is asked at every connection and never stored
    if (type == QLatin1String("strongswan"))
        data = QString("address = %1, user = %2, method = eap, virtual = yes, password-flags = 2").arg(server, user);
    else if (type == QLatin1String("l2tp"))
        data = QString("gateway = %1, user = %2, ipsec-enabled = yes, machine-auth-type = psk, password-flags = 2, ipsec-psk-flags = 2").arg(server, user);
    else if (type == QLatin1String("sstp"))
        data = QString("gateway = %1, user = %2, password-flags = 2").arg(server, user);
    else
        return {};
    return {"connection", "add", "type", "vpn", "con-name", name.trimmed(), "ifname", "*", "vpn-type", type, "autoconnect", "no", "vpn.data", data};
}

// ---------------------------------------------------------------------------
// Programs that run as root
// ---------------------------------------------------------------------------
QString pinCheckScript()
{
    // Called by PAM. Anything but a correct PIN ends with an error, and then the normal password counts.
    return QStringLiteral(R"PY(#!/usr/bin/python3 -I
import fcntl, hashlib, hmac, json, os, re, sys, time
user = os.environ.get("PAM_USER", "")
if os.environ.get("PAM_TYPE") != "auth" or not re.fullmatch(r"[a-z_][a-z0-9_-]{0,31}", user):
    sys.exit(1)
base = "/var/lib/arento-pin"
pin = sys.stdin.buffer.read(256).split(b"\0")[0].strip(b"\r\n")
if not re.fullmatch(rb"[0-9]{6,12}", pin):
    sys.exit(1)
try:
    with open(os.path.join(base, user)) as f:
        salt, want = (bytes.fromhex(x) for x in f.read().split())
except (OSError, ValueError):
    sys.exit(1)
tries = os.path.join(base, user + ".pogingen")
# One attempt at a time: many at once would all see the same number of failures
lock = open(os.path.join(base, user + ".slot"), "w")
fcntl.flock(lock, fcntl.LOCK_EX)
now = time.time()
try:
    with open(tries) as f:
        failed = [t for t in json.load(f) if 0 <= now - t < 900]
except (OSError, ValueError, TypeError):
    failed = []
if len(failed) >= 5:
    sys.exit(1)
def note(times):
    with open(tries + ".nieuw", "w") as f:
        json.dump(times, f)
    os.replace(tries + ".nieuw", tries)
# Written before the comparison: stopping the program half way does not give a free try
note(failed + [now])
if not hmac.compare_digest(hashlib.pbkdf2_hmac("sha256", pin, salt, 600000), want):
    sys.exit(1)
note([])
)PY");
}

static QString pinSetupScript()
{
    // Arguments: "aan" or "uit"; stdin: the program, a NUL byte and the PIN
    return QStringLiteral(R"PY(
import hashlib, os, pwd, re, sys
user = pwd.getpwuid(int(os.environ["PKEXEC_UID"])).pw_name
prog, base = "/usr/local/lib/arento/pin-check", "/var/lib/arento-pin"
if not re.fullmatch(r"[a-z_][a-z0-9_-]{0,31}", user):
    sys.exit("Dit kan niet met deze gebruikersnaam")
def write(path, data, mode):
    new = path + ".arento-nieuw"
    fd = os.open(new, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, mode)
    with os.fdopen(fd, "wb") as f:
        f.write(data)
    os.chmod(new, mode)
    os.replace(new, path)
on = sys.argv[1] == "aan"
if on:
    script, pin = sys.stdin.buffer.read().split(b"\0")
    if not re.fullmatch(rb"[0-9]{6,12}", pin):
        sys.exit("Ongeldige pincode")
    os.makedirs("/usr/local/lib/arento", 0o755, exist_ok=True)
    write(prog, script, 0o755)
    os.makedirs(base, 0o700, exist_ok=True)
    os.chmod(base, 0o700)
    salt = os.urandom(16)
    write(os.path.join(base, user), (salt.hex() + " " + hashlib.pbkdf2_hmac("sha256", pin, salt, 600000).hex()).encode(), 0o600)
else:
    for name in (user, user + ".pogingen", user + ".slot"):
        try:
            os.remove(os.path.join(base, name))
        except FileNotFoundError:
            pass
    if os.path.isdir(base) and [n for n in os.listdir(base) if "." not in n]:
        sys.exit(0)  # somebody else still uses a PIN
line = "auth sufficient pam_exec.so quiet seteuid expose_authtok " + prog + "\n"
changed = 0
for service in ("lightdm", "polkit-1"):
    path = "/etc/pam.d/" + service
    source = path if os.path.exists(path) else "/usr/lib/pam.d/" + service
    if not os.path.exists(source) or (not on and source != path):
        continue
    old = open(source).read()
    lines = [l for l in old.splitlines(True) if prog not in l]
    if on:
        at = [i for i, l in enumerate(lines) if re.match(r"@include\s+common-auth\b|auth\s.*\bpam_unix\.so", l)]
        if not at:
            continue
        lines.insert(at[0], line)
        changed += 1
    text = "".join(lines)
    if text != old or source != path:
        write(path, text.encode(), 0o644)
if on and not changed:
    sys.exit("Het aanmeldscherm van deze pc kan dit niet")
if not on:
    for remove, path in ((os.remove, prog), (os.rmdir, base)):
        try:
            remove(path)
        except OSError:
            pass
)PY");
}

QString screenTimeScript()
{
    return QStringLiteral(R"PY(#!/usr/bin/python3 -I
import datetime, grp, os, pwd, subprocess, sys
CONF = os.environ.get("ARENTO_CONF", "/etc/arento/schermtijd.conf") if os.geteuid() else "/etc/arento/schermtijd.conf"
STATE = os.environ.get("ARENTO_STATE", "/var/lib/arento-schermtijd") if os.geteuid() else "/var/lib/arento-schermtijd"

def verdict(minutes, start, end, used, now):
    """Returns the minutes that are left (None: no limit)."""
    left = None
    if minutes:
        left = minutes - used
    if start != end:
        # Whole minutes: with fractions of an hour the warnings could be skipped
        minute, start, end = now.hour * 60 + now.minute, start * 60, end * 60
        inside = start <= minute < end if start < end else minute >= start or minute < end
        until = (end - minute) % 1440 if inside else 0
        left = until if left is None else min(left, until)
    return left

def out(*cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=20).stdout

def is_admin(user):
    groups = {grp.getgrgid(g).gr_name for g in os.getgrouplist(user, pwd.getpwnam(user).pw_gid)}
    return user == "root" or bool(groups & {"sudo", "wheel", "admin"})

def tell(user, text):
    uid = pwd.getpwnam(user).pw_uid
    subprocess.run(["runuser", "-u", user, "--", "env", "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/%d/bus" % uid,
                    "notify-send", "Schermtijd", text], timeout=20)

def check(line, active, now):
    f = line.split()
    if len(f) != 5 or line.startswith("#") or f[0] not in active or is_admin(f[0]):
        return
    user, minutes, start, end = f[0], int(f[1]), int(f[2]), int(f[3])
    path = os.path.join(STATE, user)
    used = warned = 0
    try:
        day, count, last = open(path).read().split()
        used, warned = int(count) if day == str(now.date()) else 0, int(last)
    except (OSError, ValueError):
        pass
    used += 1
    left = verdict(minutes, start, end, used, now)
    tick = int(now.timestamp()) // 60
    # Never without notice: somebody who signs in outside the hours gets one minute
    sign_out = left is not None and left <= 0 and 0 < tick - warned <= 2
    if left is not None and left <= 1 and not sign_out:
        warned = tick
    with open(path + ".nieuw", "w") as h:
        h.write("%s %d %d" % (now.date(), used, warned))
    os.replace(path + ".nieuw", path)
    if sign_out:
        subprocess.run(["loginctl", "terminate-user", user], timeout=20)
    elif left is not None and left <= 1:
        tell(user, "Je tijd is om. Over een minuut word je afgemeld. Sla je werk op.")
    elif left in (15, 5):
        tell(user, "Nog %d minuten. Sla je werk op." % left)

def main():
    now = datetime.datetime.now()
    active = set()
    for row in out("loginctl", "list-sessions", "--no-legend").splitlines():
        info = dict(l.split("=", 1) for l in out("loginctl", "show-session", row.split()[0], "-p", "Name", "-p", "State", "-p", "Class").splitlines() if "=" in l)
        if info.get("State") == "active" and info.get("Class") == "user":
            active.add(info.get("Name"))
    os.makedirs(STATE, 0o755, exist_ok=True)
    for line in open(CONF):
        try:
            check(line, active, now)
        except (OSError, ValueError, KeyError, subprocess.SubprocessError) as e:
            print("Schermtijd: %s" % e, file=sys.stderr)  # one bad line does not stop the others

if __name__ == "__main__":
    main()
)PY");
}

QString kioskScript()
{
    return QStringLiteral(R"SH(#!/bin/sh
# Arento OS kiosk: one website over the whole screen. Ctrl+Alt+End signs out.
URL=$(cat /etc/arento/kiosk.url) || exit 1
openbox --config-file /etc/arento/kiosk-rc.xml &
WM=$!
xset s off -dpms 2>/dev/null
(
    while kill -0 "$WM" 2>/dev/null; do
        PROFILE=$(mktemp -d)
        if command -v firefox-esr >/dev/null 2>&1; then
            firefox-esr --new-instance --profile "$PROFILE" --kiosk "$URL"
        elif command -v firefox >/dev/null 2>&1; then
            firefox --new-instance --profile "$PROFILE" --kiosk "$URL"
        elif ! command -v chromium >/dev/null 2>&1; then
            kill "$WM" # no browser: back to the sign-in screen instead of a black screen
        else
            chromium --user-data-dir="$PROFILE" --no-first-run --kiosk "$URL"
        fi
        rm -rf -- "$PROFILE"
        sleep 1
    done
) &
LOOP=$!
wait "$WM"
kill "$LOOP" 2>/dev/null
exit 0
)SH");
}

QString safeModeScript()
{
    // Runs inside grub-mkconfig, which exports GRUB_DEVICE and the helpers of grub-mkconfig_lib
    return QStringLiteral(R"SH(#!/bin/sh
# An error here must never stop update-grub: a kernel update would then fail. So print all or nothing.
menu=$(
set -e
. /usr/share/grub/grub-mkconfig_lib
kernel=$(ls -1 /boot/vmlinuz-* 2>/dev/null | sort -V | tail -n 1)
[ -n "$kernel" ] || exit 1
version=${kernel#/boot/vmlinuz-}
dir=$(make_system_path_relative_to_its_root /boot)
root=$GRUB_DEVICE
# Like 10_linux: a logical volume keeps its name, and btrfs needs the subvolume
if [ -n "$GRUB_DEVICE_UUID" ] && [ -e "/dev/disk/by-uuid/$GRUB_DEVICE_UUID" ] && ! uses_abstraction "$GRUB_DEVICE" lvm; then root="UUID=$GRUB_DEVICE_UUID"; fi
flags=
if [ "$GRUB_FS" = btrfs ]; then
    subvolume=$(make_system_path_relative_to_its_root /)
    subvolume=${subvolume#/}
    if [ -n "$subvolume" ]; then flags="rootflags=subvol=$subvolume"; fi
fi
entry() {
    echo "menuentry '$1' --class arento --id $2 {"
    prepare_grub_to_access_device "$(${grub_probe:-grub-probe} --target=device /boot)"
    echo "  linux $dir/vmlinuz-$version root=$root ro $flags $GRUB_CMDLINE_LINUX $3"
    if [ -e "/boot/initrd.img-$version" ]; then echo "  initrd $dir/initrd.img-$version"; fi
    echo "}"
}
entry "Arento OS veilige modus" arento-veilig "nomodeset arento.safemode=1"
entry "Arento OS herstel (opdrachtregel)" arento-herstel "nomodeset systemd.unit=multi-user.target"
) 2>/dev/null
[ $? -eq 0 ] && printf '%s\n' "$menu"
exit 0
)SH");
}

// ---------------------------------------------------------------------------
// PIN at sign-in
// ---------------------------------------------------------------------------
QWidget *signInPinCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const bool active = QFile::exists(kPinProgram) && QDir(kPinHashDir).exists();
    QLabel *status = nullptr;
    auto *row = addCard(box, "Pincode bij het aanmelden",
                        QString(active ? "Er is een pincode in gebruik op deze pc. " : "Ook voor vragen om beheerdersrechten. ")
                            + "Je wachtwoord blijft werken. Na 5 foute pogingen werkt de pincode een kwartier niet.", &status);
    QObject::connect(addButton(row, active ? "Wijzigen" : "Instellen", "actionBtn"), &QPushButton::clicked, box, [box, status] {
        const auto ask = [box](const QString &text, bool *ok) { return QInputDialog::getText(box->window(), "Pincode bij het aanmelden", text, QLineEdit::Password, QString(), ok); };
        bool ok = false;
        const QString pin = ask("Kies 6 tot 12 cijfers.\nIedereen met deze pincode kan aanmelden en beheerdersvragen goedkeuren als jij dat kan.", &ok);
        if (!ok)
            return;
        if (!isValidSignInPin(pin)) {
            warn(box, "Pincode", "Gebruik 6 tot 12 cijfers en niet overal hetzelfde cijfer.");
            return;
        }
        if (ask("Typ de pincode nog een keer:", &ok) != pin || !ok) {
            if (ok)
                warn(box, "Pincode", "De twee pincodes zijn niet gelijk.");
            return;
        }
        asRoot(status, "python3", pinSetupScript(), {"aan"}, pinCheckScript().toUtf8() + '\0' + pin.toUtf8(), [status](bool done, const QString &err) {
            status->setText(done ? QString("Ingesteld. Opgeslagen wachtwoorden vragen na aanmelden met de pincode soms nog om je wachtwoord.")
                                 : firstLine(err, "Instellen is niet gelukt"));
        });
    });
    QObject::connect(addButton(row, "Verwijderen"), &QPushButton::clicked, box, [status] {
        asRoot(status, "python3", pinSetupScript(), {"uit"}, {}, [status](bool done, const QString &err) {
            status->setText(done ? QString("Je pincode is verwijderd") : firstLine(err, "Verwijderen is niet gelukt"));
        });
    });
    return box;
}

// ---------------------------------------------------------------------------
// Guest, kiosk and screen time
// ---------------------------------------------------------------------------
static void addGuest(QWidget *box)
{
    const bool on = QFile::exists(kGuestMarker);
    QLabel *status = nullptr;
    auto *cb = addCombo(addCard(box, "Gastaccount", "Aanmelden als gast, zonder wachtwoord. Bestanden van de gast verdwijnen als de pc opnieuw start.", &status),
                        {"Uit", "Aan"}, on ? 1 : 0, "Gastaccount");
    QObject::connect(cb, &QComboBox::currentIndexChanged, box, [box, status, cb](int i) {
        const auto done = [status, cb, i](bool ok, const QString &err) {
            status->setText(ok ? QString(i == 1 ? "Ingeschakeld. Kies Gast op het aanmeldscherm en laat het wachtwoord leeg." : "Het gastaccount is verwijderd")
                               : firstLine(err, "Aanpassen is niet gelukt"));
            if (!ok) {
                const QSignalBlocker quiet(cb);
                cb->setCurrentIndex(1 - i);
            }
        };
        if (i == 1) {
            asRoot(box, "sh", "set -e\n"
                              "if id gast >/dev/null 2>&1; then echo 'Er bestaat al een gebruiker met de naam gast' >&2; exit 1; fi\n"
                              "useradd -m -s /bin/bash -c Gast gast\npasswd -d gast >/dev/null\nchmod 700 /home/gast\n"
                              "echo 'D! /home/gast 0700 gast gast -' > \"$1\"\n", {kGuestMarker}, {}, done);
            return;
        }
        if (QMessageBox::warning(box, "Gastaccount verwijderen", "De bestanden van de gast worden gewist. Dit kan niet ongedaan worden gemaakt.",
                                 QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Ok) {
            const QSignalBlocker quiet(cb);
            cb->setCurrentIndex(1);
            return;
        }
        asRoot(box, "sh", "[ -f \"$1\" ] || exit 1\nloginctl terminate-user gast 2>/dev/null; sleep 1; userdel -r gast 2>/dev/null\n"
                          "if id gast >/dev/null 2>&1; then echo 'De gast is nog aangemeld' >&2; exit 1; fi\nrm -f -- \"$1\"\n", {kGuestMarker}, {}, done);
    });
}

static QString kioskWindowRules()
{
    return QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<openbox_config xmlns=\"http://openbox.org/3.4/rc\">\n"
                          "  <keyboard><keybind key=\"C-A-End\"><action name=\"Exit\"><prompt>no</prompt></action></keybind></keyboard>\n"
                          "  <mouse/>\n"
                          "  <applications><application class=\"*\"><decor>no</decor><focus>yes</focus></application></applications>\n</openbox_config>\n");
}

static void addKiosk(QWidget *box)
{
    const bool on = QFile::exists(kKioskSession);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Kioskmodus", on ? "Ingesteld. Kies de sessie Arento Kiosk op het aanmeldscherm."
                                              : "Toont één website over het hele scherm, zonder bureaublad. Meld je op een openbare plek aan als Gast: de browser kan bij de bestanden van het account.", &status);
    QObject::connect(addButton(row, on ? "Wijzigen" : "Instellen", "actionBtn"), &QPushButton::clicked, box, [box, status] {
        const QStringList browsers{"firefox-esr", "firefox", "chromium"};
        if (std::none_of(browsers.begin(), browsers.end(), [](const QString &b) { return !QStandardPaths::findExecutable(b).isEmpty(); })) {
            warn(box, "Kioskmodus", "Installeer eerst Firefox of Chromium.");
            return;
        }
        bool ok = false;
        const QString url = QInputDialog::getText(box->window(), "Kioskmodus", "Webadres:", QLineEdit::Normal, "https://", &ok).trimmed();
        if (!ok)
            return;
        if (!isValidWebAddress(url)) {
            warn(box, "Kioskmodus", "Vul een volledig webadres in dat begint met https://.");
            return;
        }
        // Three files, separated by a NUL byte
        const QByteArray files = kioskScript().toUtf8() + '\0' + kioskWindowRules().toUtf8() + '\0' + url.toUtf8() + '\n';
        asRoot(status, "python3", "import os, sys\n"
                                  "script, rules, url = sys.stdin.buffer.read().split(b'\\0')\n"
                                  "for d in ('/usr/local/lib/arento', '/etc/arento', '/usr/share/xsessions'):\n    os.makedirs(d, 0o755, exist_ok=True)\n"
                                  "entry = b'[Desktop Entry]\\nName=Arento Kiosk\\nExec=/usr/local/lib/arento/kiosk\\nType=Application\\n'\n"
                                  "for path, data, mode in (('/usr/local/lib/arento/kiosk', script, 0o755), ('/etc/arento/kiosk-rc.xml', rules, 0o644),\n"
                                  "                         ('/etc/arento/kiosk.url', url, 0o644), ('/usr/share/xsessions/arento-kiosk.desktop', entry, 0o644)):\n"
                                  "    with open(path, 'wb') as f:\n        f.write(data)\n    os.chmod(path, mode)\n",
               {}, files, [status](bool done, const QString &err) {
            status->setText(done ? QString("Klaar. Kies Arento Kiosk op het aanmeldscherm. Ctrl+Alt+End meldt af.") : firstLine(err, "Instellen is niet gelukt"));
        });
    });
    auto *off = addButton(row, "Verwijderen");
    off->setEnabled(on);
    QObject::connect(off, &QPushButton::clicked, box, [status, off] {
        asRoot(status, "sh", "rm -f -- /usr/share/xsessions/arento-kiosk.desktop /usr/local/lib/arento/kiosk /etc/arento/kiosk-rc.xml /etc/arento/kiosk.url", {}, {},
               [status, off](bool done, const QString &err) {
            status->setText(done ? QString("De kioskmodus is verwijderd") : firstLine(err, "Verwijderen is niet gelukt"));
            off->setEnabled(!done);
        });
    });
}

static void saveScreenTime(QWidget *box, QLabel *status, const ScreenTime &rule)
{
    QList<ScreenTime> rules = readScreenTime();
    rules.removeIf([&rule](const ScreenTime &t) { return t.user == rule.user; });
    rules << rule;
    const QByteArray files = screenTimeScript().toUtf8() + '\0' + screenTimeFile(rules).toUtf8();
    asRoot(box, "python3", "import os, subprocess, sys\n"
                           "script, conf = sys.stdin.buffer.read().split(b'\\0')\n"
                           "os.makedirs('/usr/local/lib/arento', 0o755, exist_ok=True)\nos.makedirs('/etc/arento', 0o755, exist_ok=True)\n"
                           "unit = '/etc/systemd/system/arento-schermtijd.'\n"
                           "for path, data, mode in (('/usr/local/lib/arento/schermtijd', script, 0o755), ('/etc/arento/schermtijd.conf', conf, 0o644),\n"
                           "    (unit + 'service', b'[Unit]\\nDescription=Arento schermtijd\\n[Service]\\nType=oneshot\\nExecStart=/usr/local/lib/arento/schermtijd\\n', 0o644),\n"
                           "    (unit + 'timer', b'[Unit]\\nDescription=Arento schermtijd\\n[Timer]\\nOnCalendar=*-*-* *:*:00\\nAccuracySec=1s\\n[Install]\\nWantedBy=timers.target\\n', 0o644)):\n"
                           "    with open(path, 'wb') as f:\n        f.write(data)\n    os.chmod(path, mode)\n"
                           "subprocess.run(['systemctl', 'daemon-reload'], check=True)\n"
                           "subprocess.run(['systemctl', 'enable', '--now', 'arento-schermtijd.timer'], check=True)\n",
           {}, files, [status](bool done, const QString &err) {
        status->setText(done ? QString("Opgeslagen") : firstLine(err, "Opslaan is niet gelukt"));
    });
}

static void editScreenTime(QWidget *box, QLabel *status, const QString &user)
{
    ScreenTime now;
    now.user = user;
    for (const ScreenTime &t : readScreenTime()) {
        if (t.user == user)
            now = t;
    }
    QDialog dlg(box->window());
    dlg.setWindowTitle("Schermtijd van " + user);
    auto *form = new QFormLayout(&dlg);
    const QList<int> minutes{0, 30, 60, 90, 120, 180, 240}, ages{0, 6, 9, 12, 16};
    auto *limit = new QComboBox(&dlg);
    limit->addItems({"Geen limiet", "30 minuten", "1 uur", "1,5 uur", "2 uur", "3 uur", "4 uur"});
    limit->setCurrentIndex(qMax(0, int(minutes.indexOf(now.minutes))));
    auto *from = new QComboBox(&dlg), *until = new QComboBox(&dlg), *age = new QComboBox(&dlg);
    for (int h = 0; h < 24; ++h) {
        from->addItem(QString("%1:00").arg(h, 2, 10, QChar('0')));
        until->addItem(QString("%1:00").arg(h, 2, 10, QChar('0')));
    }
    from->setCurrentIndex(now.from);
    until->setCurrentIndex(now.until);
    age->addItems({"Alles toestaan", "Tot 6 jaar", "Tot 9 jaar", "Tot 12 jaar", "Tot 16 jaar"});
    age->setCurrentIndex(qMax(0, int(ages.indexOf(now.age))));
    form->addRow("Per dag", limit);
    form->addRow("Vanaf", from);
    form->addRow("Tot", until);
    form->addRow("Apps in de Store", age);
    auto *note = new QLabel("Twee keer hetzelfde uur betekent de hele dag. Als de tijd om is, wordt het account afgemeld. Er komt een melding 15, 5 en 1 minuut vooraf.", &dlg);
    note->setWordWrap(true);
    form->addRow(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    const QPointer<QWidget> alive(box);
    if (dlg.exec() != QDialog::Accepted || !alive)
        return;
    now.minutes = minutes.value(limit->currentIndex());
    now.from = from->currentIndex();
    now.until = until->currentIndex();
    now.age = ages.value(age->currentIndex());
    saveScreenTime(box, status, now);
}

QWidget *otherPeopleCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    // An administrator could undo the limits, so only ordinary accounts get them
    AsyncProc::run("sh", {"-c", "getent passwd | awk -F: '$3 >= 1000 && $3 < 60000 {print $1}' | while read -r u; do id -nG \"$u\" | tr ' ' '\\n' | grep -qxE 'sudo|wheel|admin' || echo \"$u\"; done"},
                   box, [box](int, const QString &out, const QString &) {
        for (const QString &user : out.split('\n', Qt::SkipEmptyParts)) {
            if (!SysBackends::isValidUserName(user) || user == QLatin1String("gast"))
                continue;
            QLabel *status = nullptr;
            auto *btn = addButton(addCard(box, "Schermtijd van " + user, "Tijd per dag, vaste uren en apps die bij de leeftijd passen", &status), "Aanpassen");
            QObject::connect(btn, &QPushButton::clicked, box, [box, status, user] { editScreenTime(box, status, user); });
        }
    }, 5000);
    addGuest(box);
    addKiosk(box);
    return box;
}

// ---------------------------------------------------------------------------
// Vault
// ---------------------------------------------------------------------------
QWidget *vaultCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Kluis", "Een map in je persoonlijke map die op slot gaat met een eigen wachtwoord", &status);
    auto *open = addButton(row, "Openen", "actionBtn");
    auto *close = addButton(row, "Op slot");
    if (QStandardPaths::findExecutable("gocryptfs").isEmpty()) {
        status->setText("De persoonlijke kluis is op deze pc nog niet geïnstalleerd");
        open->setEnabled(false);
        close->setEnabled(false);
        return box;
    }
    const QString locked = QDir::homePath() + "/.kluis-versleuteld", folder = QDir::homePath() + "/Kluis";
    QObject::connect(open, &QPushButton::clicked, box, [=] {
        const bool fresh = !QFile::exists(locked + "/gocryptfs.conf");
        bool ok = false;
        const auto ask = [box, &ok](const QString &text) { return QInputDialog::getText(box->window(), "Kluis", text, QLineEdit::Password, QString(), &ok); };
        const QString secret = ask(fresh ? "Kies een wachtwoord van minstens 8 tekens.\nZonder dit wachtwoord zijn de bestanden voorgoed weg." : "Wachtwoord van de kluis:");
        if (!ok || secret.isEmpty())
            return;
        if (fresh) {
            if (secret.size() < 8) {
                warn(box, "Kluis", "Gebruik minstens 8 tekens.");
                return;
            }
            const QString again = ask("Typ het wachtwoord nog een keer:");
            if (!ok)
                return;
            if (again != secret) {
                warn(box, "Kluis", "De twee wachtwoorden zijn niet gelijk.");
                return;
            }
        }
        if (!QDir().mkpath(locked) || !QDir().mkpath(folder)) {
            status->setText("De map kan niet worden gemaakt");
            return;
        }
        const QByteArray line = secret.toUtf8() + '\n';
        const auto mount = [=] {
            AsyncProc::run("gocryptfs", {"-q", "--", locked, folder}, box, [=](int code, const QString &, const QString &err) {
                status->setText(code == 0 ? QString("De kluis is open. Zet hem op slot als je klaar bent.") : firstLine(err, "Het wachtwoord klopt niet"));
                if (code == 0)
                    QProcess::startDetached("xdg-open", {folder});
            }, 60000, line);
        };
        if (!fresh) {
            mount();
            return;
        }
        AsyncProc::run("gocryptfs", {"-init", "-q", "--", locked}, box, [=](int code, const QString &, const QString &err) {
            if (code == 0)
                mount();
            else
                status->setText(firstLine(err, "De kluis kan niet worden gemaakt"));
        }, 60000, line);
    });
    QObject::connect(close, &QPushButton::clicked, box, [=] {
        AsyncProc::run("sh", {"-c", "fusermount3 -u -- \"$1\" 2>/dev/null || fusermount -u -- \"$1\"", "sh", folder}, box, [status](int code, const QString &, const QString &err) {
            status->setText(code == 0 ? QString("De kluis is op slot") : firstLine(err, "Sluit eerst de bestanden die nog open zijn"));
        }, 20000);
    });
    return box;
}

// ---------------------------------------------------------------------------
// Safe mode
// ---------------------------------------------------------------------------
QWidget *safeModeCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const bool grub = !QStandardPaths::findExecutable("update-grub", {"/usr/sbin", "/sbin"}).isEmpty();
    const auto add = [box, grub](const QString &title, const QString &text, const QString &id) {
        QLabel *status = nullptr;
        auto *btn = addButton(addCard(box, title, grub ? text : QString("Deze pc gebruikt een ander opstartprogramma"), &status), "Nu opnieuw opstarten");
        btn->setEnabled(grub);
        QObject::connect(btn, &QPushButton::clicked, box, [box, status, title, id] {
            if (QMessageBox::warning(box, title, "De pc start nu één keer opnieuw op in deze modus. Sla eerst je werk op.",
                                     QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Ok)
                return;
            status->setText("Voorbereiden...");
            asRoot(status, "sh", "set -e\numask 022\ncat > \"$1\"\nchmod 755 \"$1\"\nPATH=$PATH:/usr/sbin:/sbin\nupdate-grub >/dev/null 2>&1\n"
                             // GRUB cannot write on these: the choice would then stay after the next start
                             "if grub-probe --target=abstraction /boot/grub | grep -qE 'lvm|diskfilter|cryptodisk|raid' || [ \"$(grub-probe --target=fs /boot/grub)\" = btrfs ]; then\n"
                             "echo 'Start de pc zelf opnieuw op en kies deze modus in het startmenu' >&2; exit 1; fi\n"
                             "grep -q -- \"$2\" /boot/grub/grub.cfg || { echo 'Deze pc kan deze modus niet starten' >&2; exit 1; }\ngrub-reboot \"$2\"\nsystemctl reboot\n",
                   {kSafeModePath, id}, safeModeScript().toUtf8(), [status](bool ok, const QString &err) {
                status->setText(ok ? QString("De pc start opnieuw op") : firstLine(err, "Voorbereiden is niet gelukt"));
            });
        });
    };
    add("Veilige modus", "Zonder het stuurprogramma van de grafische kaart, zonder effecten en zonder apps die vanzelf starten", "arento-veilig");
    add("Herstel met de opdrachtregel", "Als het bureaublad niet meer start. Meld je aan en typ bijvoorbeeld sudo timeshift --restore", "arento-herstel");
    return box;
}

QWidget *windowsNextDoorPage()
{
    auto *box = new QWidget;
    auto *vl = stack(box);
    const QStringList steps = UxOobe::windows11BitLockerDualBootChecklist();
    for (const QString &step : steps)
        addCard(box, "Stap " + step.section(". ", 0, 0), step.section(". ", 1));
    vl->addStretch();
    return box;
}

// ---------------------------------------------------------------------------
// Network
// ---------------------------------------------------------------------------
QWidget *proxyScriptCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Proxyscript", "Adres van een PAC-bestand, voor apps die de proxy van het bureaublad volgen", &status);
    auto *address = new QLineEdit(box);
    address->setObjectName("inlineSearch");
    address->setMinimumWidth(240);
    address->setPlaceholderText("https://voorbeeld.be/proxy.pac");
    address->setAccessibleName("Adres van het proxyscript");
    row->addWidget(address);
    AsyncProc::run("gsettings", {"get", "org.gnome.system.proxy", "autoconfig-url"}, address, [address](int code, const QString &out, const QString &) {
        if (code == 0 && address->text().isEmpty())
            address->setText(QString(out).remove('\''));
    }, 5000);
    QObject::connect(addButton(row, "Opslaan", "actionBtn"), &QPushButton::clicked, box, [address, status] {
        const QString url = address->text().trimmed();
        if (!url.isEmpty() && !isValidWebAddress(url)) {
            status->setText("Vul een volledig webadres in, of maak het veld leeg");
            return;
        }
        AsyncProc::run("sh", {"-c", "gsettings set org.gnome.system.proxy autoconfig-url \"$1\" && gsettings set org.gnome.system.proxy mode \"$2\"", "sh",
                              "'" + url + "'", url.isEmpty() ? "none" : "auto"}, status, [status, url](int code, const QString &, const QString &err) {
            status->setText(code != 0 ? firstLine(err, "Opslaan is niet gelukt") : url.isEmpty() ? QString("Uitgeschakeld") : QString("Opgeslagen. Start open apps opnieuw."));
        }, 10000);
    });
    return box;
}

QWidget *mobileCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    AsyncProc::run("nmcli", {"-t", "-f", "DEVICE,TYPE", "device"}, box, [box](int, const QString &out, const QString &) {
        if (!out.contains(":gsm"))
            return; // no modem in this pc
        QLabel *status = nullptr;
        auto *btn = addButton(addCard(box, "Mobiel netwerk", "Internet via de simkaart in deze pc", &status), "Instellen", "actionBtn");
        QObject::connect(btn, &QPushButton::clicked, box, [box, status] {
            bool ok = false;
            const QString apn = QInputDialog::getText(box->window(), "Mobiel netwerk", "Toegangspunt (APN) van je provider:", QLineEdit::Normal, "internet", &ok).trimmed();
            static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9.-]{0,98}$"));
            if (!ok)
                return;
            if (!valid.match(apn).hasMatch()) {
                status->setText("Dit toegangspunt klopt niet");
                return;
            }
            AsyncProc::run("nmcli", {"connection", "add", "type", "gsm", "con-name", "Mobiel netwerk", "ifname", "*", "apn", apn}, status, [status](int code, const QString &, const QString &err) {
                status->setText(code == 0 ? QString("Ingesteld. De pc verbindt vanzelf als er bereik is.") : firstLine(err, "Instellen is niet gelukt"));
            }, 30000);
        });
    }, 5000);
    return box;
}

QWidget *trustCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    AsyncProc::run("systemctl", {"is-active", "firewalld"}, box, [box](int code, const QString &, const QString &) {
        if (code != 0)
            return; // ufw knows no zones: one set of rules for every network
        AsyncProc::run("nmcli", {"-t", "-f", "NAME,UUID,TYPE", "connection", "show", "--active"}, box, [box](int, const QString &out, const QString &) {
            for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
                const QStringList f = SysBackends::splitNmcliTerse(line);
                if (f.value(2) != QLatin1String("802-11-wireless") && f.value(2) != QLatin1String("802-3-ethernet"))
                    continue;
                AsyncProc::run("nmcli", {"-g", "connection.zone", "connection", "show", f.value(1)}, box, [box, f](int, const QString &zone, const QString &) {
                    QLabel *status = nullptr;
                    auto *cb = addCombo(addCard(box, "Type netwerk: " + f.value(0), "Openbaar: andere apparaten kunnen deze pc niet vinden", &status),
                                        {"Openbaar", "Privé"}, zone == QLatin1String("home") ? 1 : 0, "Type netwerk");
                    QObject::connect(cb, &QComboBox::currentIndexChanged, box, [box, status, uuid = f.value(1)](int i) {
                        AsyncProc::run("nmcli", {"connection", "modify", uuid, "connection.zone", i == 1 ? "home" : "public"}, box, [status](int result, const QString &, const QString &err) {
                            status->setText(result == 0 ? QString("Opgeslagen") : firstLine(err, "Opslaan is niet gelukt"));
                        }, 30000);
                    });
                }, 5000);
            }
        }, 5000);
    }, 5000);
    return box;
}

bool addVpnDialog(QWidget *parent)
{
    const QStringList types = installedVpnTypes("/usr/lib/NetworkManager/VPN");
    if (types.isEmpty()) {
        warn(parent, "VPN toevoegen", "Installeer eerst ondersteuning voor de VPN van je werk of school:\n"
                                      "network-manager-strongswan (IKEv2), network-manager-l2tp of network-manager-sstp.");
        return false;
    }
    QDialog dlg(parent);
    dlg.setWindowTitle("VPN toevoegen");
    auto *form = new QFormLayout(&dlg);
    auto *type = new QComboBox(&dlg);
    for (const QString &t : types)
        type->addItem(t == QLatin1String("strongswan") ? QString("IKEv2") : t.toUpper(), t);
    auto *name = new QLineEdit(&dlg), *server = new QLineEdit(&dlg), *user = new QLineEdit(&dlg);
    form->addRow("Type", type);
    form->addRow("Naam", name);
    form->addRow("Server", server);
    form->addRow("Gebruikersnaam", user);
    auto *note = new QLabel("Het wachtwoord wordt gevraagd bij het verbinden en niet bewaard.", &dlg);
    note->setWordWrap(true);
    form->addRow(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, [&] {
        const QStringList cmd = vpnArguments(type->currentData().toString(), name->text(), server->text().trimmed(), user->text().trimmed());
        if (cmd.isEmpty()) {
            note->setText("Vul een naam, een server en een gebruikersnaam in, zonder spaties of komma's.");
            return;
        }
        buttons->setEnabled(false);
        AsyncProc::run("nmcli", cmd, &dlg, [&dlg, note, buttons](int code, const QString &, const QString &err) {
            if (code == 0) {
                dlg.accept();
                return;
            }
            buttons->setEnabled(true);
            note->setText(firstLine(err, "Toevoegen is niet gelukt"));
        }, 30000);
    });
    form->addRow(buttons);
    return dlg.exec() == QDialog::Accepted;
}

} // namespace AccessSettings

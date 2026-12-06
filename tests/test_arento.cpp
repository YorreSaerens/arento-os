#include <QApplication>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QDir>
#include <QImage>
#include <iostream>

#include "security.h"
#include "network.h"
#include "accessibility.h"
#include "powertoys.h"
#include "apps.h"
#include "recovery.h"
#include "hardware.h"
#include "gaming.h"

#define ARENTO_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "[FAIL] " << msg << " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
            return 1; \
        } else { \
            std::cout << "[PASS] " << msg << "\n"; \
        } \
    } while (0)

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QTemporaryDir tmpHome;
    if (tmpHome.isValid()) {
        qputenv("HOME", tmpHome.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", (tmpHome.path() + "/.config").toUtf8());
    }
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    // 1. Security SHA-256 PIN verification
    Security::setPin("1234");
    ARENTO_ASSERT(Security::verifyPin("1234"), "Security::verifyPin accepts valid PIN");
    ARENTO_ASSERT(!Security::verifyPin("9999"), "Security::verifyPin rejects invalid PIN");

    // 2. Network helpers
    const QString ip = Network::localIpAddress();
    ARENTO_ASSERT(!ip.isEmpty(), "Network::localIpAddress returns non-empty IP");

    // 3. Accessibility & i18n
    Accessibility::setSystemLanguage("Nederlands (België)");
    ARENTO_ASSERT(Accessibility::currentSystemLanguage() == "Nederlands (België)",
                  "Accessibility::setSystemLanguage persists locale");

    // 4. Headless UI instantiation smoke tests (verifies zero crashes / null derefs)
    {
        OobeWizard oobe;
        ARENTO_ASSERT(oobe.width() >= 700, "OobeWizard instantiates cleanly");

        EmojiPickerDialog emoji(false);
        ARENTO_ASSERT(emoji.width() >= 400, "EmojiPickerDialog v2 instantiates cleanly");

        QImage dummy(64, 64, QImage::Format_RGB32);
        dummy.fill(QColor("#0067C0"));
        ColorPickerDialog cp(dummy, false);
        ARENTO_ASSERT(cp.pickedHex() == "#0067C0", "ColorPickerDialog picks exact HEX color");

        QList<ClipboardEntry> entries;
        ClipboardEntry e1;
        e1.text = "Arento OS Test";
        e1.pinned = true;
        entries.append(e1);
        ClipboardHistoryDialog clipDlg(entries, false);
        ARENTO_ASSERT(clipDlg.width() >= 400, "ClipboardHistoryDialog v2 instantiates cleanly");

        MagnifierOverlay mag;
        mag.setZoom(2.5);
        ARENTO_ASSERT(qAbs(mag.zoom() - 2.5) < 0.01, "MagnifierOverlay sets zoom level");

        OnScreenKeyboard osk;
        ARENTO_ASSERT(osk.width() >= 700, "OnScreenKeyboard instantiates cleanly");

        LiveCaptionsBar cap;
        ARENTO_ASSERT(cap.width() >= 600, "LiveCaptionsBar instantiates cleanly");

        DriverManagerApp drv;
        ARENTO_ASSERT(drv.windowTitle().contains("Stuurprogramma"), "DriverManagerApp instantiates cleanly");

        SecurityCenterApp sec;
        ARENTO_ASSERT(sec.windowTitle().contains("Beveiliging"), "SecurityCenterApp instantiates cleanly");

        UpdateCenterWidget upd(false);
        ARENTO_ASSERT(upd.layout() != nullptr, "UpdateCenterWidget instantiates cleanly");

        RecoveryCenterWidget rec(false);
        ARENTO_ASSERT(rec.layout() != nullptr, "RecoveryCenterWidget instantiates cleanly");

        GameBarOverlay gb;
        ARENTO_ASSERT(!gb.isVisible(), "GameBarOverlay starts hidden cleanly");
    }

    std::cout << "=== ALL ARENTO OS REGRESSION TESTS PASSED ===\n";
    return 0;
}

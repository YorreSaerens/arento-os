#pragma once
#include <QWidget>
#include <QDialog>
#include <QString>
#include <functional>

class QLabel;
class QPushButton;
class QProgressBar;
class QLineEdit;

namespace Security {
// Windows 11-style UAC prompt that runs an admin command via sudo -S cleanly without terminal popup
bool runElevatedCommand(const QString &actionTitle, const QString &program,
                        const QStringList &args, QWidget *parent = nullptr,
                        QString *outputOut = nullptr, int timeoutMs = 120000);

// Scan a file or directory with ClamAV (clamscan); offers to quarantine what it finds.
// onDone runs when the scan has ended or could not start, and again after quarantining.
void scanPathWithClamAV(const QString &path, QWidget *parent = nullptr, const std::function<void()> &onDone = {});

// Verify Windows Hello PIN (SHA-256 salted hash in QSettings)
bool hasPinConfigured();
void setPin(const QString &pin);
void clearPin();
bool verifyPin(const QString &pin);

// LUKS2 + TPM2 & BitLocker-style Recovery Key management (systemd-cryptenroll)
QStringList parseLuksDevices(const QString &lsblkOut);
bool enrollTpm2ForLuks(const QString &luksDev, QWidget *parent = nullptr);
bool generateLuksRecoveryKey(const QString &luksDev, QWidget *parent = nullptr);
} // namespace Security

// Windows 11-style User Account Control (UAC) Dialog
class UacDialog : public QDialog
{
    Q_OBJECT
public:
    explicit UacDialog(const QString &actionTitle, const QString &commandPreview, QWidget *parent = nullptr);
    QString password() const;

private:
    QLineEdit *m_passEdit = nullptr;
};

// Arento Beveiliging (Windows Security-equivalent dashboard)
class SecurityCenterApp : public QWidget
{
    Q_OBJECT
public:
    explicit SecurityCenterApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

private:
    void refreshStatus();
    QLabel *m_fwStatus = nullptr;
    QLabel *m_avStatus = nullptr;
    QLabel *m_sbStatus = nullptr;
    QLabel *m_encStatus = nullptr;
    QStringList m_luksDevs; // from the last status refresh
    QProgressBar *m_scanBar = nullptr;
    QLabel *m_scanLog = nullptr;
    bool m_ufwActive = false;
    bool m_dark = false;
};

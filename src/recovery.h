#pragma once
#include <QWidget>

class QLabel;
class QProgressBar;
class QPushButton;

// Unified Arento Update (APT + Kernel + Flatpak + LVFS Firmware)
class UpdateCenterWidget : public QWidget
{
    Q_OBJECT
public:
    explicit UpdateCenterWidget(bool dark, QWidget *parent = nullptr);

private:
    void checkAllUpdates();
    void installAllUpdates();
    void scheduleOfflineUpdate();

    QLabel *m_headline = nullptr;
    QLabel *m_lastCheck = nullptr;
    QLabel *m_aptLbl = nullptr;
    QLabel *m_fpLbl = nullptr;
    QLabel *m_fwLbl = nullptr;
    bool m_fwPending = false; // firmware updates found by the last check
    bool m_fwFailed = false;  // the last firmware check did not work
    QProgressBar *m_bar = nullptr;
    QPushButton *m_checkBtn = nullptr;
    QPushButton *m_instBtn = nullptr;
    bool m_dark = false;
};

// System Restore (Timeshift/Btrfs Snapshots), File History Backup (rsync) & Factory Reset
class RecoveryCenterWidget : public QWidget
{
    Q_OBJECT
public:
    explicit RecoveryCenterWidget(bool dark, QWidget *parent = nullptr);

private:
    void refreshSnapshots();
    void runFileBackup();
    void resetSettingsKeepFiles();
    void fullFactoryReset();

    QLabel *m_snapLbl = nullptr;
    QLabel *m_backupLbl = nullptr;
    QProgressBar *m_backupBar = nullptr;
    bool m_dark = false;
};

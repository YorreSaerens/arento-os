#pragma once
#include <QWidget>
#include <QJsonArray>
#include <QPointer>
#include <QString>

class QTextBrowser;
class QLineEdit;
class QComboBox;
class QLabel;
class QProcess;
class QPushButton;

// Privacy-first Local AI Assistant (Ollama 127.0.0.1:11434 + instant local System Actions)
class ArentoAiApp : public QWidget
{
    Q_OBJECT
public:
    explicit ArentoAiApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    // Match natural Dutch/English commands directly to Arento system actions (works 100% offline)
    static QString matchLocalAction(const QString &prompt);

signals:
    void systemActionRequested(const QString &actionId);

private:
    void sendPrompt();
    void appendBubble(const QString &who, const QString &text, bool isUser);
    void ask(const QString &prompt);
    void loadModels();

    QTextBrowser *m_chat = nullptr;
    QLineEdit *m_input = nullptr;
    QComboBox *m_modelCombo = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_stop = nullptr;
    QPointer<QProcess> m_request;
    QJsonArray m_history; // of this conversation; it is not saved
    bool m_dark = false;
};

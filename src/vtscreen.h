#pragma once
#include <QByteArray>
#include <QString>
#include <QStringDecoder>
#include <QVector>
#include <deque>

// Screen model and parser for the xterm subset that shells and full-screen
// programs (nano, vim, top, less) use. No widgets: TerminalView paints it.

struct VtCell {
    // 0 = default colour, otherwise kIndexed|n (256 colour palette) or kRgb|0xRRGGBB
    static constexpr quint32 kIndexed = 0x01000000u;
    static constexpr quint32 kRgb = 0x02000000u;
    enum Attr : quint16 { Bold = 1, Dim = 2, Italic = 4, Underline = 8, Inverse = 16, Strike = 32,
                          WideTail = 64 };
    char32_t ch = U' ';
    quint32 fg = 0;
    quint32 bg = 0;
    quint16 attrs = 0;
};

using VtLine = QVector<VtCell>;

class VtScreen
{
public:
    explicit VtScreen(int columns = 80, int rows = 24);

    void feed(const QByteArray &bytes);
    void resize(int columns, int rows);

    int columns() const { return m_cols; }
    int rows() const { return m_rows; }
    int cursorColumn() const { return m_x; }
    int cursorRow() const { return m_y; }
    bool cursorVisible() const { return m_cursorVisible; }
    bool alternateScreen() const { return m_alt; }
    bool applicationCursorKeys() const { return m_appCursor; }
    bool bracketedPaste() const { return m_bracketedPaste; }
    QString title() const { return m_title; }

    // Line 0 is the oldest scrollback line; scrollbackSize() is the first screen row
    int scrollbackSize() const { return int(m_scrollback.size()); }
    qint64 droppedLines() const { return m_dropped; } // lines that fell off the history
    int lineCount() const { return scrollbackSize() + m_rows; }
    const VtLine &line(int index) const;
    QString lineText(int index) const; // trailing blanks removed
    bool lineWrapped(int index) const; // continues on the next line
    QString screenText() const;

    // Bytes the terminal has to send back (cursor position and device reports)
    QByteArray takeReply();

private:
    struct Row {
        VtLine cells;
        bool wrapped = false;
    };
    struct Cursor {
        int x = 0, y = 0;
        VtCell pen;
        bool origin = false;
        bool graphics = false;
    };
    enum class State { Ground, Escape, Charset, Csi, Osc, String };

    Row blankRow() const;
    VtCell blankCell() const;
    void reset();
    void process(char32_t c);
    void control(char32_t c);
    void escape(char32_t c);
    void csi(char32_t final);
    void sgr(const QList<int> &p);
    void setMode(int mode, bool on);
    void put(char32_t c);
    void lineFeed();
    void reverseLineFeed();
    void scrollUp(int count);
    void scrollDown(int count);
    void eraseInRow(int y, int from, int to);
    void moveTo(int x, int y);
    void saveCursor();
    void restoreCursor();
    Cursor currentCursor() const;
    void applyCursor(const Cursor &c);
    void switchScreen(bool alt);
    void trimScrollback();
    void repairWide(VtLine &cells) const;

    int m_cols = 80, m_rows = 24;
    QVector<Row> m_screen;
    QVector<Row> m_primary; // primary screen while the alternate one is shown
    std::deque<Row> m_scrollback;
    int m_x = 0, m_y = 0;
    int m_top = 0, m_bottom = 23; // scroll region, inclusive
    bool m_pendingWrap = false;
    VtCell m_pen;
    Cursor m_saved;
    Cursor m_primaryCursor; // primary cursor while the alternate screen is shown
    qint64 m_dropped = 0;
    bool m_alt = false;
    bool m_autoWrap = true;
    bool m_origin = false;
    bool m_insert = false;
    bool m_cursorVisible = true;
    bool m_appCursor = false;
    bool m_bracketedPaste = false;
    bool m_graphics = false; // DEC special graphics (line drawing) in G0
    char32_t m_last = U' ';

    State m_state = State::Ground;
    QString m_params;
    QString m_osc;
    bool m_stringEsc = false;
    char32_t m_charsetTarget = 0;
    QStringDecoder m_utf8{QStringDecoder::Utf8};
    char16_t m_highSurrogate = 0;
    QString m_title;
    QByteArray m_reply;
};

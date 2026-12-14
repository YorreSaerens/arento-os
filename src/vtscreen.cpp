#include "vtscreen.h"
#include <QStringList>
#include <algorithm>

namespace {
constexpr int kScrollbackLimit = 5000;
constexpr int kMaxSequence = 4096; // longer control strings are dropped

// Display width: 0 for combining marks, 2 for East Asian wide characters and emoji
int cellWidth(char32_t c)
{
    if (c < 0x300)
        return 1;
    const QChar::Category cat = QChar::category(c);
    if (cat == QChar::Mark_NonSpacing || cat == QChar::Mark_Enclosing || cat == QChar::Other_Format)
        return 0;
    if ((c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0xA4CF) || (c >= 0xAC00 && c <= 0xD7A3)
        || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF00 && c <= 0xFF60)
        || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1F64F) || (c >= 0x1F900 && c <= 0x1F9FF)
        || (c >= 0x20000 && c <= 0x3FFFD))
        return 2;
    return 1;
}

// DEC special graphics set (ESC ( 0), used for boxes by dialog, mc and friends
char32_t decGraphics(char32_t c)
{
    static const char32_t map[] = U"◆▒␉␌␍␊°±␤␋┘┐┌└┼⎺⎻─⎼⎽├┤┴┬│≤≥π≠£·";
    return (c >= U'`' && c <= U'~') ? map[c - U'`'] : c;
}
} // namespace

VtScreen::VtScreen(int columns, int rows)
    : m_cols(qMax(2, columns)), m_rows(qMax(1, rows))
{
    reset();
}

VtCell VtScreen::blankCell() const
{
    VtCell c;
    c.bg = m_pen.bg; // erasing keeps the current background colour
    return c;
}

VtScreen::Row VtScreen::blankRow() const
{
    Row r;
    r.cells = VtLine(m_cols, blankCell());
    return r;
}

void VtScreen::reset()
{
    m_pen = VtCell();
    m_screen = QVector<Row>(m_rows, blankRow());
    m_primary.clear();
    m_alt = false;
    m_x = m_y = 0;
    m_top = 0;
    m_bottom = m_rows - 1;
    m_pendingWrap = false;
    m_saved = Cursor();
    m_autoWrap = true;
    m_origin = m_insert = m_appCursor = m_bracketedPaste = m_graphics = false;
    m_cursorVisible = true;
}

const VtLine &VtScreen::line(int index) const
{
    const int sb = scrollbackSize();
    if (index < sb)
        return m_scrollback[size_t(qMax(0, index))].cells;
    return m_screen.at(qBound(0, index - sb, m_rows - 1)).cells;
}

bool VtScreen::lineWrapped(int index) const
{
    const int sb = scrollbackSize();
    if (index < sb)
        return m_scrollback[size_t(qMax(0, index))].wrapped;
    return m_screen.at(qBound(0, index - sb, m_rows - 1)).wrapped;
}

QString VtScreen::lineText(int index) const
{
    QString out;
    for (const VtCell &c : line(index)) {
        if (!(c.attrs & VtCell::WideTail))
            out += QString::fromUcs4(&c.ch, 1);
    }
    while (out.endsWith(QLatin1Char(' ')))
        out.chop(1);
    return out;
}

QString VtScreen::screenText() const
{
    QStringList lines;
    for (int i = scrollbackSize(); i < lineCount(); ++i)
        lines << lineText(i);
    while (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    return lines.join(QLatin1Char('\n'));
}

QByteArray VtScreen::takeReply()
{
    QByteArray r;
    r.swap(m_reply);
    return r;
}

void VtScreen::feed(const QByteArray &bytes)
{
    const QString text = m_utf8.decode(bytes); // keeps incomplete sequences for the next call
    for (const QChar ch : text) {
        const char16_t u = ch.unicode();
        if (QChar::isHighSurrogate(u)) {
            m_highSurrogate = u;
            continue;
        }
        if (QChar::isLowSurrogate(u)) {
            if (m_highSurrogate)
                process(QChar::surrogateToUcs4(m_highSurrogate, u));
            m_highSurrogate = 0;
            continue;
        }
        process(u);
    }
}

void VtScreen::process(char32_t c)
{
    if (m_state == State::Osc || m_state == State::String) {
        // Terminated by BEL or ST (ESC \)
        const bool st = m_stringEsc && c == U'\\';
        if (c == 0x07 || st) {
            if (m_state == State::Osc && (m_osc.startsWith(QLatin1String("0;")) || m_osc.startsWith(QLatin1String("2;"))))
                m_title = m_osc.mid(2);
            m_state = State::Ground;
        } else if (c == 0x18 || c == 0x1A) {
            m_state = State::Ground;
        } else if (c != 0x1B && m_state == State::Osc && m_osc.size() < kMaxSequence) {
            m_osc += QString::fromUcs4(&c, 1);
        }
        m_stringEsc = (c == 0x1B);
        return;
    }
    if (c < 0x20 || c == 0x7F) {
        control(c);
        return;
    }
    switch (m_state) {
    case State::Ground:
        put(m_graphics ? decGraphics(c) : c);
        break;
    case State::Escape:
        escape(c);
        break;
    case State::Charset:
        if (m_charsetTarget == U'(')
            m_graphics = (c == U'0');
        m_state = State::Ground;
        break;
    case State::Csi:
        if (c >= 0x40 && c <= 0x7E) {
            m_state = State::Ground;
            csi(c);
        } else if (m_params.size() < kMaxSequence) {
            m_params += QChar(char16_t(c));
        }
        break;
    default:
        break;
    }
}

void VtScreen::control(char32_t c)
{
    switch (c) {
    case 0x1B:
        m_state = State::Escape;
        break;
    case 0x18:
    case 0x1A:
        m_state = State::Ground;
        break;
    case '\b':
        if (m_x > 0)
            --m_x;
        m_pendingWrap = false;
        break;
    case '\t':
        m_x = qMin(m_cols - 1, (m_x / 8 + 1) * 8);
        break;
    case '\n':
    case '\v':
    case '\f':
        m_screen[m_y].wrapped = false;
        lineFeed();
        break;
    case '\r':
        m_x = 0;
        m_pendingWrap = false;
        break;
    default:
        break; // BEL, SO/SI and the rest
    }
}

void VtScreen::escape(char32_t c)
{
    m_state = State::Ground;
    switch (c) {
    case U'[':
        m_state = State::Csi;
        m_params.clear();
        break;
    case U']':
        m_state = State::Osc;
        m_osc.clear();
        m_stringEsc = false;
        break;
    case U'P': case U'_': case U'^': case U'X':
        m_state = State::String;
        m_stringEsc = false;
        break;
    case U'(': case U')': case U'*': case U'+': case U'#': case U'%':
        m_state = State::Charset;
        m_charsetTarget = c;
        break;
    case U'7': saveCursor(); break;
    case U'8': restoreCursor(); break;
    case U'D': lineFeed(); break;
    case U'E': m_x = 0; lineFeed(); break;
    case U'M': reverseLineFeed(); break;
    case U'c': reset(); break;
    default:
        break; // keypad modes and unsupported sequences
    }
}

void VtScreen::csi(char32_t final)
{
    QString body = m_params;
    QChar prefix;
    if (!body.isEmpty() && QStringLiteral("?>=<").contains(body.at(0))) {
        prefix = body.at(0);
        body.remove(0, 1);
    }
    // Intermediate bytes (space, !, $, ...) select sequences that are not implemented here
    QChar intermediate;
    if (!body.isEmpty() && body.back().unicode() < 0x30) {
        intermediate = body.back();
        body.chop(1);
    }
    if (final == U'm') {
        if (!prefix.isNull())
            return;
        QList<int> p;
        const QStringList groups = body.split(QLatin1Char(';'));
        for (const QString &group : groups) {
            QStringList sub = group.split(QLatin1Char(':'));
            // 38:2::r:g:b carries an (empty) colour space id
            if (sub.size() >= 6 && sub.at(1) == QLatin1String("2"))
                sub.removeAt(2);
            for (const QString &s : std::as_const(sub))
                p << s.toInt();
        }
        sgr(p);
        return;
    }

    QList<int> p;
    const QStringList parts = body.split(QLatin1Char(';'));
    for (const QString &s : parts)
        p << qBound(0, s.toInt(), 9999);
    auto arg = [&p](int i, int fallback) { return (i < p.size() && p.at(i) > 0) ? p.at(i) : fallback; };

    if (prefix == QLatin1Char('?')) {
        if (final == U'h' || final == U'l') {
            for (int mode : std::as_const(p))
                setMode(mode, final == U'h');
        }
        return;
    }
    if (!prefix.isNull()) {
        if (prefix == QLatin1Char('>') && final == U'c')
            m_reply += "\x1b[>0;10;1c";
        return;
    }
    if (!intermediate.isNull())
        return;

    const int originTop = m_origin ? m_top : 0;
    const int originBottom = m_origin ? m_bottom : m_rows - 1;
    switch (final) {
    case U'A': moveTo(m_x, qMax(m_y >= m_top ? m_top : 0, m_y - arg(0, 1))); break;
    case U'B': case U'e': moveTo(m_x, qMin(m_y <= m_bottom ? m_bottom : m_rows - 1, m_y + arg(0, 1))); break;
    case U'C': case U'a': moveTo(m_x + arg(0, 1), m_y); break;
    case U'D': moveTo(m_x - arg(0, 1), m_y); break;
    case U'E': moveTo(0, m_y + arg(0, 1)); break;
    case U'F': moveTo(0, m_y - arg(0, 1)); break;
    case U'G': case U'`': moveTo(arg(0, 1) - 1, m_y); break;
    case U'd': moveTo(m_x, qMin(originBottom, originTop + arg(0, 1) - 1)); break;
    case U'H': case U'f': moveTo(arg(1, 1) - 1, qMin(originBottom, originTop + arg(0, 1) - 1)); break;
    case U'J': {
        const int mode = p.value(0);
        if (mode == 0) {
            eraseInRow(m_y, m_x, m_cols);
            for (int y = m_y + 1; y < m_rows; ++y)
                eraseInRow(y, 0, m_cols);
        } else if (mode == 1) {
            for (int y = 0; y < m_y; ++y)
                eraseInRow(y, 0, m_cols);
            eraseInRow(m_y, 0, m_x + 1);
        } else if (mode == 2) {
            for (int y = 0; y < m_rows; ++y)
                eraseInRow(y, 0, m_cols);
        } else if (mode == 3) {
            m_scrollback.clear();
        }
        break;
    }
    case U'K': {
        const int mode = p.value(0);
        eraseInRow(m_y, mode == 0 ? m_x : 0, mode == 1 ? m_x + 1 : m_cols);
        break;
    }
    case U'X': eraseInRow(m_y, m_x, m_x + arg(0, 1)); break;
    case U'P': {
        VtLine &cells = m_screen[m_y].cells;
        const int n = qMin(arg(0, 1), m_cols - m_x);
        cells.remove(m_x, n);
        cells.insert(cells.size(), n, blankCell());
        repairWide(cells);
        m_pendingWrap = false;
        break;
    }
    case U'@': {
        VtLine &cells = m_screen[m_y].cells;
        const int n = qMin(arg(0, 1), m_cols - m_x);
        cells.insert(m_x, n, blankCell());
        cells.resize(m_cols);
        repairWide(cells);
        m_pendingWrap = false;
        break;
    }
    case U'L':
    case U'M': {
        if (m_y < m_top || m_y > m_bottom)
            break;
        const int top = m_top;
        m_top = m_y; // inserting/deleting lines scrolls the region below the cursor
        const bool alt = m_alt;
        m_alt = true; // deleted lines never enter the scrollback
        final == U'L' ? scrollDown(arg(0, 1)) : scrollUp(arg(0, 1));
        m_alt = alt;
        m_top = top;
        m_x = 0;
        break;
    }
    case U'S': scrollUp(arg(0, 1)); break;
    case U'T': scrollDown(arg(0, 1)); break;
    case U'b':
        for (int i = 0, n = qMin(arg(0, 1), m_cols * m_rows); i < n; ++i)
            put(m_last);
        break;
    case U'r': {
        const int top = arg(0, 1) - 1;
        const int bottom = qMin(arg(1, m_rows), m_rows) - 1;
        if (top < bottom) {
            m_top = top;
            m_bottom = bottom;
            moveTo(0, m_origin ? m_top : 0);
        }
        break;
    }
    case U's': saveCursor(); break;
    case U'u': restoreCursor(); break;
    case U'h': case U'l':
        if (p.value(0) == 4)
            m_insert = (final == U'h');
        break;
    case U'n':
        if (p.value(0) == 5)
            m_reply += "\x1b[0n";
        else if (p.value(0) == 6)
            m_reply += "\x1b[" + QByteArray::number(m_y - originTop + 1) + ';' + QByteArray::number(m_x + 1) + 'R';
        break;
    case U'c':
        m_reply += "\x1b[?62;22c"; // VT220 with ANSI colour
        break;
    default:
        break;
    }
}

void VtScreen::sgr(const QList<int> &p)
{
    for (int i = 0; i < p.size(); ++i) {
        const int n = p.at(i);
        if (n == 0) {
            m_pen = VtCell();
        } else if (n == 1) {
            m_pen.attrs |= VtCell::Bold;
        } else if (n == 2) {
            m_pen.attrs |= VtCell::Dim;
        } else if (n == 3) {
            m_pen.attrs |= VtCell::Italic;
        } else if (n == 4) {
            m_pen.attrs |= VtCell::Underline;
        } else if (n == 7) {
            m_pen.attrs |= VtCell::Inverse;
        } else if (n == 9) {
            m_pen.attrs |= VtCell::Strike;
        } else if (n == 22) {
            m_pen.attrs &= ~(VtCell::Bold | VtCell::Dim);
        } else if (n == 23) {
            m_pen.attrs &= ~VtCell::Italic;
        } else if (n == 24) {
            m_pen.attrs &= ~VtCell::Underline;
        } else if (n == 27) {
            m_pen.attrs &= ~VtCell::Inverse;
        } else if (n == 29) {
            m_pen.attrs &= ~VtCell::Strike;
        } else if (n >= 30 && n <= 37) {
            m_pen.fg = VtCell::kIndexed | quint32(n - 30);
        } else if (n == 39) {
            m_pen.fg = 0;
        } else if (n >= 40 && n <= 47) {
            m_pen.bg = VtCell::kIndexed | quint32(n - 40);
        } else if (n == 49) {
            m_pen.bg = 0;
        } else if (n >= 90 && n <= 97) {
            m_pen.fg = VtCell::kIndexed | quint32(n - 90 + 8);
        } else if (n >= 100 && n <= 107) {
            m_pen.bg = VtCell::kIndexed | quint32(n - 100 + 8);
        } else if (n == 38 || n == 48) {
            quint32 colour = 0;
            if (i + 2 < p.size() && p.at(i + 1) == 5) {
                colour = VtCell::kIndexed | quint32(p.at(i + 2) & 0xFF);
                i += 2;
            } else if (i + 4 < p.size() && p.at(i + 1) == 2) {
                colour = VtCell::kRgb | (quint32(p.at(i + 2) & 0xFF) << 16)
                         | (quint32(p.at(i + 3) & 0xFF) << 8) | quint32(p.at(i + 4) & 0xFF);
                i += 4;
            } else {
                return;
            }
            (n == 38 ? m_pen.fg : m_pen.bg) = colour;
        }
    }
}

void VtScreen::setMode(int mode, bool on)
{
    switch (mode) {
    case 1: m_appCursor = on; break;
    case 6: m_origin = on; moveTo(0, on ? m_top : 0); break;
    case 7: m_autoWrap = on; break;
    case 25: m_cursorVisible = on; break;
    case 47:
    case 1047: switchScreen(on); break;
    case 1048: on ? saveCursor() : restoreCursor(); break;
    case 1049:
        if (on && !m_alt) {
            switchScreen(true);
        } else if (!on && m_alt) {
            switchScreen(false);
            applyCursor(m_primaryCursor); // a DECSC inside the program does not move this one
        }
        break;
    case 2004: m_bracketedPaste = on; break;
    default: break;
    }
}

void VtScreen::switchScreen(bool alt)
{
    if (alt == m_alt)
        return;
    if (alt) {
        m_primaryCursor = currentCursor();
        m_primary = m_screen;
        m_screen = QVector<Row>(m_rows, blankRow());
    } else {
        m_screen = m_primary;
        m_primary.clear();
    }
    m_alt = alt;
    m_top = 0;
    m_bottom = m_rows - 1;
    m_pendingWrap = false;
}

VtScreen::Cursor VtScreen::currentCursor() const
{
    return {m_x, m_y, m_pen, m_origin, m_graphics};
}

void VtScreen::applyCursor(const Cursor &c)
{
    m_pen = c.pen;
    m_origin = c.origin;
    m_graphics = c.graphics;
    moveTo(c.x, c.y);
}

void VtScreen::saveCursor()
{
    m_saved = currentCursor();
}

void VtScreen::restoreCursor()
{
    applyCursor(m_saved);
}

void VtScreen::moveTo(int x, int y)
{
    m_x = qBound(0, x, m_cols - 1);
    m_y = qBound(0, y, m_rows - 1);
    m_pendingWrap = false;
}

void VtScreen::put(char32_t c)
{
    const int width = cellWidth(c);
    if (width == 0)
        return; // combining marks are not stored
    if (m_pendingWrap || (width == 2 && m_x == m_cols - 1 && m_autoWrap)) {
        m_screen[m_y].wrapped = true;
        m_x = 0;
        m_pendingWrap = false;
        lineFeed();
    }
    VtLine &cells = m_screen[m_y].cells;
    if (m_insert) {
        cells.insert(m_x, width, blankCell());
        cells.resize(m_cols);
        repairWide(cells);
    }
    // Overwriting half of a wide character blanks the other half
    if ((cells[m_x].attrs & VtCell::WideTail) && m_x > 0)
        cells[m_x - 1].ch = U' ';
    const int end = m_x + width;
    if (end < m_cols && (cells[end].attrs & VtCell::WideTail)) {
        cells[end].ch = U' ';
        cells[end].attrs &= ~VtCell::WideTail;
    }
    VtCell cell = m_pen;
    cell.ch = c;
    cells[m_x] = cell;
    if (width == 2 && m_x + 1 < m_cols) {
        cell.ch = U' ';
        cell.attrs |= VtCell::WideTail;
        cells[m_x + 1] = cell;
    }
    m_last = c;
    if (m_x + width >= m_cols) {
        m_x = m_cols - 1;
        m_pendingWrap = m_autoWrap;
    } else {
        m_x += width;
    }
}

void VtScreen::lineFeed()
{
    m_pendingWrap = false;
    if (m_y == m_bottom)
        scrollUp(1);
    else if (m_y < m_rows - 1)
        ++m_y;
}

void VtScreen::reverseLineFeed()
{
    m_pendingWrap = false;
    if (m_y == m_top)
        scrollDown(1);
    else if (m_y > 0)
        --m_y;
}

void VtScreen::scrollUp(int count)
{
    count = qMin(count, m_bottom - m_top + 1);
    for (int i = 0; i < count; ++i) {
        if (!m_alt && m_top == 0) {
            m_scrollback.push_back(m_screen.at(0));
            trimScrollback();
        }
        m_screen.removeAt(m_top);
        m_screen.insert(m_bottom, blankRow());
    }
}

void VtScreen::scrollDown(int count)
{
    count = qMin(count, m_bottom - m_top + 1);
    for (int i = 0; i < count; ++i) {
        m_screen.removeAt(m_bottom);
        m_screen.insert(m_top, blankRow());
    }
}

void VtScreen::eraseInRow(int y, int from, int to)
{
    VtLine &cells = m_screen[y].cells;
    from = qBound(0, from, m_cols);
    to = qBound(from, to, m_cols);
    std::fill(cells.begin() + from, cells.begin() + to, blankCell());
    repairWide(cells);
    if (to == m_cols)
        m_screen[y].wrapped = false;
    m_pendingWrap = false;
}

void VtScreen::trimScrollback()
{
    while (int(m_scrollback.size()) > kScrollbackLimit) {
        m_scrollback.pop_front();
        ++m_dropped;
    }
}

// A wide character is two cells: an edit that hit only one of them blanks the other too
void VtScreen::repairWide(VtLine &cells) const
{
    for (int i = 0; i < cells.size(); ++i) {
        VtCell &cell = cells[i];
        const bool tail = cell.attrs & VtCell::WideTail;
        const bool orphanTail = tail && (i == 0 || cellWidth(cells.at(i - 1).ch) != 2);
        const bool orphanHead = !tail && cellWidth(cell.ch) == 2
                                && (i + 1 >= cells.size() || !(cells.at(i + 1).attrs & VtCell::WideTail));
        if (orphanTail || orphanHead) {
            cell.ch = U' ';
            cell.attrs &= ~VtCell::WideTail;
        }
    }
}

void VtScreen::resize(int columns, int rows)
{
    columns = qMax(2, columns);
    rows = qMax(1, rows);
    if (columns == m_cols && rows == m_rows)
        return;

    auto fit = [this, columns, rows](QVector<Row> &screen, int *cursorRow, bool keepHistory) {
        // Shrinking: drop blank rows below the cursor first, then scroll the top away
        while (screen.size() > rows) {
            if (cursorRow && *cursorRow >= screen.size() - 1) {
                if (keepHistory)
                    m_scrollback.push_back(screen.first());
                screen.removeFirst();
                --*cursorRow;
            } else {
                screen.removeLast();
            }
        }
        // Growing: bring history back before adding blank rows
        while (screen.size() < rows) {
            if (keepHistory && cursorRow && !m_scrollback.empty()) {
                screen.prepend(m_scrollback.back());
                m_scrollback.pop_back();
                ++*cursorRow;
            } else {
                screen.append(Row());
            }
        }
        for (Row &r : screen)
            r.cells.resize(columns);
    };

    int y = m_y;
    if (m_alt) {
        fit(m_primary, &m_primaryCursor.y, true);
        fit(m_screen, &y, false);
    } else {
        fit(m_screen, &y, true);
    }
    trimScrollback();
    for (Row &r : m_screen)
        repairWide(r.cells);
    for (Row &r : m_primary)
        repairWide(r.cells);
    m_cols = columns;
    m_rows = rows;
    m_top = 0;
    m_bottom = rows - 1;
    moveTo(m_x, y);
}

// Native POSIX PTY + VT/ANSI Qt Quick terminal renderer implementation.
// The VT model itself is finn::term::VtScreen (src/common/terminal_vt.hpp).

#include "terminal_view.hpp"
#include <QQuickWindow>
#include <ui/qml/finn_qml_types.hpp>
#include <FinnSDK/FinnSDK.hpp>

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QQuickWindow>
#include <QProcess>
#include <QSettings>
#include <QWheelEvent>
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif

namespace finn::apps {

namespace {

// Curated terminal palettes, matched to the finn-fetch themes so the shell,
// the fetch and the apps read as one system. Each entry: 8 normal + 8 bright
// ANSI colours and the default foreground.
struct TerminalScheme {
    const char* name;
    QColor bg;                 // answered on OSC 11 so programs can match
    bool light;                // light schemes paint their own bright canvas
    std::array<QColor, 8> normal;
    std::array<QColor, 8> bright;
    QColor fg;
};

// Curated themes: FinnOS's own default plus the community favourites people
// actually search for (Dracula, Nord, Gruvbox, Tokyo Night, Solarized Light)
// and a green phosphor Hacker scheme.
const TerminalScheme kSchemes[] = {
    {
        "FinnOS",
        QColor(0x0B, 0x0D, 0x12),
        false,
        {QColor(0x14, 0x1A, 0x24), QColor(0xE0, 0x52, 0x63), QColor(0x2E, 0xB8, 0x72),
         QColor(0xE5, 0xA9, 0x3C), QColor(0x3B, 0x82, 0xF6), QColor(0xA8, 0x55, 0xF7),
         QColor(0x14, 0xB8, 0xA6), QColor(0xD4, 0xD8, 0xE2)},
        {QColor(0x6B, 0x72, 0x80), QColor(0xF8, 0x71, 0x71), QColor(0x4A, 0xDE, 0x80),
         QColor(0xFA, 0xCC, 0x15), QColor(0x60, 0xA5, 0xFA), QColor(0xC0, 0x84, 0xFC),
         QColor(0x2D, 0xD4, 0xBF), QColor(0xFF, 0xFF, 0xFF)},
        QColor(0xEA, 0xF1, 0xF9),
    },
    {
        "Dracula",
        QColor(0x28, 0x2A, 0x36),
        false,
        {QColor(0x21, 0x22, 0x2C), QColor(0xFF, 0x55, 0x55), QColor(0x50, 0xFA, 0x7B),
         QColor(0xF1, 0xFA, 0x8C), QColor(0xBD, 0x93, 0xF9), QColor(0xFF, 0x79, 0xC6),
         QColor(0x8B, 0xE9, 0xFD), QColor(0xF8, 0xF8, 0xF2)},
        {QColor(0x62, 0x72, 0xA4), QColor(0xFF, 0x6E, 0x6E), QColor(0x69, 0xFF, 0x94),
         QColor(0xFF, 0xFF, 0xA5), QColor(0xD6, 0xAC, 0xFF), QColor(0xFF, 0x92, 0xDF),
         QColor(0xA4, 0xFF, 0xFF), QColor(0xFF, 0xFF, 0xFF)},
        QColor(0xF8, 0xF8, 0xF2),
    },
    {
        "Nord",
        QColor(0x2E, 0x34, 0x40),
        false,
        {QColor(0x3B, 0x42, 0x52), QColor(0xBF, 0x61, 0x6A), QColor(0xA3, 0xBE, 0x8C),
         QColor(0xEB, 0xCB, 0x8B), QColor(0x81, 0xA1, 0xC1), QColor(0xB4, 0x8E, 0xAD),
         QColor(0x88, 0xC0, 0xD0), QColor(0xE5, 0xE9, 0xF0)},
        {QColor(0x4C, 0x56, 0x6A), QColor(0xBF, 0x61, 0x6A), QColor(0xA3, 0xBE, 0x8C),
         QColor(0xEB, 0xCB, 0x8B), QColor(0x81, 0xA1, 0xC1), QColor(0xB4, 0x8E, 0xAD),
         QColor(0x8F, 0xBC, 0xBB), QColor(0xEC, 0xEF, 0xF4)},
        QColor(0xEC, 0xEF, 0xF4),
    },
    {
        "Gruvbox Dark",
        QColor(0x28, 0x28, 0x28),
        false,
        {QColor(0x3C, 0x38, 0x36), QColor(0xCC, 0x24, 0x1D), QColor(0x98, 0x97, 0x1A),
         QColor(0xD7, 0x99, 0x21), QColor(0x45, 0x85, 0x88), QColor(0xB1, 0x62, 0x86),
         QColor(0x68, 0x9D, 0x6A), QColor(0xA8, 0x99, 0x84)},
        {QColor(0x92, 0x83, 0x74), QColor(0xFB, 0x49, 0x34), QColor(0xB8, 0xBB, 0x26),
         QColor(0xFA, 0xBD, 0x2F), QColor(0x83, 0xA5, 0x98), QColor(0xD3, 0x86, 0x9B),
         QColor(0x8E, 0xC0, 0x7C), QColor(0xEB, 0xDB, 0xB2)},
        QColor(0xEB, 0xDB, 0xB2),
    },
    {
        "Tokyo Night",
        QColor(0x1A, 0x1B, 0x26),
        false,
        {QColor(0x15, 0x16, 0x1E), QColor(0xF7, 0x76, 0x8E), QColor(0x9E, 0xCE, 0x6A),
         QColor(0xE0, 0xAF, 0x68), QColor(0x7A, 0xA2, 0xF7), QColor(0xBB, 0x9A, 0xF7),
         QColor(0x7D, 0xCF, 0xFF), QColor(0xA9, 0xB1, 0xD6)},
        {QColor(0x41, 0x48, 0x68), QColor(0xFF, 0x7A, 0x93), QColor(0xB9, 0xF2, 0x7C),
         QColor(0xFF, 0x9E, 0x64), QColor(0x7D, 0xA6, 0xFF), QColor(0xBB, 0x9A, 0xF7),
         QColor(0x0D, 0xB9, 0xBD), QColor(0xC0, 0xCA, 0xF5)},
        QColor(0xC0, 0xCA, 0xF5),
    },
    {
        "Solarized Light",
        QColor(0xFD, 0xF6, 0xE3),
        true,
        {QColor(0xEE, 0xE8, 0xD5), QColor(0xDC, 0x32, 0x2F), QColor(0x85, 0x99, 0x00),
         QColor(0xB5, 0x89, 0x00), QColor(0x26, 0x8B, 0xD2), QColor(0xD3, 0x36, 0x82),
         QColor(0x2A, 0xA1, 0x98), QColor(0x83, 0x94, 0x96)},
        {QColor(0x07, 0x36, 0x42), QColor(0xCB, 0x4B, 0x16), QColor(0x58, 0x6E, 0x75),
         QColor(0x65, 0x7B, 0x83), QColor(0x93, 0xA1, 0xA1), QColor(0x6C, 0x71, 0xC4),
         QColor(0x93, 0xA1, 0xA1), QColor(0xFD, 0xF6, 0xE3)},
        QColor(0x58, 0x6E, 0x75),
    },
    {
        "Hacker",
        QColor(0x05, 0x08, 0x05),
        false,
        {QColor(0x0B, 0x1F, 0x0B), QColor(0x66, 0xFF, 0x66), QColor(0x33, 0xCC, 0x52),
         QColor(0xAA, 0xFF, 0xAA), QColor(0x22, 0xBB, 0x44), QColor(0x55, 0xDD, 0x88),
         QColor(0x99, 0xFF, 0x99), QColor(0xCC, 0xFF, 0xCC)},
        {QColor(0x1A, 0x3A, 0x1A), QColor(0x99, 0xFF, 0x99), QColor(0x66, 0xFF, 0x99),
         QColor(0xDD, 0xFF, 0xDD), QColor(0x44, 0xDD, 0x66), QColor(0x88, 0xFF, 0xAA),
         QColor(0xBB, 0xFF, 0xBB), QColor(0xFF, 0xFF, 0xFF)},
        QColor(0x33, 0xFF, 0x66),
    },
};

constexpr int kSchemeCount = static_cast<int>(std::size(kSchemes));

// Runtime scheme list: the built-ins above plus user themes from
// ~/.config/finn/terminal-themes/*.conf (shared with finn-fetch).
struct SchemeEntry {
    QString name;
    QColor bg;
    bool light = false;
    std::array<QColor, 8> normal;
    std::array<QColor, 8> bright;
    QColor fg;
};
static QVector<SchemeEntry> gSchemes;

static bool parseHexColor(const QString& hex, QColor& out) {
    QString h = hex.trimmed();
    if (h.startsWith(QLatin1Char('#'))) h.remove(0, 1);
    if (h.size() != 6) return false;
    bool ok = false;
    const int v = h.toInt(&ok, 16);
    if (!ok) return false;
    out = QColor((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
    return true;
}

static void loadCustomSchemes(QVector<SchemeEntry>& out) {
    const QString dirPath = QDir::homePath() + QStringLiteral("/.config/finn/terminal-themes");
    QDir dir(dirPath);
    if (!dir.exists()) return;
    const auto files = dir.entryList({QStringLiteral("*.conf")}, QDir::Files, QDir::Name);
    for (const QString& file : files) {
        QFile f(dir.filePath(file));
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        QString name;
        QColor bg, fg;
        QList<QColor> normal, bright;
        QTextStream in(&f);
        while (!in.atEnd()) {
            const QString line = in.readLine().trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0) continue;
            const QString key = line.left(eq).trimmed();
            const QString val = line.mid(eq + 1).trimmed();
            if (key == QLatin1String("name")) name = val;
            else if (key == QLatin1String("bg")) parseHexColor(val, bg);
            else if (key == QLatin1String("fg")) parseHexColor(val, fg);
            else if (key == QLatin1String("normal") || key == QLatin1String("bright")) {
                QList<QColor>& list = (key == QLatin1String("normal")) ? normal : bright;
                for (const QString& part : val.split(QLatin1Char(','))) {
                    QColor c;
                    if (parseHexColor(part, c)) list.append(c);
                }
            }
        }
        if (name.isEmpty() || normal.size() != 8 || bright.size() != 8
            || !bg.isValid() || !fg.isValid()) continue;
        SchemeEntry e;
        e.name = name;
        e.bg = bg;
        e.fg = fg;
        for (int i = 0; i < 8; ++i) { e.normal[i] = normal[i]; e.bright[i] = bright[i]; }
        e.light = (0.2126 * bg.red() + 0.7152 * bg.green() + 0.0722 * bg.blue()) > 140.0;
        // Kein Duplikat-Name: benutzerdefinierte Themes überschreibenBuilt-ins gleichen Namens.
        bool replaced = false;
        for (auto& existing : out) {
            if (existing.name == name) { existing = e; replaced = true; break; }
        }
        if (!replaced) out.append(e);
    }
}

static void ensureSchemes() {
    if (!gSchemes.isEmpty()) return;
    gSchemes.reserve(kSchemeCount + 4);
    for (const auto& sc : kSchemes) {
        SchemeEntry e;
        e.name = QString::fromLatin1(sc.name);
        e.bg = sc.bg;
        e.light = sc.light;
        e.normal = sc.normal;
        e.bright = sc.bright;
        e.fg = sc.fg;
        gSchemes.append(e);
    }
    loadCustomSchemes(gSchemes);
}

static int schemeCount() {
    ensureSchemes();
    return gSchemes.size();
}

// Convert a Unicode code point from the VT model into a QString of one
// cluster (surrogate pair for astral planes).
QString cpToQString(std::uint32_t cp) {
    if (cp <= 0xFFFF) return QString(static_cast<ushort>(cp));
    char32_t c = cp;
    return QString::fromUcs4(&c, 1);
}

struct KeySeq {
    const char* plain;
    const char* app;      // application cursor keys (DECCKM): SS3 form
};

const KeySeq kArrowUp{"\x1b[A", "\x1bOA"};
const KeySeq kArrowDown{"\x1b[B", "\x1bOB"};
const KeySeq kArrowRight{"\x1b[C", "\x1bOC"};
const KeySeq kArrowLeft{"\x1b[D", "\x1bOD"};
const KeySeq kHome{"\x1b[H", "\x1bOH"};
const KeySeq kEnd{"\x1b[F", "\x1bOF"};

// xterm modifier parameter: 1+shift(1)+alt(2)+ctrl(4).
int modifierCode(Qt::KeyboardModifiers mods) {
    int m = 1;
    if (mods & Qt::ShiftModifier) m += 1;
    if (mods & Qt::AltModifier) m += 2;
    if (mods & Qt::ControlModifier) m += 4;
    return m;
}

QByteArray modifiedCsi(char final_ch, Qt::KeyboardModifiers mods) {
    return QByteArray("\x1b[1;") + QByteArray::number(modifierCode(mods)) + final_ch;
}

}  // namespace

FinnTerminalView::FinnTerminalView(QQuickItem* parent)
    : QQuickPaintedItem(parent) {
    rain_timer_.setInterval(120);
    rain_timer_.start();  // ticket dauerhaft, entscheidet selbst ueber sideRainEffective()
    rain_timer_.callOnTimeout([this]() {
        if (sideRainEffective() && isVisible()) {
            ++rain_tick_;
            update();
        }
    });
    connect(this, &FinnTerminalView::paletteChanged,
            this, [this] { update(); });
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);
    setFocus(true);
    setActiveFocusOnTab(true);
    setCursor(Qt::IBeamCursor);

#ifdef __APPLE__
    font_ = QFont(QStringLiteral("Menlo"));
#else
    // JetBrains Mono is the design's terminal font; hosts without it get
    // DejaVu Sans Mono rather than Qt's generic monospace fallback, whose
    // half-block glyphs (▀ ▄ █) are inset and stripe block art.
    QFontDatabase db;
    if (db.hasFamily(QStringLiteral("JetBrains Mono"))) {
        font_ = QFont(QStringLiteral("JetBrains Mono"));
    } else if (db.hasFamily(QStringLiteral("DejaVu Sans Mono"))) {
        font_ = QFont(QStringLiteral("DejaVu Sans Mono"));
    } else {
        font_ = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    }
#endif
    font_.setStyleHint(QFont::Monospace);
    font_.setFixedPitch(true);
    font_.setPixelSize(font_size_);
    bold_font_ = font_;
    bold_font_.setBold(true);
    loadAppearance();  // may swap the family and the scheme
    updateMetrics();

    // The blink timer drives only the cursor block; content repaints come
    // from PTY reads.
    blink_timer_.setInterval(530);
    connect(&blink_timer_, &QTimer::timeout, this, [this] {
        if (cursor_blink_ && term_.cursor_visible() && isVisible()) {
            cursor_on_ = !cursor_on_;
            update();
        }
    });
    blink_timer_.start();
}

FinnTerminalView::~FinnTerminalView() {
    if (notifier_) {
        notifier_->setEnabled(false);
        delete notifier_;
        notifier_ = nullptr;
    }
    if (pty_fd_ >= 0) {
        ::close(pty_fd_);
        pty_fd_ = -1;
    }
    if (child_pid_ > 0) {
        ::kill(child_pid_, SIGHUP);
        ::waitpid(child_pid_, nullptr, WNOHANG);
        child_pid_ = -1;
    }
}

void FinnTerminalView::setFontSize(int px) {
    const int clamped = std::clamp(px, 10, 28);
    if (clamped == font_size_) return;
    font_size_ = clamped;
    font_.setPixelSize(font_size_);
    bold_font_ = font_;
    bold_font_.setBold(true);
    updateMetrics();
    const int nc = std::max(20, static_cast<int>((width() - 2 * padX()) / cell_w_));
    const int nr = std::max(6, static_cast<int>((height() - 2 * kPadY) / cell_h_));
    resizeGrid(nc, nr);
    saveAppearance();
    emit fontSizeChanged();
    update();
}

void FinnTerminalView::updateMetrics() {
    QFontMetrics fm(font_);
    cell_w_ = std::max(6, fm.horizontalAdvance(QLatin1Char('M')));
    // No extra leading: block-art rows (▀ ▄ █) must touch across lines or the
    // mark renders striped.
    cell_h_ = std::max(12, fm.height());
}

void FinnTerminalView::resizeGrid(int new_cols, int new_rows) {
    const int before_cols = cols_;
    const int before_rows = rows_;
    term_.resize(new_cols, new_rows);
    cols_ = term_.cols();
    rows_ = term_.rows();
    if (cols_ == before_cols && rows_ == before_rows) return;

    // Keep the user anchored to the live bottom on resize; a scrolled-back
    // view is clamped by the scrollback that still exists.
    scroll_offset_ = 0;
    if (searching_ && !search_query_.isEmpty()) rebuildSearch();

    if (pty_fd_ >= 0) {
        struct winsize ws {};
        ws.ws_col = static_cast<unsigned short>(cols_);
        ws.ws_row = static_cast<unsigned short>(rows_);
        ::ioctl(pty_fd_, TIOCSWINSZ, &ws);
        // TIOCSWINSZ signals SIGWINCH only to the foreground process group;
        // make sure our child is still in it after being stopped.
        if (child_pid_ > 0) ::kill(child_pid_, SIGWINCH);
    }
}

void FinnTerminalView::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.width() > 32 && newGeometry.height() > 32) {
        const int nc = std::max(20, static_cast<int>((newGeometry.width() - 2 * padX()) / cell_w_));
        const int nr = std::max(6, static_cast<int>((newGeometry.height() - 2 * kPadY) / cell_h_));
        resizeGrid(nc, nr);
        update();
    }
}

void FinnTerminalView::startShell(const QString& workdir) {
    if (pty_fd_ >= 0) return;

    struct winsize ws {};
    ws.ws_col = static_cast<unsigned short>(cols_);
    ws.ws_row = static_cast<unsigned short>(rows_);

    const QByteArray directory = QFile::encodeName(workdir.isEmpty() ? QDir::homePath() : workdir);
    int master_fd = -1;
    const pid_t pid = ::forkpty(&master_fd, nullptr, nullptr, &ws);
    if (pid < 0) {
        term_.feed("finn-terminal: failed to allocate PTY\r\n");
        update();
        return;
    }
    if (pid == 0) {
        ::setenv("TERM", "xterm-256color", 1);
        ::setenv("COLORTERM", "truecolor", 1);
        // Tell tools like finn-fetch which palette this terminal uses so
        // their output matches the scheme without extra configuration.
        const int s = std::clamp(scheme_, 0, schemeCount() - 1);
        ::setenv("FINN_TERM_THEME", gSchemes[s].name.toUtf8().constData(), 1);
        if (::chdir(directory.constData()) != 0) {
            ::perror("Terminal: cannot open working directory");
            ::_exit(1);
        }
        const char* sh = std::getenv("SHELL");
        if (!sh || !*sh) sh = "/bin/sh";
        ::execl(sh, sh, "-i", nullptr);
        ::_exit(127);
    }

    pty_fd_ = master_fd;
    child_pid_ = pid;
    const int flags = ::fcntl(pty_fd_, F_GETFL, 0);
    if (flags >= 0) ::fcntl(pty_fd_, F_SETFL, flags | O_NONBLOCK);

    notifier_ = new QSocketNotifier(pty_fd_, QSocketNotifier::Read, this);
    connect(notifier_, &QSocketNotifier::activated, this, &FinnTerminalView::readFromPty);

    const char* sh_env = std::getenv("SHELL");
    title_ = sh_env ? QString::fromLocal8Bit(sh_env).section(QLatin1Char('/'), -1) : QStringLiteral("sh");
    emit titleChanged();
    emit runningChanged();
}

void FinnTerminalView::readFromPty() {
    if (pty_fd_ < 0) return;
    char buf[8192];
    for (;;) {
        const ssize_t n = ::read(pty_fd_, buf, sizeof(buf));
        if (n > 0) {
            term_.feed(buf, static_cast<std::size_t>(n));
            afterFeed();
        } else if (n == 0) {
            notifier_->setEnabled(false);
            ::close(pty_fd_);
            pty_fd_ = -1;
            int status = 0;
            if (child_pid_ > 0) {
                ::waitpid(child_pid_, &status, WNOHANG);
                child_pid_ = -1;
            }
            emit runningChanged();
            emit shellExited(WIFEXITED(status) ? WEXITSTATUS(status) : 0);
            break;
        } else {
            if (errno == EINTR) continue;
            break;
        }
    }
    update();
}

void FinnTerminalView::afterFeed() {
    // Programs hide the cursor for progress bars (pacman); follow them
    // instead of blinking a phantom block over their redraws.
    cursor_on_ = true;
    // Answer OSC 10/11 default-colour queries so tools like finn-fetch can
    // anti-alias against the real terminal palette.
    // OSC 52: Base64-Payload dekodieren und in die System-Zwischenablage
    // schreiben (Kopieren über SSH-Sessions hinweg).
    if (std::string b64 = term_.take_clipboard_write(); !b64.empty()) {
        const QByteArray raw = QByteArray::fromBase64(QByteArray::fromStdString(b64));
        if (!raw.isEmpty()) {
            QClipboard* cb = QGuiApplication::clipboard();
            cb->setText(QString::fromUtf8(raw), QClipboard::Clipboard);
        }
    }
    // Kitty-Grafik: Abfragen beantworten, Platzierungen uebernehmen.
    if (int kid = 0; term_.take_kitty_ack(&kid)) {
        writePty(QByteArray("\x1b_Gi=") + QByteArray::number(kid) + ";OK\x1b\\");
    }
    if (term_.take_cellsize_query()) {
        const qreal dpr = window() ? window()->devicePixelRatio() : 1.0;
        const int chPx = std::max(1, static_cast<int>(std::lround(cell_h_ * dpr)));
        const int cwPx = std::max(1, static_cast<int>(std::lround(cell_w_ * dpr)));
        writePty(QByteArray("\x1b[6;") + QByteArray::number(chPx) + ";"
                 + QByteArray::number(cwPx) + "t");
    }
    {
        kitty_view_.clear();
        const auto& placements = term_.kitty_placements_;
        for (const auto& pl : placements) {
            const auto* data = term_.kittyImage(pl.id);
            if (!data || data->rgba.empty() || data->w <= 0 || data->h <= 0) continue;
            QImage img;
            const qint64 key = static_cast<qint64>(pl.id) * 1000003 + data->w * 4 + data->h;
            auto it = kitty_img_cache_.constFind(static_cast<int>(key & 0x7fffffff));
            if (it != kitty_img_cache_.constEnd() && it->size() == QSize(data->w, data->h)) {
                img = it.value();
            } else {
                img = QImage(data->rgba.data(), data->w, data->h,
                             static_cast<qsizetype>(data->w) * 4, QImage::Format_RGBA8888).copy();
                if (kitty_img_cache_.size() > 8) kitty_img_cache_.clear();
                kitty_img_cache_.insert(static_cast<int>(key & 0x7fffffff), img);
            }
            kitty_view_.append({img, pl.absRow, pl.col, pl.cols, pl.rows});
        }
    }
    if (const int q = term_.take_color_query(); q != 0) {
        const int s = std::clamp(scheme_, 0, schemeCount() - 1);
        const QColor c = (q == 10) ? gSchemes[s].fg : gSchemes[s].bg;
        auto hex = [](const QColor& col) {
            return QStringLiteral("rgb:%1%2/%3%4/%5%6")
                .arg(col.red() * 257, 4, 16, QLatin1Char('0'))
                .arg(col.green() * 257, 4, 16, QLatin1Char('0'))
                .arg(col.blue() * 257, 4, 16, QLatin1Char('0'));
        };
        const std::string resp = "\x1b]" + std::to_string(q) + ";"
                               + hex(c).toStdString() + "\x1b\\";
        writePty(QByteArray::fromStdString(resp));
    }
    const QString new_title = QString::fromStdString(term_.title());
    if (!new_title.isEmpty() && new_title != title_) {
        title_ = new_title;
        emit titleChanged();
    }
    if (searching_ && !search_query_.isEmpty()) rebuildSearch();
}

void FinnTerminalView::writePtyLocal(const QByteArray& bytes) {
    if (pty_fd_ >= 0 && !bytes.isEmpty()) {
        const char* data = bytes.constData();
        std::size_t left = static_cast<std::size_t>(bytes.size());
        while (left > 0) {
            const ssize_t n = ::write(pty_fd_, data, left);
            if (n < 0) {
                if (errno == EINTR) continue;
                break;
            }
            data += n;
            left -= static_cast<std::size_t>(n);
        }
    }
}

void FinnTerminalView::setSearchCaseSensitive(bool on) {
    if (on == search_case_sensitive_) return;
    search_case_sensitive_ = on;
    if (searching_) rebuildSearch();
    emit searchCaseSensitiveChanged();
}

void FinnTerminalView::setBroadcastPeer(QObject* peer) {
    auto* view = qobject_cast<FinnTerminalView*>(peer);
    if (view == broadcast_peer_.data()) return;
    broadcast_peer_ = view;
    emit broadcastPeerChanged();
}

void FinnTerminalView::writePty(const QByteArray& bytes) {
    // Broadcast: Getipptes zusätzlich in den Partner-Pane schreiben. Die
    // Antwort (Echo) jedes Panes bleibt individuell — nur die Eingabe ist
    // synchron. Absender-Loopbreak: der Peer leitet nicht zurück.
    if (broadcast_peer_ && broadcast_peer_.data() != this) {
        broadcast_peer_->writePtyLocal(bytes);
    }
    if (pty_fd_ >= 0 && !bytes.isEmpty()) {
        // A PTY write can accept fewer bytes than asked for. Dropping the rest
        // would silently lose keystrokes, so keep writing until it is all out;
        // EINTR is retried and a real error ends the loop.
        const char* data = bytes.constData();
        std::size_t left = static_cast<std::size_t>(bytes.size());
        while (left > 0) {
            const ssize_t n = ::write(pty_fd_, data, left);
            if (n < 0) {
                if (errno == EINTR) continue;
                break;
            }
            data += n;
            left -= static_cast<std::size_t>(n);
        }
    }
}

void FinnTerminalView::sendText(const QString& text) {
    writePty(text.toUtf8());
}

void FinnTerminalView::sendControl(const QString& key) {
    if (key == QLatin1String("esc")) writePty("\x1b");
    else if (key == QLatin1String("tab")) writePty("\t");
    else if (key == QLatin1String("ctrl_c")) writePty("\x03");
    else if (key == QLatin1String("ctrl_d")) writePty("\x04");
    else if (key == QLatin1String("ctrl_l")) writePty("\x0c");
    else if (key == QLatin1String("up")) writePty(term_.app_cursor_keys() ? kArrowUp.app : kArrowUp.plain);
    else if (key == QLatin1String("down")) writePty(term_.app_cursor_keys() ? kArrowDown.app : kArrowDown.plain);
    else if (key == QLatin1String("left")) writePty(term_.app_cursor_keys() ? kArrowLeft.app : kArrowLeft.plain);
    else if (key == QLatin1String("right")) writePty(term_.app_cursor_keys() ? kArrowRight.app : kArrowRight.plain);
}

void FinnTerminalView::clearScreen() {
    // Ctrl+Shift+K semantics: erase the screen, the scrollback and the title,
    // like a fresh terminal.
    term_.clear_screen();
    term_.clear_scrollback();
    scroll_offset_ = 0;
    emit scrollChanged();
    if (searching_) rebuildSearch();
    update();
}

// ---- scrollback search -----------------------------------------------------

void FinnTerminalView::rebuildSearch() {
    matches_.clear();
    match_idx_ = -1;
    if (search_query_.isEmpty()) {
        emit searchChanged();
        update();
        return;
    }
    const QString needle = search_case_sensitive_ ? search_query_ : search_query_.toLower();
    const auto sensitivity = search_case_sensitive_ ? Qt::CaseSensitive : Qt::CaseInsensitive;
    const int total = static_cast<int>(term_.scrollback_size()) + rows_;
    for (int vr = 0; vr < total; ++vr) {
        const auto* row = virtualRow(vr);
        if (!row) continue;
        QString line;
        line.reserve(static_cast<int>(row->size()));
        for (const auto& cell : *row) {
            line.append(cell.ch ? cpToQString(cell.ch) : QStringLiteral(" "));
        }
        int from = 0;
        for (;;) {
            const int hit = line.indexOf(needle, from, sensitivity);
            if (hit < 0) break;
            matches_.push_back({vr, hit, static_cast<int>(needle.size())});
            from = hit + 1;
        }
    }
    emit searchChanged();
    update();
}

void FinnTerminalView::beginSearch() {
    searching_ = true;
    rebuildSearch();
}

void FinnTerminalView::endSearch() {
    searching_ = false;
    search_query_.clear();
    matches_.clear();
    match_idx_ = -1;
    emit searchChanged();
    update();
}

void FinnTerminalView::setSearchQuery(const QString& query) {
    searching_ = true;
    search_query_ = query;
    rebuildSearch();
    if (!matches_.empty()) {
        match_idx_ = 0;  // erster Treffer — der Zähler beginnt bei 1/N
        scrollToMatch(match_idx_);
    }
}

void FinnTerminalView::searchNext() {
    if (matches_.empty()) return;
    match_idx_ = (match_idx_ + 1) % static_cast<int>(matches_.size());
    scrollToMatch(match_idx_);
    emit searchChanged();
    update();
}

void FinnTerminalView::searchPrev() {
    if (matches_.empty()) return;
    match_idx_ = (match_idx_ - 1 + static_cast<int>(matches_.size())) %
                 static_cast<int>(matches_.size());
    scrollToMatch(match_idx_);
    emit searchChanged();
    update();
}

void FinnTerminalView::scrollToMatch(int idx) {
    const int sb_size = static_cast<int>(term_.scrollback_size());
    const int vrow = matches_[static_cast<std::size_t>(idx)].vrow;
    const int offset = std::clamp(sb_size - vrow + rows_ / 2, 0, sb_size);
    if (offset != scroll_offset_) {
        scroll_offset_ = offset;
        emit scrollChanged();
    }
}

// ---- copy all & URLs -------------------------------------------------------

void FinnTerminalView::copyAll() {
    QString text;
    const int total = static_cast<int>(term_.scrollback_size()) + rows_;
    for (int vr = 0; vr < total; ++vr) {
        const auto* row = virtualRow(vr);
        if (!row) continue;
        QString line;
        for (const auto& cell : *row) {
            line.append(cell.ch ? cpToQString(cell.ch) : QStringLiteral(" "));
        }
        while (line.endsWith(QLatin1Char(' '))) line.chop(1);
        if (vr > 0) text.append(QLatin1Char('\n'));
        text.append(line);
    }
    if (QClipboard* cb = QGuiApplication::clipboard()) {
        cb->setText(text, QClipboard::Clipboard);
    }
}

QString FinnTerminalView::urlAtPoint(qreal x, qreal y) {
    int vr = 0, col = 0;
    cellAtPoint(QPointF(x, y), vr, col);
    const auto* row = virtualRow(vr);
    if (!row || col < 0 || col >= static_cast<int>(row->size())) return {};
    auto isUrlChar = [](std::uint32_t cp) {
        if (cp == 0 || cp > 0xFFFF) return false;
        const QChar ch(static_cast<char16_t>(cp));
        return !(ch.isSpace() || ch == QLatin1Char('"') || ch == QLatin1Char('\'') ||
                 ch == QLatin1Char('<') || ch == QLatin1Char('>') || ch == QLatin1Char('(') ||
                 ch == QLatin1Char(')') || ch == QLatin1Char('[') || ch == QLatin1Char(']'));
    };
    int c0 = col;
    int c1 = col;
    while (c0 > 0 && isUrlChar((*row)[static_cast<std::size_t>(c0 - 1)].ch)) --c0;
    while (c1 + 1 < static_cast<int>(row->size()) && isUrlChar((*row)[static_cast<std::size_t>(c1 + 1)].ch)) ++c1;
    QString token;
    for (int c = c0; c <= c1; ++c) {
        const std::uint32_t cp = (*row)[static_cast<std::size_t>(c)].ch;
        if (cp) token.append(cpToQString(cp));
    }
    if (token.startsWith(QLatin1String("http://")) || token.startsWith(QLatin1String("https://"))) {
        return token;
    }
    if (token.startsWith(QLatin1String("www.")) && token.contains(QLatin1Char('.'))) {
        return QStringLiteral("https://") + token;
    }
    return {};
}

void FinnTerminalView::openUrl(const QString& url) {
    if (url.isEmpty()) return;
    // The session broker's opener is the one launch path in FinnOS.
    QProcess::startDetached(QStringLiteral("finn-open"), {url});
}

void FinnTerminalView::keyPressEvent(QKeyEvent* event) {
    const int k = event->key();
    const auto mods = event->modifiers();
    const bool ctrl = mods & Qt::ControlModifier;
    const bool shift = mods & Qt::ShiftModifier;
    const bool alt = mods & Qt::AltModifier;

    // Konsole-style Ctrl+Shift+V paste & Ctrl+Shift+C copy
    if (ctrl && shift) {
        if (k == Qt::Key_V) {
            pasteClipboard();
            event->accept();
            return;
        }
        if (k == Qt::Key_C) {
            copySelection();
            event->accept();
            return;
        }
        if (k == Qt::Key_K) {  // clear screen + scrollback
            clearScreen();
            event->accept();
            return;
        }
    }
    // Ctrl+PageUp/PageDown switch tabs and must never reach the shell.
    if (ctrl && (k == Qt::Key_PageUp || k == Qt::Key_PageDown)) {
        event->ignore();  // handled by the window-level Shortcut
        return;
    }

    // Typing always returns the view to the live bottom.
    if (scroll_offset_ != 0) {
        scroll_offset_ = 0;
        emit scrollChanged();
    }

    // Smart Ctrl+C (Windows Terminal convention): with a selection it copies,
    // without one it still interrupts the running program.
    if ((mods & Qt::ControlModifier) && !(mods & Qt::ShiftModifier)) {
        if (k == Qt::Key_C) {
            if (hasSelection()) {
                copySelection();
            } else {
                writePty("\x03");
            }
            event->accept();
            return;
        }
        if (k == Qt::Key_V) {
            pasteClipboard();
            event->accept();
            return;
        }
    }

    const bool app_keys = term_.app_cursor_keys();

    switch (k) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
            writePty("\r");
            break;
        case Qt::Key_Backspace:
            // Ctrl+Backspace deletes the previous word in readline.
            if (alt || ctrl) writePty("\x17");
            else writePty("\x7f");
            break;
        case Qt::Key_Tab:
            if (shift) writePty("\x1b[Z");  // backtab: completion menu backwards
            else writePty("\t");
            break;
        case Qt::Key_Backtab:
            writePty("\x1b[Z");
            break;
        case Qt::Key_Escape:
            writePty("\x1b");
            break;
        case Qt::Key_Up:
            writePty(mods == Qt::NoModifier
                         ? QByteArray(app_keys ? kArrowUp.app : kArrowUp.plain)
                         : modifiedCsi('A', mods));
            break;
        case Qt::Key_Down:
            writePty(mods == Qt::NoModifier
                         ? QByteArray(app_keys ? kArrowDown.app : kArrowDown.plain)
                         : modifiedCsi('B', mods));
            break;
        case Qt::Key_Right:
            writePty(mods == Qt::NoModifier
                         ? QByteArray(app_keys ? kArrowRight.app : kArrowRight.plain)
                         : modifiedCsi('C', mods));
            break;
        case Qt::Key_Left:
            writePty(mods == Qt::NoModifier
                         ? QByteArray(app_keys ? kArrowLeft.app : kArrowLeft.plain)
                         : modifiedCsi('D', mods));
            break;
        case Qt::Key_Home:
            writePty((ctrl || shift) ? modifiedCsi('H', mods)
                                     : QByteArray(app_keys ? kHome.app : kHome.plain));
            break;
        case Qt::Key_End:
            writePty((ctrl || shift) ? modifiedCsi('F', mods)
                                     : QByteArray(app_keys ? kEnd.app : kEnd.plain));
            break;
        case Qt::Key_Insert:
            writePty("\x1b[2~");  // xterm: overwrite/insert toggle
            break;
        case Qt::Key_Delete:
            if (shift && ctrl) {
                // Ctrl+Shift+Del is a terminal chord, not shell input.
                clearScreen();
            } else if (shift || ctrl || alt) {
                writePty(modifiedCsi('3', mods).append('~'));
            } else {
                writePty("\x1b[3~");  // xterm delete-forward
            }
            break;
        case Qt::Key_PageUp:
        case Qt::Key_PageDown:
            // In the alternate screen (vim, less, htop) paging belongs to the
            // program; on the primary screen Shift+PageUp/Down (the xterm
            // convention) and plain PageUp/Down page our own scrollback.
            if (term_.alt_screen_active()) {
                writePty(k == Qt::Key_PageUp ? "\x1b[5~" : "\x1b[6~");
            } else if (k == Qt::Key_PageUp) {
                scrollPageUp();
            } else {
                scrollPageDown();
            }
            break;
        default: {
            if (alt && !event->text().isEmpty() && event->text().at(0).unicode() >= 0x20) {
                // Alt+key arrives at the shell as ESC prefixed input.
                writePty(QByteArray("\x1b") + event->text().toUtf8());
            } else if (!event->text().isEmpty()) {
                writePty(event->text().toUtf8());
            }
            break;
        }
    }
    event->accept();
}

void FinnTerminalView::focusInEvent(QFocusEvent* event) {
    QQuickPaintedItem::focusInEvent(event);
    cursor_on_ = true;
    update();
}

void FinnTerminalView::focusOutEvent(QFocusEvent* event) {
    QQuickPaintedItem::focusOutEvent(event);
    update();  // draw the unfocused hollow cursor
}

void FinnTerminalView::bumpScroll(int lines) {
    if (term_.alt_screen_active()) return;  // no scrollback in the alt screen
    const int max = static_cast<int>(term_.scrollback_size());
    const int next = std::clamp(scroll_offset_ + lines, 0, max);
    if (next != scroll_offset_) {
        // Smooth Scrolling: Ziel merken und sanft hin Gleiten (exponentiell,
        // ~90 ms). Suche/Sprung setzen weiter direkt (force=true).
        scroll_target_ = next;
        if (!scroll_anim_active_) {
            scroll_anim_active_ = true;
            scroll_from_ = scroll_offset_;
            scroll_anim_start_ = std::chrono::steady_clock::now();
        }
        if (!scroll_timer_) {
            scroll_timer_ = new QTimer(this);
            scroll_timer_->setInterval(16);
            connect(scroll_timer_, &QTimer::timeout, this, [this]() {
                const auto elapsed = std::chrono::duration<float>(
                    std::chrono::steady_clock::now() - scroll_anim_start_).count();
                const float t = std::clamp(elapsed / 0.09f, 0.0f, 1.0f);
                const float eased = 1.0f - (1.0f - t) * (1.0f - t);
                const int want = std::lround(scroll_from_
                    + (scroll_target_ - scroll_from_) * eased);
                if (want != scroll_offset_) {
                    scroll_offset_ = want;
                    emit scrollChanged();
                    update();
                }
                if (t >= 1.0f || scroll_offset_ == scroll_target_) {
                    scroll_offset_ = scroll_target_;
                    scroll_anim_active_ = false;
                    scroll_timer_->stop();
                    emit scrollChanged();
                    update();
                }
            });
        }
        scroll_timer_->start();
    }
}

void FinnTerminalView::scrollHome() { bumpScroll(static_cast<int>(term_.scrollback_size())); }
void FinnTerminalView::scrollEnd() { bumpScroll(-static_cast<int>(term_.scrollback_size())); }
void FinnTerminalView::scrollPageUp() { bumpScroll(std::max(1, rows_ - 1)); }
void FinnTerminalView::scrollPageDown() { bumpScroll(-std::max(1, rows_ - 1)); }

void FinnTerminalView::wheelEvent(QWheelEvent* event) {
    // Ctrl+wheel zooms the terminal font (Konsole/GNOME Terminal behaviour);
    // without Ctrl it scrolls.
    if (event->modifiers() & Qt::ControlModifier) {
        const int delta = event->angleDelta().y();
        if (delta != 0) {
            setFontSize(font_size_ + (delta > 0 ? 1 : -1));
        }
        event->accept();
        return;
    }
    // High-resolution trackpads send small pixel deltas; accumulate them and
    // scroll whole lines. Classic wheels send 120-unit angle steps.
    if (const QPoint pixel = event->pixelDelta(); !pixel.isNull() && pixel.y() != 0) {
        wheel_frac_ += pixel.y();
        const int lines = wheel_frac_ / std::max(1, cell_h_);
        if (lines != 0) {
            wheel_frac_ -= lines * std::max(1, cell_h_);
            bumpScroll(lines);
        }
    } else if (const QPoint angle = event->angleDelta(); angle.y() != 0) {
        // One line per 40 degrees: a 120 notch moves three lines.
        wheel_frac_ += angle.y();
        const int lines = wheel_frac_ / 40;
        if (lines != 0) {
            wheel_frac_ -= lines * 40;
            bumpScroll(lines);
        }
    }
    event->accept();
}

void FinnTerminalView::setColorScheme(int idx) {
    const int clamped = std::clamp(idx, 0, schemeCount() - 1);
    if (clamped == scheme_) return;
    scheme_ = clamped;
    saveAppearance();
    publishTheme();
    emit colorSchemeChanged();
    update();
}

void FinnTerminalView::setFontFamily(const QString& family) {
    if (family.isEmpty() || family == font_.family()) return;
    QFont f(family);
    f.setStyleHint(QFont::Monospace);
    f.setFixedPitch(true);
    f.setPixelSize(font_size_);
    font_ = f;
    bold_font_ = f;
    bold_font_.setBold(true);
    updateMetrics();
    const int nc = std::max(20, static_cast<int>((width() - 2 * padX()) / cell_w_));
    const int nr = std::max(6, static_cast<int>((height() - 2 * kPadY) / cell_h_));
    resizeGrid(nc, nr);
    saveAppearance();
    emit fontFamilyChanged();
    update();
}

QStringList FinnTerminalView::monospaceFonts() const {
    QStringList out;
    for (const QString& fam : QFontDatabase::families()) {
        if (fam.contains(QLatin1String("Emoji"), Qt::CaseInsensitive) ||
            fam.contains(QLatin1String("Symbols"), Qt::CaseInsensitive) ||
            fam.contains(QLatin1String("Icons"), Qt::CaseInsensitive)) continue;
        const int styles = QFontDatabase::styles(fam).size();
        if (styles == 0) continue;
        if (QFontDatabase::isFixedPitch(fam) || fam.contains(QLatin1String("Mono"), Qt::CaseInsensitive)) {
            out.append(fam);
        }
    }
    // Curated favourites first, everything else alphabetical. Only
    // free-licensed families (OFL/Vera) are named here; proprietary system
    // fonts (Menlo, Consolas) stay out on purpose.
    const QStringList preferred = {QStringLiteral("JetBrains Mono"), QStringLiteral("DejaVu Sans Mono"),
                                   QStringLiteral("Fira Code"), QStringLiteral("Noto Sans Mono"),
                                   QStringLiteral("Liberation Mono"), QStringLiteral("Cascadia Mono")};
    QStringList ordered;
    for (const QString& p : preferred) {
        if (out.removeOne(p)) ordered.append(p);
    }
    ordered.append(out);
    ordered.sort(Qt::CaseInsensitive);
    return ordered;
}

int FinnTerminalView::padX() const {
    // Bei aktivem Seitenregen reservieren wir links/rechts zwei Spalten,
    // in denen der Regen läuft, ohne Text zu überdecken.
    return sideRainEffective() ? kPadX + 2 * cell_w_ : kPadX;
}

bool FinnTerminalView::sideRainEffective() const {
    // Der Randregen ist ein Kennzeichen des Hacker-Themes — sonst nirgends.
    ensureSchemes();
    const SchemeEntry& e = gSchemes[std::clamp(scheme_, 0, static_cast<int>(gSchemes.size()) - 1)];
    return e.name.contains(QStringLiteral("Hacker"), Qt::CaseInsensitive);
}

void FinnTerminalView::setSideRain(bool on) {
    if (on == sideRain_) return;
    sideRain_ = on;
    QSettings settings(QSettings::UserScope, QStringLiteral("finn"), QStringLiteral("finn-terminal"));
    settings.setValue(QStringLiteral("sideRain"), on);
    settings.sync();
    resizeGrid(std::max(20, static_cast<int>((width() - 2 * padX()) / cell_w_)),
               std::max(6, static_cast<int>((height() - 2 * kPadY) / cell_h_)));
    emit sideRainChanged();
    update();
}

QVariantList FinnTerminalView::schemeColors(int idx) const {
    ensureSchemes();
    QVariantList out;
    const SchemeEntry& e = gSchemes[std::clamp(idx, 0, static_cast<int>(gSchemes.size()) - 1)];
    for (int i = 0; i < 8; ++i) out.append(e.normal[i]);
    return out;
}

QColor FinnTerminalView::schemeBackground(int idx) const {
    ensureSchemes();
    return gSchemes[std::clamp(idx, 0, static_cast<int>(gSchemes.size()) - 1)].bg;
}

static QString fetchConfPath() {
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty()) {
        base = QDir::homePath() + QStringLiteral("/.config");
    }
    return base + QStringLiteral("/finn/fetch.conf");
}

int FinnTerminalView::fetchRain() const {
    QSettings s(fetchConfPath(), QSettings::IniFormat);
    return std::clamp(s.value(QStringLiteral("rain"), 0).toInt(), 0, 2);
}

void FinnTerminalView::setFetchRain(int level) {
    QSettings s(fetchConfPath(), QSettings::IniFormat);
    s.setValue(QStringLiteral("rain"), std::clamp(level, 0, 2));
    s.sync();
}

bool FinnTerminalView::fetchBanner() const {
    QSettings s(fetchConfPath(), QSettings::IniFormat);
    return s.value(QStringLiteral("banner"), true).toBool();
}

void FinnTerminalView::setFetchBanner(bool on) {
    QSettings s(fetchConfPath(), QSettings::IniFormat);
    s.setValue(QStringLiteral("banner"), on);
    s.sync();
}

void FinnTerminalView::setScrollbackLimit(int rows) {
    const int clamped = std::clamp(rows, 500, 50000);
    if (clamped == static_cast<int>(term_.scrollback_limit)) return;
    term_.scrollback_limit = static_cast<std::size_t>(clamped);
    emit scrollbackLimitChanged();
}

QStringList FinnTerminalView::schemeNames() const {
    QStringList out;
    ensureSchemes();
    QStringList names;
    for (const auto& sc : gSchemes) names.append(sc.name);
    return names;
}

void FinnTerminalView::loadAppearance() {
    QSettings settings(QSettings::UserScope, QStringLiteral("finn"), QStringLiteral("finn-terminal"));
    const int saved = settings.value(QStringLiteral("colorScheme"), 0).toInt();
    scheme_ = std::clamp(saved, 0, schemeCount() - 1);
    font_size_ = std::clamp(settings.value(QStringLiteral("fontSize"), 13).toInt(), 10, 28);
    cursor_blink_ = settings.value(QStringLiteral("cursorBlink"), true).toBool();
    term_.scrollback_limit = static_cast<std::size_t>(
        std::clamp(settings.value(QStringLiteral("scrollbackLimit"), 5000).toInt(), 500, 50000));
    // sideRain ist kein Benutzer-Regler mehr (nur Hacker-Theme)
    copy_on_select_ = settings.value(QStringLiteral("copyOnSelect"), false).toBool();
    const QString fam = settings.value(QStringLiteral("fontFamily")).toString();
    if (!fam.isEmpty() && QFontDatabase::hasFamily(fam)) {
        QFont f(fam);
        f.setStyleHint(QFont::Monospace);
        f.setFixedPitch(true);
        f.setPixelSize(font_size_);
        font_ = f;
        bold_font_ = f;
        bold_font_.setBold(true);
    }
    publishTheme();
}

void FinnTerminalView::saveAppearance() const {
    QSettings settings(QSettings::UserScope, QStringLiteral("finn"), QStringLiteral("finn-terminal"));
    settings.setValue(QStringLiteral("colorScheme"), scheme_);
    settings.setValue(QStringLiteral("fontFamily"), font_.family());
    settings.setValue(QStringLiteral("fontSize"), font_size_);
    settings.setValue(QStringLiteral("cursorBlink"), cursor_blink_);
    settings.setValue(QStringLiteral("scrollbackLimit"), static_cast<int>(term_.scrollback_limit));
    settings.setValue(QStringLiteral("copyOnSelect"), copy_on_select_);
    settings.sync();
}

// Publish the active scheme name for live-following tools (finn-fetch polls
// this file; new shells additionally get FINN_TERM_THEME).
void FinnTerminalView::publishTheme() const {
    ensureSchemes();
    const QString name = gSchemes[std::clamp(scheme_, 0, static_cast<int>(gSchemes.size()) - 1)].name;
    QString path = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (path.isEmpty()) {
        path = QDir::homePath() + QStringLiteral("/.cache/finn");
        QDir().mkpath(path);
    } else {
        QDir().mkpath(path + QStringLiteral("/finn"));
        path += QStringLiteral("/finn");
    }
    path += QStringLiteral("/terminal-theme");
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(name.toUtf8());
        f.write("\n");
    }
}

void FinnTerminalView::reloadSchemes() {
    gSchemes.clear();
    ensureSchemes();
    scheme_ = std::clamp(scheme_, 0, static_cast<int>(gSchemes.size()) - 1);
    publishTheme();
    emit colorSchemeChanged();
    update();
}

void FinnTerminalView::setCursorBlink(bool on) {
    if (on == cursor_blink_) return;
    cursor_blink_ = on;
    cursor_on_ = true;
    update();
    saveAppearance();
    emit cursorBlinkChanged();
}

void FinnTerminalView::setCopyOnSelect(bool on) {
    if (on == copy_on_select_) return;
    copy_on_select_ = on;
    saveAppearance();
    emit copyOnSelectChanged();
}

bool FinnTerminalView::hasSelection() const {
    return sel_active_ && (sel_start_row_ != sel_end_row_ || sel_start_col_ != sel_end_col_);
}

void FinnTerminalView::cellAtPoint(const QPointF& pt, int& out_vrow, int& out_col) const {
    const int r = std::clamp(static_cast<int>((pt.y() - kPadY) / std::max(1, cell_h_)), 0, rows_ - 1);
    const int c = std::clamp(static_cast<int>((pt.x() - padX()) / std::max(1, cell_w_)), 0, cols_ - 1);
    const int sb_size = static_cast<int>(term_.scrollback_size());
    out_vrow = std::max(0, sb_size - scroll_offset_ + r);
    out_col = c;
}

void FinnTerminalView::normalizedSelection(int& r0, int& c0, int& r1, int& c1) const {
    if (sel_start_row_ < sel_end_row_ ||
        (sel_start_row_ == sel_end_row_ && sel_start_col_ <= sel_end_col_)) {
        r0 = sel_start_row_;
        c0 = sel_start_col_;
        r1 = sel_end_row_;
        c1 = sel_end_col_;
    } else {
        r0 = sel_end_row_;
        c0 = sel_end_col_;
        r1 = sel_start_row_;
        c1 = sel_start_col_;
    }
}

const std::vector<finn::term::Cell>* FinnTerminalView::virtualRow(int vrow) const {
    const int sb_size = static_cast<int>(term_.scrollback_size());
    if (vrow >= 0 && vrow < sb_size) {
        return &term_.scrollback_line(static_cast<std::size_t>(vrow));
    }
    const int g = vrow - sb_size;
    if (g >= 0 && g < rows_) {
        return &term_.row(g);
    }
    return nullptr;
}

QString FinnTerminalView::selectedText() const {
    if (!hasSelection()) return {};
    int r0 = 0, c0 = 0, r1 = 0, c1 = 0;
    normalizedSelection(r0, c0, r1, c1);
    QString out;
    for (int r = r0; r <= r1; ++r) {
        const auto* row = virtualRow(r);
        if (!row) continue;
        const int width = static_cast<int>(row->size());
        const int start_c = (r == r0) ? std::max(0, c0) : 0;
        const int end_c = (r == r1) ? std::min(width - 1, c1) : (width - 1);
        QString line;
        for (int c = start_c; c <= end_c; ++c) {
            const std::uint32_t ch = (*row)[static_cast<std::size_t>(c)].ch;
            line.append(ch ? cpToQString(ch) : QStringLiteral(" "));
        }
        while (line.endsWith(QLatin1Char(' '))) line.chop(1);
        if (r > r0) out.append(QLatin1Char('\n'));
        out.append(line);
    }
    return out;
}

void FinnTerminalView::copySelection() {
    QString text = selectedText();
    if (text.isEmpty()) {
        // No selection: copy the visible screen line by line (Konsole parity).
        for (int r = 0; r < rows_; ++r) {
            QString line;
            for (int c = 0; c < cols_; ++c) {
                const std::uint32_t ch = term_.at(r, c).ch;
                line.append(ch ? cpToQString(ch) : QStringLiteral(" "));
            }
            while (line.endsWith(QLatin1Char(' '))) line.chop(1);
            if (!line.isEmpty()) {
                if (!text.isEmpty()) text.append(QLatin1Char('\n'));
                text.append(line);
            }
        }
    }
    if (QClipboard* cb = QGuiApplication::clipboard()) {
        cb->setText(text);
    }
}

void FinnTerminalView::pasteClipboard() {
    if (QClipboard* cb = QGuiApplication::clipboard()) {
        const QString clip = cb->text();
        if (!clip.isEmpty()) {
            // Multi-line paste protection: shells without bracketed paste
            // execute every pasted line, so newlines in a hostile clipboard
            // can run commands. Hold the text back and ask first.
            if (clip.contains(QLatin1Char('\n'))) {
                pending_paste_ = clip;
                int nLines = 0;
                const QStringList clipRows = clip.split(QLatin1Char('\n'));
                for (const QString& row : clipRows) {
                    if (!row.trimmed().isEmpty()) ++nLines;
                }
                emit pasteMultilineRequested(nLines);
                return;
            }
            writePty(clip.toUtf8());
        }
    }
}

void FinnTerminalView::confirmPaste() {
    if (pending_paste_.isEmpty()) return;
    scroll_offset_ = 0;
    emit scrollChanged();
    const QString clip = pending_paste_;
    pending_paste_.clear();
    // Bracketed paste keeps multiline pastes from executing line by line in
    // shells that enable it (zsh, fish, bash 5.1+).
    if (term_.bracketed_paste()) {
        writePty("\x1b[200~" + clip.toUtf8() + "\x1b[201~");
    } else {
        writePty(clip.toUtf8());
    }
    forceActiveFocus();
}

void FinnTerminalView::cancelPaste() {
    pending_paste_.clear();
    forceActiveFocus();
}

void FinnTerminalView::selectAll() {
    sel_start_row_ = 0;
    sel_start_col_ = 0;
    sel_end_row_ = static_cast<int>(term_.scrollback_size()) + rows_ - 1;
    sel_end_col_ = std::max(0, cols_ - 1);
    sel_active_ = true;
    sel_dragging_ = false;
    emit selectionChanged();
    update();
}

void FinnTerminalView::clearSelection() {
    if (!sel_active_ && !sel_dragging_) return;
    sel_active_ = false;
    sel_dragging_ = false;
    emit selectionChanged();
    update();
}

void FinnTerminalView::mousePressEvent(QMouseEvent* event) {
    forceActiveFocus();
    if (event->button() == Qt::MiddleButton) {
        // Middle-click pastes the primary selection (X11/Wayland convention),
        // through the same multi-line guard as the clipboard paste.
        if (QClipboard* cb = QGuiApplication::clipboard()) {
            const QString sel = cb->text(QClipboard::Selection);
            if (!sel.isEmpty()) {
                if (sel.contains(QLatin1Char('\n'))) {
                    pending_paste_ = sel;
                    int nLines = 0;
                    const QStringList selRows = sel.split(QLatin1Char('\n'));
                    for (const QString& row : selRows) {
                        if (!row.trimmed().isEmpty()) ++nLines;
                    }
                    emit pasteMultilineRequested(nLines);
                } else {
                    scroll_offset_ = 0;
                    emit scrollChanged();
                    writePty(sel.toUtf8());
                }
            }
        }
        event->accept();
        return;
    }
    if (event->button() == Qt::RightButton) {
        emit contextMenuRequested(event->position().x(), event->position().y());
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ControlModifier)) {
        // Ctrl+click opens the link under the pointer, like everywhere else.
        const QString url = urlAtPoint(event->position().x(), event->position().y());
        if (!url.isEmpty()) {
            openUrl(url);
            event->accept();
            return;
        }
    }
    if (event->button() == Qt::LeftButton) {
        int vr = 0, vc = 0;
        cellAtPoint(event->position(), vr, vc);
        sel_start_row_ = vr;
        sel_start_col_ = vc;
        sel_end_row_ = vr;
        sel_end_col_ = vc;
        sel_active_ = true;
        sel_dragging_ = true;
        emit selectionChanged();
        update();
    }
    event->accept();
}

void FinnTerminalView::mouseMoveEvent(QMouseEvent* event) {
    if (sel_dragging_ && (event->buttons() & Qt::LeftButton)) {
        int vr = 0, vc = 0;
        cellAtPoint(event->position(), vr, vc);
        if (vr != sel_end_row_ || vc != sel_end_col_) {
            sel_end_row_ = vr;
            sel_end_col_ = vc;
            emit selectionChanged();
            update();
        }
    }
    event->accept();
}

void FinnTerminalView::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && sel_dragging_) {
        sel_dragging_ = false;
        if (sel_start_row_ == sel_end_row_ && sel_start_col_ == sel_end_col_) {
            sel_active_ = false;
        } else if (QClipboard* cb = QGuiApplication::clipboard()) {
            // Selecting fills the primary selection for middle-click paste;
            // with copy-on-select it also lands in the clipboard directly.
            const QString text = selectedText();
            cb->setText(text, QClipboard::Selection);
            if (copy_on_select_) cb->setText(text, QClipboard::Clipboard);
        }
        emit selectionChanged();
        update();
    }
    event->accept();
}

void FinnTerminalView::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        int vr = 0, vc = 0;
        cellAtPoint(event->position(), vr, vc);
        const auto* row = virtualRow(vr);
        if (row && vc >= 0 && vc < static_cast<int>(row->size())) {
            auto isWord = [](std::uint32_t cp) {
                return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') ||
                       (cp >= '0' && cp <= '9') || cp == '_' || cp == '-' ||
                       cp == '.' || cp == '/';
            };
            int c0 = vc;
            int c1 = vc;
            if (isWord((*row)[static_cast<std::size_t>(vc)].ch)) {
                while (c0 > 0 && isWord((*row)[static_cast<std::size_t>(c0 - 1)].ch)) --c0;
                while (c1 + 1 < static_cast<int>(row->size()) &&
                       isWord((*row)[static_cast<std::size_t>(c1 + 1)].ch)) ++c1;
            }
            sel_start_row_ = vr;
            sel_start_col_ = c0;
            sel_end_row_ = vr;
            sel_end_col_ = c1;
            sel_active_ = true;
            sel_dragging_ = false;
            emit selectionChanged();
            update();
        }
    }
    event->accept();
}

QColor FinnTerminalView::schemeColor(int idx, bool bright) const {
    const int s = std::clamp(scheme_, 0, schemeCount() - 1);
    return bright ? gSchemes[s].bright[std::clamp(idx, 0, 7)]
                  : gSchemes[s].normal[std::clamp(idx, 0, 7)];
}

QColor FinnTerminalView::resolveColor(const finn::term::VtColor& c, bool is_fg) const {
    switch (c.kind) {
        case finn::term::VtColor::Kind::Default:
            return is_fg ? gSchemes[std::clamp(scheme_, 0, schemeCount() - 1)].fg : QColor();
        case finn::term::VtColor::Kind::Rgb:
            return QColor(c.r, c.g, c.b);
        case finn::term::VtColor::Kind::Index: {
            const int i = c.index;
            if (i < 8) return schemeColor(i, false);
            if (i < 16) return schemeColor(i - 8, true);
            if (i < 232) {
                // xterm 6x6x6 colour cube, indices 16..231.
                const int n = i - 16;
                const int steps[6] = {0, 95, 135, 175, 215, 255};
                return QColor(steps[(n / 36) % 6], steps[(n / 6) % 6], steps[n % 6]);
            }
            // Grayscale ramp, indices 232..255.
            const int v = 8 + (i - 232) * 10;
            return QColor(v, v, v);
        }
    }
    return is_fg ? QColor(0xEB, 0xEF, 0xF5) : QColor();
}

void FinnTerminalView::paintSideRain(QPainter* p) {
    // Echter Hacker-Regen: fallende Zeichen (Ziffern, Klammern, Symbole)
    // mit hellem Kopf, Abdunkeln nach hinten und Flackern — wie der Regen
    // im Fetch, nur an den Raendern und dezenter.
    const int s = std::clamp(scheme_, 0, schemeCount() - 1);
    const QColor base = gSchemes[s].normal[2];
    const QColor head = QColor(gSchemes[s].normal[2]).lighter(150);
    const int gutter = 2 * cell_w_;
    const int rows = rows_;
    auto hash = [](int a, int b, int c = 0) {
        unsigned h = static_cast<unsigned>(a) * 374761393u
                   + static_cast<unsigned>(b) * 668265263u
                   + static_cast<unsigned>(c) * 2246822519u;
        h = (h ^ (h >> 13u)) * 1274126177u;
        return static_cast<int>((h >> 8u) & 0x7fffffff);
    };
    static constexpr char16_t kGlyphs[] = u"01<>[]{}#$%&*+=/\\;:_.^~abcdefghijklmnopqrstuvwxyz";
    constexpr int kGlyphsN = static_cast<int>(sizeof(kGlyphs) / sizeof(char16_t)) - 1;

    p->save();
    p->setFont(font_);
    for (int side = 0; side < 2; ++side) {
        for (int gc = 0; gc < 2; ++gc) {
            const int col = side == 0 ? gc : cols_ + gc;
            const int speed = 1 + (hash(col, 7) % 3);
            const int span = rows + 10;
            const int headPos = ((hash(col, 3) + rain_tick_ * speed) % span) - 4;
            const qreal x = side == 0
                ? static_cast<qreal>(gc * cell_w_ + 1)
                : static_cast<qreal>(width() - gutter + gc * cell_w_ + 1);
            for (int i = 0; i < 10; ++i) {
                const int row = headPos - i;
                if (row < 0 || row >= rows) continue;
                const int rel = headPos - row;
                // Luecken: nicht jede Zelle ist gefuellt
                if ((hash(col, row, 23) % 11) == 0) continue;
                // Zeichen wechseln in Baenden (Flackern ohne Chaos)
                const int gi = hash(col * 131 + row, rain_tick_ / 3, 17) % kGlyphsN;
                QColor c = rel == 0 ? head : base;
                c.setAlpha(rel == 0 ? 215 : std::max(36, 150 - rel * 17));
                if ((rain_tick_ + row * 3) % 9 == 0) c.setAlpha(c.alpha() * 2 / 3);
                p->setPen(c);
                p->drawText(QRectF(x, kPadY + row * cell_h_, cell_w_, cell_h_),
                            Qt::AlignCenter, QString(QChar(kGlyphs[gi])));
            }
        }
    }
    p->restore();
}

void FinnTerminalView::paint(QPainter* p) {
    p->setRenderHint(QPainter::TextAntialiasing, true);
    const QColor cursor_col = accent_;
    p->setFont(font_);

    // The scheme paints its own canvas — über einem echten Frosted-Blur:
    // das Wallpaper wird unscharf (gleiche Quelle wie FinnGlassPanel) und
    // mit der Scheme-Farbe getönt. Nichts davon hängt am Compositor.
    {
        const int s = std::clamp(scheme_, 0, schemeCount() - 1);
        const bool light = gSchemes[s].light;
        QPainterPath rounded;
        rounded.addRoundedRect(QRectF(0, 0, width(), height()), 12, 12);

        if (window()) {
            const auto lp = finn::ui::qml::resolve_live_window_pos(window());
            const QImage& blur =
                finn::ui::qml::blurred_wallpaper_for_size(lp.output_size, !light);
            if (!blur.isNull()) {
                const QPointF scene_pt = mapToScene(QPointF(0, 0));
                qreal sx = lp.window_pos.x() + scene_pt.x();
                qreal sy = lp.window_pos.y() + scene_pt.y();
                sx = std::clamp(sx, 0.0, std::max<qreal>(0.0, blur.width() - width()));
                sy = std::clamp(sy, 0.0, std::max<qreal>(0.0, blur.height() - height()));
                p->save();
                p->setClipPath(rounded);
                p->setRenderHint(QPainter::SmoothPixmapTransform, true);
                p->drawImage(QRectF(0, 0, width(), height()), blur,
                             QRectF(sx, sy, width(), height()));
                p->restore();
            }
        }

        QColor canvas = gSchemes[s].bg;
        // Tint ueber dem Blur: dunkel leicht, hell dichter (Lesbarkeit).
        canvas.setAlpha(light ? 214 : 150);
        p->fillPath(rounded, canvas);
    }

    // Seitregen: dezente fallende Glyphen in den Rändern links/rechts —
    // läuft auch während man den Terminal-Inhalt benutzt.
    if (sideRainEffective()) paintSideRain(p);

    // Cached font variants: one QFont per attribute combination, not per run.
    QFont regular = font_;
    QFont bold = bold_font_;
    QFont italic = font_;
    italic.setItalic(true);
    QFont bold_italic = bold_font_;
    bold_italic.setItalic(true);

    const bool show_sel = hasSelection();
    int sel_r0 = 0, sel_c0 = 0, sel_r1 = 0, sel_c1 = 0;
    if (show_sel) normalizedSelection(sel_r0, sel_c0, sel_r1, sel_c1);
    QColor sel_bg = accent_;
    sel_bg.setAlpha(100);

    const int sb_size = static_cast<int>(term_.scrollback_size());

    for (int r = 0; r < rows_; ++r) {
        const int virtual_idx = sb_size - scroll_offset_ + r;
        if (virtual_idx < 0) continue;
        const auto* row_ptr = virtualRow(virtual_idx);
        if (!row_ptr) continue;
        const auto& row = *row_ptr;
        const int row_top = kPadY + r * cell_h_;

        if (show_sel && virtual_idx >= sel_r0 && virtual_idx <= sel_r1) {
            const int width = static_cast<int>(row.size());
            const int sc0 = (virtual_idx == sel_r0) ? std::max(0, sel_c0) : 0;
            const int sc1 = (virtual_idx == sel_r1) ? std::min(width - 1, sel_c1) : (width - 1);
            if (sc1 >= sc0) {
                p->fillRect(QRectF(padX() + sc0 * cell_w_, row_top,
                                   (sc1 - sc0 + 1) * cell_w_, cell_h_), sel_bg);
            }
        }

        if (searching_ && !matches_.empty() && virtual_idx >= 0) {
            // Matches are sorted by virtual row: find this row's span with a
            // binary search instead of scanning the whole list per row.
            auto first = std::lower_bound(matches_.begin(), matches_.end(), virtual_idx,
                [](const SearchMatch& m, int v) { return m.vrow < v; });
            for (auto it = first; it != matches_.end() && it->vrow == virtual_idx; ++it) {
                const bool current = (it - matches_.begin()) == match_idx_;
                p->fillRect(QRectF(padX() + it->col * cell_w_, row_top,
                                   std::max(1, it->len) * cell_w_, cell_h_),
                            current ? QColor(0x7A, 0x5C, 0xFF, 130)
                                    : QColor(0xFA, 0xCC, 0x15, 70));
            }
        }

        // Paint in runs of equal style: one fillRect and one drawText call per
        // style change instead of one per cell.
        int c = 0;
        const int row_cols = std::min<int>(cols_, static_cast<int>(row.size()));
        while (c < row_cols) {
            const auto& cell = row[static_cast<std::size_t>(c)];
            int end = c + 1;
            while (end < row_cols) {
                const auto& n = row[static_cast<std::size_t>(end)];
                if (n.fg != cell.fg || n.bg != cell.bg || n.attrs != cell.attrs) break;
                ++end;
            }
            QColor fg = resolveColor(cell.fg, true);
            QColor bg = resolveColor(cell.bg, false);
            const bool reverse = cell.attrs & finn::term::kAttrReverse;
            if (reverse) std::swap(fg, bg);
            if (cell.attrs & finn::term::kAttrDim) fg.setAlpha(150);

            if (bg.isValid()) {
                p->fillRect(QRectF(padX() + c * cell_w_, row_top,
                                   (end - c) * cell_w_, cell_h_), bg);
            }

            // Block elements (█ ▀ ▄ ░ ▒ ▓ quadrants …) are painted as real
            // rectangles instead of font glyphs: fonts inset them, which
            // striped fetch/block art with visible seams. Braille keeps its
            // font path — the dots render fine.
            const bool bold_a = cell.attrs & finn::term::kAttrBold;
            const bool italic_a = cell.attrs & finn::term::kAttrItalic;
            QFont use = regular;
            if (bold_a && italic_a) use = bold_italic;
            else if (bold_a) use = bold;
            else if (italic_a) use = italic;

            auto drawTextSpan = [&](int i0, int i1) {
                if (i1 <= i0) return;
                QString run;
                for (int i = i0; i < i1; ++i) {
                    const std::uint32_t cp = row[static_cast<std::size_t>(i)].ch;
                    // Braille zeichnen wir als Rechtecke (siehe unten) — im
                    // Fontlauf überspringen, damit keine Punktdoppel malen.
                    if (cp >= 0x2800u && cp <= 0x28FFu) run.append(QLatin1Char(' '));
                    else if (cp) run.append(cpToQString(cp));
                    else run.append(QLatin1Char(' '));
                }
                if (run.trimmed().isEmpty() &&
                    !(cell.attrs & (finn::term::kAttrUnderline | finn::term::kAttrStrike))) return;
                p->setFont(use);
                p->setPen(fg);
                p->drawText(QRectF(padX() + i0 * cell_w_, row_top,
                                   (i1 - i0) * cell_w_, cell_h_).adjusted(0, 0, 0, -2),
                            Qt::AlignLeft | Qt::AlignVCenter, run);
                if (cell.attrs & finn::term::kAttrUnderline) {
                    p->fillRect(QRectF(padX() + i0 * cell_w_, row_top + cell_h_ - 3,
                                       (i1 - i0) * cell_w_, 1), fg);
                }
                if (cell.attrs & finn::term::kAttrStrike) {
                    p->fillRect(QRectF(padX() + i0 * cell_w_, row_top + cell_h_ / 2,
                                       (i1 - i0) * cell_w_, 1), fg);
                }
            };

            auto fillPart = [&](int col, qreal x0, qreal y0, qreal w, qreal h, qreal alpha = 1.0) {
                QColor c2 = fg;
                if (alpha < 1.0) c2.setAlphaF(fg.alphaF() * alpha);
                p->fillRect(QRectF(padX() + col * cell_w_ + x0 * cell_w_,
                                   row_top + y0 * cell_h_,
                                   w * cell_w_, h * cell_h_), c2);
            };

            auto isBlockCp = [](std::uint32_t cp) {
                return (cp >= 0x2580u && cp <= 0x259Fu);
            };

            int span0 = c;
            for (int i = c; i < end; ++i) {
                const std::uint32_t cp = row[static_cast<std::size_t>(i)].ch;
                if (!isBlockCp(cp)) continue;
                drawTextSpan(span0, i);
                span0 = i + 1;
                switch (cp) {
                    case 0x2580u: fillPart(i, 0, 0, 1, 0.5); break;
                    case 0x2584u: fillPart(i, 0, 0.5, 1, 0.5); break;
                    case 0x2588u: fillPart(i, 0, 0, 1, 1); break;
                    case 0x258Cu: fillPart(i, 0, 0, 0.5, 1); break;
                    case 0x2590u: fillPart(i, 0.5, 0, 0.5, 1); break;
                    case 0x2591u: fillPart(i, 0, 0, 1, 1, 0.25); break;
                    case 0x2592u: fillPart(i, 0, 0, 1, 1, 0.5); break;
                    case 0x2593u: fillPart(i, 0, 0, 1, 1, 0.75); break;
                    default:
                        if (cp >= 0x2581u && cp <= 0x2587u) {
                            const qreal frac = (cp - 0x2580u) / 8.0;
                            fillPart(i, 0, 1.0 - frac, 1, frac);
                        } else {
                            // Quadrant blocks
                            const bool ul = cp == 0x2598u || cp == 0x259Bu || cp == 0x259Cu
                                         || cp == 0x2599u || cp == 0x259Au;
                            const bool ur = cp == 0x259Du || cp == 0x259Bu || cp == 0x259Cu
                                         || cp == 0x259Fu || cp == 0x259Eu;
                            const bool ll = cp == 0x2596u || cp == 0x2599u || cp == 0x259Bu
                                         || cp == 0x259Fu || cp == 0x259Eu;
                            const bool lr = cp == 0x2597u || cp == 0x259Cu || cp == 0x259Fu
                                         || cp == 0x259Au;
                            if (ul) fillPart(i, 0, 0, 0.5, 0.5);
                            if (ur) fillPart(i, 0.5, 0, 0.5, 0.5);
                            if (ll) fillPart(i, 0, 0.5, 0.5, 0.5);
                            if (lr) fillPart(i, 0.5, 0.5, 0.5, 0.5);
                        }
                        break;
                }
            }
            drawTextSpan(span0, end);
            c = end;
        }
    }

    // Braille-Zellen als echte Punkt-Rechtecke malen (der Fontpfad lässt
    // Lücken zwischen den Punkten — beim Fetch-Stern soll die Fläche aber
    // massiv wirken). 2x4-Punkte-Raster, lückenlos je Zelle.
    {
        const int sb_size = static_cast<int>(term_.scrollback_size());
        for (int r = 0; r < rows_; ++r) {
            const int vr = sb_size - scroll_offset_ + r;
            if (vr < 0) continue;
            const auto* row = virtualRow(vr);
            if (!row) continue;
            const int row_top = kPadY + r * cell_h_;
            for (int c = 0; c < cols_; ++c) {
                const std::uint32_t cp = (*row)[static_cast<std::size_t>(c)].ch;
                if (cp < 0x2800u || cp > 0x28FFu) continue;
                const QColor fg = resolveColor((*row)[static_cast<std::size_t>(c)].fg, true);
                const unsigned bits = cp - 0x2800u;
                static constexpr unsigned kDot[8] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80};
                for (int d = 0; d < 8; ++d) {
                    if (!(bits & kDot[d])) continue;
                    const int dc = d / 3;            // 0 links, 1 rechts (Punkte 7/8 links)
                    const int dr = d % 3;            // 0..2, Punkt 7/8 -> 3
                    const int rr = (d >= 6) ? 3 : dr;
                    const int cc = (d >= 6) ? 0 : dc;
                    p->fillRect(QRectF(padX() + c * cell_w_ + cc * cell_w_ * 0.5,
                                       row_top + rr * cell_h_ * 0.25,
                                       cell_w_ * 0.5, cell_h_ * 0.25), fg);
                }
            }
        }
    }

    // Kitty-Grafikbilder (Fetch-Logo) ueber die Zellen legen — sie haengen
    // an absoluten Scrollback-Zeilen und scrollen mit dem Text mit.
    if (!kitty_view_.isEmpty()) {
        const int sb_size = static_cast<int>(term_.scrollback_size());
        p->save();
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, width(), height()), 12, 12);
        p->setClipPath(clip);
        p->setRenderHint(QPainter::SmoothPixmapTransform, true);
        for (const auto& ki : kitty_view_) {
            if (ki.cols <= 0 || ki.rows <= 0) continue;
            const int r = ki.absRow - (sb_size - scroll_offset_);
            if (r + ki.rows <= 0 || r >= rows_) continue;
            const QRectF dst(padX() + ki.col * cell_w_,
                             kPadY + r * cell_h_,
                             ki.cols * cell_w_, ki.rows * cell_h_);
            p->drawImage(dst, ki.img);
        }
        p->restore();
    }

    // Cursor block: only on the live bottom, honouring the program's cursor
    // visibility (pacman hides it) and our blink phase; unfocused it is hollow.
    if (scroll_offset_ == 0 && term_.cursor_visible()) {
        const qreal cx = padX() + term_.cursor_x() * cell_w_;
        const qreal cy = kPadY + term_.cursor_y() * cell_h_;
        const QRectF cursor_rect(cx, cy, cell_w_, cell_h_);
        if (hasActiveFocus()) {
            if (cursor_on_) {
                p->fillRect(cursor_rect, QColor(cursor_col.red(), cursor_col.green(),
                                                cursor_col.blue(), 190));
            } else {
                p->fillRect(cursor_rect, QColor(cursor_col.red(), cursor_col.green(),
                                                cursor_col.blue(), 70));
            }
        } else {
            p->setPen(QPen(QColor(cursor_col.red(), cursor_col.green(),
                                  cursor_col.blue(), 150), 1));
            p->drawRect(cursor_rect.adjusted(0.5, 0.5, -0.5, -0.5));
        }
    }

    // Scrollback position indicator on the right edge.
    if (sb_size > 0 && !term_.alt_screen_active()) {
        const qreal track_h = height() - 2 * kPadY;
        const int total_lines = sb_size + rows_;
        const qreal thumb_h = std::max<qreal>(24, track_h * rows_ / total_lines);
        const qreal max_scroll = sb_size;
        const qreal y_frac = max_scroll > 0
            ? static_cast<qreal>(max_scroll - scroll_offset_) / max_scroll : 1.0;
        const qreal y = kPadY + y_frac * (track_h - thumb_h);
        p->fillRect(QRectF(width() - 4, y, 3, thumb_h),
                    QColor(0xFF, 0xFF, 0xFF, scrolledUp() ? 90 : 40));
    }
}

}  // namespace finn::apps

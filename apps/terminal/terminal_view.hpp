// Native POSIX PTY + VT/ANSI Qt Quick terminal renderer for finn-terminal.
//
// The VT state machine lives in src/common/terminal_vt.hpp (Qt-free, unit
// tested); this class is the Qt adapter: PTY, input encoding, painting,
// selection and scrollback interaction.

#ifndef FINN_APPS_TERMINAL_VIEW_HPP
#define FINN_APPS_TERMINAL_VIEW_HPP

#include <QColor>
#include <QHash>
#include <QImage>
#include <QFont>
#include <QQuickPaintedItem>
#include <QSocketNotifier>
#include <QString>
#include <chrono>
#include <QPointer>
#include <QTimer>
#include <sys/types.h>

#include "common/terminal_vt.hpp"

namespace finn::apps {

class FinnTerminalView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QColor foreground MEMBER foreground_ NOTIFY paletteChanged)
    Q_PROPERTY(QColor accent MEMBER accent_ NOTIFY paletteChanged)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY fontSizeChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    // True while the user is reading scrollback above the live bottom.
    Q_PROPERTY(bool scrolledUp READ scrolledUp NOTIFY scrollChanged)
    // Scrollback search (Ctrl+Shift+F): all matches highlighted, Enter and
    // Shift+Enter walk them.
    Q_PROPERTY(bool searchActive READ searchActive NOTIFY searchChanged)
    Q_PROPERTY(int searchCount READ searchCount NOTIFY searchChanged)
    Q_PROPERTY(int searchIndex READ searchIndex NOTIFY searchChanged)
    // Appearance: colour scheme (curated FinnOS palettes) and monospace font.
    // Both persist in ~/.config/finn/finn-terminal.conf.
    Q_PROPERTY(int colorScheme READ colorScheme WRITE setColorScheme NOTIFY colorSchemeChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY fontFamilyChanged)
    // Behaviour settings: blinking cursor and copy-on-select, same conf file.
    Q_PROPERTY(bool cursorBlink READ cursorBlink WRITE setCursorBlink NOTIFY cursorBlinkChanged)
    Q_PROPERTY(bool copyOnSelect READ copyOnSelect WRITE setCopyOnSelect NOTIFY copyOnSelectChanged)

public:
    explicit FinnTerminalView(QQuickItem* parent = nullptr);
    ~FinnTerminalView() override;

    QString title() const { return title_; }
    bool running() const { return pty_fd_ >= 0; }
    int fontSize() const { return font_size_; }
    void setFontSize(int px);
    bool hasSelection() const;
    bool scrolledUp() const { return scroll_offset_ > 0; }
    bool searchActive() const { return searching_; }
    int searchCount() const { return static_cast<int>(matches_.size()); }
    int searchIndex() const { return match_idx_ + 1; }
    int colorScheme() const { return scheme_; }
    void setColorScheme(int idx);
    QString fontFamily() const { return font_.family(); }
    void setFontFamily(const QString& family);
    bool cursorBlink() const { return cursor_blink_; }
    void setCursorBlink(bool on);
    bool copyOnSelect() const { return copy_on_select_; }
    void setCopyOnSelect(bool on);

    void paint(QPainter* painter) override;

    Q_INVOKABLE void startShell(const QString& workdir = {});
    Q_INVOKABLE void sendText(const QString& text);
    Q_INVOKABLE void sendControl(const QString& key);
    Q_INVOKABLE void clearScreen();
    Q_INVOKABLE void copySelection();
    Q_INVOKABLE void pasteClipboard();
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void scrollHome();
    Q_INVOKABLE void scrollEnd();
    Q_INVOKABLE void scrollPageUp();
    Q_INVOKABLE void scrollPageDown();
    // Copy the whole buffer (scrollback + screen) as text.
    Q_INVOKABLE void copyAll();
    // Scrollback search.
    Q_INVOKABLE void beginSearch();
    Q_INVOKABLE void endSearch();
    Q_INVOKABLE void setSearchQuery(const QString& query);
    Q_INVOKABLE void searchNext();
    Q_INVOKABLE void searchPrev();
    // URL under a point (context menu: "Open URL"), opened via finn-open.
    Q_INVOKABLE QString urlAtPoint(qreal x, qreal y);
    Q_INVOKABLE void openUrl(const QString& url);
    // Re-read user themes from ~/.config/finn/terminal-themes/*.conf.
    Q_INVOKABLE void reloadSchemes();
    // The 8 ANSI colours of scheme idx (for palette previews in QML).
    Q_INVOKABLE QVariantList schemeColors(int idx) const;
    Q_INVOKABLE QColor schemeBackground(int idx) const;
    // Fetch-Banner-Regen (0 aus / 1 dezent / 2 stark) — geteilt mit finn-fetch
    // über ~/.config/finn/fetch.conf; laufende Fetches folgen live.
    Q_INVOKABLE int fetchRain() const;
    Q_INVOKABLE void setFetchRain(int level);
    // Auto-Banner beim Öffnen (bashrc respektiert banner=0 in fetch.conf).
    Q_INVOKABLE bool fetchBanner() const;
    Q_INVOKABLE void setFetchBanner(bool on);
    // Scrollback-Größe in Zeilen (wird live wirksam).
    Q_PROPERTY(int scrollbackLimit READ scrollbackLimit WRITE setScrollbackLimit NOTIFY scrollbackLimitChanged)
    // Seitlicher Matrix-Regen im Terminal (während der Nutzung, dezente
    // Ränder links/rechts; Hacker-Theme schaltet ihn immer dazu).
    Q_PROPERTY(bool sideRain READ sideRain WRITE setSideRain NOTIFY sideRainChanged)
    // Broadcast-Input: alles Getippte geht zusätzlich an diesen Partner-Pane
    // (Sync-Eingabe für mehrere Maschinen/Worker im Split).
    Q_PROPERTY(QObject* broadcastPeer READ broadcastPeer WRITE setBroadcastPeer NOTIFY broadcastPeerChanged)
    // Groß-/Kleinschreibung in der Scrollback-Suche beachten?
    Q_PROPERTY(bool searchCaseSensitive READ searchCaseSensitive WRITE setSearchCaseSensitive NOTIFY searchCaseSensitiveChanged)
    int scrollbackLimit() const { return static_cast<int>(term_.scrollback_limit); }
    void setScrollbackLimit(int rows);
    bool sideRain() const { return sideRain_; }
    void setSideRain(bool on);
    bool sideRainEffective() const;
    QObject* broadcastPeer() const { return broadcast_peer_; }
    void setBroadcastPeer(QObject* peer);
    void writePtyLocal(const QByteArray& bytes);
    bool searchCaseSensitive() const { return search_case_sensitive_; }
    void setSearchCaseSensitive(bool on);
    Q_INVOKABLE QStringList monospaceFonts() const;
    Q_INVOKABLE QStringList schemeNames() const;
    // Multi-line paste protection: the view holds the clipboard text back and
    // asks through pasteMultilineRequested before anything reaches the shell.
    Q_INVOKABLE void confirmPaste();
    Q_INVOKABLE void cancelPaste();

signals:
    void paletteChanged();
    void titleChanged();
    void runningChanged();
    void fontSizeChanged();
    void selectionChanged();
    void scrollChanged();
    void searchChanged();
    void colorSchemeChanged();
    void scrollbackLimitChanged();
    void sideRainChanged();
    void broadcastPeerChanged();
    void searchCaseSensitiveChanged();
    void fontFamilyChanged();
    void cursorBlinkChanged();
    void copyOnSelectChanged();
    void pasteMultilineRequested(int lines);
    void contextMenuRequested(qreal x, qreal y);
    void shellExited(int code);

protected:
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void updateMetrics();
    void resizeGrid(int new_cols, int new_rows);
    void readFromPty();
    void writePty(const QByteArray& bytes);
    QColor resolveColor(const finn::term::VtColor& c, bool is_fg) const;
    void bumpScroll(int lines);
    QString selectedText() const;
    void afterFeed();

    int pty_fd_ = -1;
    pid_t child_pid_ = -1;
    QSocketNotifier* notifier_ = nullptr;

    finn::term::VtScreen term_;

    QFont font_;
    QFont bold_font_;
    int font_size_ = 13;
    int cell_w_ = 8;
    int cell_h_ = 18;
    int cols_ = 80;
    int rows_ = 24;

    int scroll_offset_ = 0;  // lines above the live bottom currently shown
    int wheel_frac_ = 0;     // sub-line trackpad scroll accumulator

    // Scrollback search state; matches are virtual-row based so they survive
    // scrolling and new output (they are rebuilt on both).
    struct SearchMatch {
        int vrow = 0;
        int col = 0;
        int len = 0;
    };
    bool searching_ = false;
    QString search_query_;
    std::vector<SearchMatch> matches_;
    int match_idx_ = -1;
    void rebuildSearch();
    void scrollToMatch(int idx);

    // Appearance
    int scheme_ = 0;
    bool cursor_blink_ = true;
    bool copy_on_select_ = false;
    QColor schemeColor(int idx, bool bright) const;
    void publishTheme() const;
    void loadAppearance();
    void saveAppearance() const;

    // Multi-line paste guard
    QString pending_paste_;

    // Live-Palette-Bindung (QML setzt foreground/accent auf FinnTheme)
    QColor foreground_{220, 224, 230};
    QColor accent_{0, 123, 255};

    QString title_ = QStringLiteral("Shell");

    // Cursor blink: only runs while the item is visible and has focus.
    QTimer blink_timer_;
    bool cursor_on_ = true;

    // Seitregen-Animation (Ränder) + deren Taktgeber.
    // Kitty-Grafik: vom Terminal empfangene Bilder (Fetch-Logo) und ihre
    // Platzierungen, gemalt nach der Textebene.
    struct KittyViewImage {
        QImage img;
        int absRow = 0;
        int col = 0;
        int cols = 0;
        int rows = 0;
    };
    QVector<KittyViewImage> kitty_view_;
    QHash<int, QImage> kitty_img_cache_;

    QTimer rain_timer_;
    bool sideRain_ = false;
    int rain_tick_ = 0;
    QPointer<FinnTerminalView> broadcast_peer_;

    // Smooth Scrolling: Ziel + Animationszustand.
    int scroll_target_ = 0;
    int scroll_from_ = 0;
    bool scroll_anim_active_ = false;
    std::chrono::steady_clock::time_point scroll_anim_start_;
    QPointer<QTimer> scroll_timer_;
    bool search_case_sensitive_ = false;
    int padX() const;

    bool sel_active_ = false;
    bool sel_dragging_ = false;
    int sel_start_row_ = 0;
    int sel_start_col_ = 0;
    int sel_end_row_ = 0;
    int sel_end_col_ = 0;

    void paintSideRain(QPainter* p);
    void cellAtPoint(const QPointF& pt, int& out_vrow, int& out_col) const;
    void normalizedSelection(int& r0, int& c0, int& r1, int& c1) const;
    const std::vector<finn::term::Cell>* virtualRow(int vrow) const;

    static constexpr int kPadX = 12;
    static constexpr int kPadY = 10;
};

}  // namespace finn::apps

#endif  // FINN_APPS_TERMINAL_VIEW_HPP

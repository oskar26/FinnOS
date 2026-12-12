// Qt-free VT100/xterm terminal model shared by finn-terminal's renderer and
// its host unit tests. Holds the screen grid, scrollback, scroll region,
// saved cursor and alternate screen, and parses a byte stream the way a real
// terminal does. No Qt here: the tests build it with plain c++.
//
// The scope is deliberately the subset real programs use — bash/readline,
// pacman's progress bars, vim, less, htop: CSI cursor movement and erasure,
// SGR with 16/256/truecolor and attributes, DECSTBM scrolling regions,
// DECSC/DECRC, the alternate screen, cursor visibility and bracketed paste.

#ifndef FINN_COMMON_TERMINAL_VT_HPP
#define FINN_COMMON_TERMINAL_VT_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace finn::term {

// A colour is either the terminal default, a 256-entry palette index, or a
// 24-bit RGB value. The renderer resolves indices against its own palette.
struct VtColor {
    enum class Kind : std::uint8_t { Default, Index, Rgb };

    Kind kind = Kind::Default;
    std::uint8_t index = 0;
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;

    static VtColor default_color() { return {}; }
    static VtColor indexed(int i) {
        VtColor c;
        c.kind = Kind::Index;
        c.index = static_cast<std::uint8_t>(std::clamp(i, 0, 255));
        return c;
    }
    static VtColor rgb(int red, int green, int blue) {
        VtColor c;
        c.kind = Kind::Rgb;
        c.r = static_cast<std::uint8_t>(red);
        c.g = static_cast<std::uint8_t>(green);
        c.b = static_cast<std::uint8_t>(blue);
        return c;
    }
    bool operator==(const VtColor& o) const {
        return kind == o.kind && index == o.index && r == o.r && g == o.g && b == o.b;
    }
};

enum CellAttr : std::uint8_t {
    kAttrBold = 1 << 0,
    kAttrDim = 1 << 1,
    kAttrItalic = 1 << 2,
    kAttrUnderline = 1 << 3,
    kAttrReverse = 1 << 4,
    kAttrStrike = 1 << 5,
};

struct Cell {
    // Unicode code point; 0 means an erased cell (renders as a space).
    std::uint32_t ch = 0;
    VtColor fg;
    VtColor bg;
    std::uint8_t attrs = 0;

    bool operator==(const Cell& o) const {
        return ch == o.ch && fg == o.fg && bg == o.bg && attrs == o.attrs;
    }
};

class VtScreen {
public:
    explicit VtScreen(int cols = 80, int rows = 24) { resize(cols, rows); }

    void resize(int cols, int rows) {
        cols = std::clamp(cols, 2, 500);
        rows = std::clamp(rows, 2, 300);
        if (cols == cols_ && rows == rows_) return;
        resize_screen(primary_, cols, rows);
        resize_screen(alt_, cols, rows);
        cols_ = cols;
        rows_ = rows;
        clamp_cursor();
        scroll_top_ = 0;
        scroll_bottom_ = rows - 1;
    }

    void feed(const char* data, std::size_t len);
    void feed(const std::string& s) { feed(s.data(), s.size()); }

    int cols() const { return cols_; }
    int rows() const { return rows_; }
    int cursor_x() const { return cur_x_; }
    int cursor_y() const { return cur_y_; }
    bool cursor_visible() const { return cursor_visible_; }
    bool autowrap() const { return autowrap_; }
    bool app_cursor_keys() const { return app_cursor_keys_; }
    bool bracketed_paste() const { return bracketed_paste_; }
    bool alt_screen_active() const { return alt_active_; }
    const std::string& title() const { return title_; }

    const Cell& at(int row, int col) const {
        const auto& rows_grid = alt_active_ ? alt_.grid : primary_.grid;
        return rows_grid[static_cast<std::size_t>(row)][static_cast<std::size_t>(col)];
    }

    const std::vector<Cell>& row(int r) const {
        const auto& rows_grid = alt_active_ ? alt_.grid : primary_.grid;
        return rows_grid[static_cast<std::size_t>(r)];
    }

    // Scrollback only accumulates on the primary screen; the alternate screen
    // (vim, less) must not push full-screen redraws into it.
    std::size_t scrollback_size() const { return primary_.scrollback.size(); }
    const std::vector<Cell>& scrollback_line(std::size_t i) const {
        return primary_.scrollback[i];
    }
    void clear_scrollback() {
        primary_.scrollback.clear();
        kitty_placements_.clear();
        kitty_chunk_.clear();
        kitty_chunk_w_ = kitty_chunk_h_ = kitty_chunk_id_ = 0;
    }

    // Erase the visible screen and home the cursor (the Clear action).
    void clear_screen() {
        auto& s = current();
        for (auto& row : s.grid) std::fill(row.begin(), row.end(), Cell{});
        cur_x_ = 0;
        cur_y_ = 0;
        wrap_pending_ = false;
    }

private:
    struct Screen {
        std::vector<std::vector<Cell>> grid;
        std::vector<std::vector<Cell>> scrollback;
    };

    Screen& current() { return alt_active_ ? alt_ : primary_; }
    const Screen& current() const { return alt_active_ ? alt_ : primary_; }

    static void resize_screen(Screen& s, int cols, int rows) {
        std::vector<std::vector<Cell>> next(static_cast<std::size_t>(rows),
                                            std::vector<Cell>(static_cast<std::size_t>(cols)));
        const std::size_t copy_r = std::min(next.size(), s.grid.size());
        for (std::size_t r = 0; r < copy_r; ++r) {
            const std::size_t copy_c = std::min(next[r].size(), s.grid[r].size());
            std::copy_n(s.grid[r].begin(), copy_c, next[r].begin());
        }
        s.grid = std::move(next);
    }

    void clamp_cursor() {
        cur_x_ = std::clamp(cur_x_, 0, cols_ - 1);
        cur_y_ = std::clamp(cur_y_, 0, rows_ - 1);
    }

    void put_char(std::uint32_t cp);
    void linefeed();
    void reverse_linefeed();
    void scroll_region_up(int n);
    void scroll_region_down(int n);
    void insert_lines(int n);
    void delete_lines(int n);
    void erase_in_display(int mode);
    void erase_in_line(int mode, int row);
    Cell blank_cell() const {
        // Back-colour erase: cleared cells keep the current background, like a
        // real terminal, so programs that clear under a set background stay
        // uniform.
        Cell c;
        c.bg = style_.bg;
        return c;
    }
    void save_cursor();
    void restore_cursor();
    void handle_csi(char final_ch, const std::vector<int>& params, const std::string& raw,
                    bool private_marker, char intermediate);
    void handle_sgr(const std::vector<int>& params);
    void handle_esc(char ch);
    void osc_done();
    void apc_done();
    void set_title(const std::string& t) {
        if (t != title_) title_ = t;
    }

public:
    // 0 = none, 10 = default-fg query, 11 = default-bg query (OSC 10/11;?).
    // The renderer answers and clears via take_color_query().
    int pending_color_query_ = 0;
    int take_color_query() {
        const int q = pending_color_query_;
        pending_color_query_ = 0;
        return q;
    }

    // OSC 52 ; c ; <base64> — Clipboard write from inside the pty (copy over
    // SSH). The view polls take_clipboard_write() and puts the decoded text
    // on the system clipboard. "?"-queries are deliberately ignored (paste
    // requests would be a remote-read side channel).
    std::string pending_osc52_;
    std::string take_clipboard_write() {
        std::string out;
        out.swap(pending_osc52_);
        return out;
    }

    // Kitty-Grafikprotokoll (APC ESC _ G ... ESC \): uebertragene Bilder und
    // ihre Platzierungen. Das Logo von finn-fetch kommt als echtes Bild in
    // den Schirm (Pixel statt Halbblock-Glyphen).
    struct KittyImageData {
        std::vector<unsigned char> rgba;  // RGBA8, Zeile fuer Zeile
        int w = 0;
        int h = 0;
        int id = 0;
    };
    struct KittyPlacement {
        int id = 0;
        int absRow = 0;   // absolute virtuelle Zeile (Scrollback + Schirm)
        int col = 0;
        int cols = 0;     // Zellspanne des Bildes
        int rows = 0;
    };
    std::vector<KittyImageData> kitty_images_;
    std::vector<KittyPlacement> kitty_placements_;
    // Chunked-Transfer-Zwischenpuffer (pro Schirm, nicht prozessglobal)
    std::vector<unsigned char> kitty_chunk_;
    int kitty_chunk_w_ = 0, kitty_chunk_h_ = 0, kitty_chunk_id_ = 0;
    bool pending_kitty_ack_ = false;
    int kitty_ack_id_ = 0;
    bool pending_cellsize_query_ = false;

    bool take_kitty_ack(int* id) {
        if (!pending_kitty_ack_) return false;
        pending_kitty_ack_ = false;
        if (id) *id = kitty_ack_id_;
        return true;
    }
    const KittyImageData* kittyImage(int id) const {
        for (const auto& it : kitty_images_) {
            if (id != 0 ? it.id == id : !it.rgba.empty()) return &it;
        }
        return nullptr;
    }
    bool take_cellsize_query() {
        const bool q = pending_cellsize_query_;
        pending_cellsize_query_ = false;
        return q;
    }

    // Von der App einstellbare Scrollback-Obergrenze (Zeilen).
    std::size_t scrollback_limit = kScrollbackMax;

private:

    void blank(std::vector<Cell>& row) const { row.assign(static_cast<std::size_t>(cols_), Cell{}); }

    int cols_ = 80;
    int rows_ = 24;
    int cur_x_ = 0;
    int cur_y_ = 0;

    Cell style_;  // current SGR pen; only fg/bg/attrs are meaningful

    int scroll_top_ = 0;
    int scroll_bottom_ = 0;
    int saved_x_ = 0;
    int saved_y_ = 0;
    Cell saved_style_;
    bool saved_wrap_ = false;

    bool wrap_pending_ = false;
    bool autowrap_ = true;
    bool cursor_visible_ = true;
    bool app_cursor_keys_ = false;
    bool bracketed_paste_ = false;
    bool alt_active_ = false;

    Screen primary_;
    Screen alt_;

    std::string title_;

    // Parser state machine
    enum class State { Ground, Esc, EscIntermediate, Csi, Osc, OscEsc, Apc, ApcEsc } state_ = State::Ground;
    std::string osc_buf_;
    std::string apc_buf_;
    std::vector<int> csi_params_;
    std::string csi_raw_;
    bool csi_private_ = false;
    char csi_intermediate_ = 0;
    // Incremental UTF-8 decode state (survives PTY read boundaries).
    std::uint32_t utf8_acc_ = 0;
    int utf8_need_ = 0;

    static constexpr std::size_t kScrollbackMax = 50000;
};

// ---------------------------------------------------------------------------
// Implementation (header-only, matching the house style of liquid_glass.hpp)
// ---------------------------------------------------------------------------

inline void VtScreen::linefeed() {
    if (cur_y_ == scroll_bottom_) {
        scroll_region_up(1);
    } else if (cur_y_ + 1 < rows_) {
        ++cur_y_;
    }
    wrap_pending_ = false;
}

inline void VtScreen::reverse_linefeed() {
    if (cur_y_ == scroll_top_) {
        scroll_region_down(1);
    } else if (cur_y_ > 0) {
        --cur_y_;
    }
    wrap_pending_ = false;
}

inline void VtScreen::scroll_region_up(int n) {
    n = std::max(1, n);
    auto& grid = current().grid;
    if (scroll_top_ < 0 || scroll_bottom_ >= rows_ || scroll_top_ > scroll_bottom_) return;
    const int span = scroll_bottom_ - scroll_top_ + 1;
    n = std::min(n, span);
    for (int i = 0; i < n; ++i) {
        // Lines that scroll off a full-height primary region go to scrollback.
        if (!alt_active_ && scroll_top_ == 0 && scroll_bottom_ == rows_ - 1) {
            primary_.scrollback.push_back(std::move(grid[static_cast<std::size_t>(scroll_top_ + i)]));
            if (primary_.scrollback.size() > scrollback_limit) {
                const std::ptrdiff_t drop =
                    static_cast<std::ptrdiff_t>(primary_.scrollback.size() - scrollback_limit);
                primary_.scrollback.erase(primary_.scrollback.begin(),
                                          primary_.scrollback.begin() + drop);
                // Bildplatzierungen haengen an absoluten Zeilen: mitschieben.
                for (auto& pl : kitty_placements_) pl.absRow -= static_cast<int>(drop);
                for (size_t k = kitty_placements_.size(); k-- > 0;) {
                    if (kitty_placements_[k].absRow < 0) kitty_placements_.erase(kitty_placements_.begin() + static_cast<std::ptrdiff_t>(k));
                }
            }
        }
    }
    for (int r = scroll_top_; r + n <= scroll_bottom_; ++r) {
        grid[static_cast<std::size_t>(r)] = std::move(grid[static_cast<std::size_t>(r + n)]);
    }
    for (int r = std::max(scroll_top_, scroll_bottom_ - n + 1); r <= scroll_bottom_; ++r) {
        blank(grid[static_cast<std::size_t>(r)]);
    }
}

inline void VtScreen::scroll_region_down(int n) {
    n = std::max(1, n);
    auto& grid = current().grid;
    if (scroll_top_ < 0 || scroll_bottom_ >= rows_ || scroll_top_ > scroll_bottom_) return;
    const int span = scroll_bottom_ - scroll_top_ + 1;
    n = std::min(n, span);
    for (int r = scroll_bottom_; r - n >= scroll_top_; --r) {
        grid[static_cast<std::size_t>(r)] = std::move(grid[static_cast<std::size_t>(r - n)]);
    }
    for (int r = scroll_top_; r < std::min(scroll_top_ + n, scroll_bottom_ + 1); ++r) {
        blank(grid[static_cast<std::size_t>(r)]);
    }
}

inline void VtScreen::insert_lines(int n) {
    if (cur_y_ < scroll_top_ || cur_y_ > scroll_bottom_) return;
    n = std::max(1, n);
    auto& grid = current().grid;
    for (int r = scroll_bottom_; r - n >= cur_y_; --r) {
        grid[static_cast<std::size_t>(r)] = std::move(grid[static_cast<std::size_t>(r - n)]);
    }
    for (int r = cur_y_; r < std::min(cur_y_ + n, scroll_bottom_ + 1); ++r) {
        blank(grid[static_cast<std::size_t>(r)]);
    }
}

inline void VtScreen::delete_lines(int n) {
    if (cur_y_ < scroll_top_ || cur_y_ > scroll_bottom_) return;
    n = std::max(1, n);
    auto& grid = current().grid;
    for (int r = cur_y_; r + n <= scroll_bottom_; ++r) {
        grid[static_cast<std::size_t>(r)] = std::move(grid[static_cast<std::size_t>(r + n)]);
    }
    for (int r = std::max(cur_y_, scroll_bottom_ - n + 1); r <= scroll_bottom_; ++r) {
        blank(grid[static_cast<std::size_t>(r)]);
    }
}

inline void VtScreen::erase_in_display(int mode) {
    if (mode == 3) {
        clear_scrollback();
        erase_in_display(2);
        return;
    }
    auto& grid = current().grid;
    if (mode == 0) {
        erase_in_line(0, cur_y_);
        for (int r = cur_y_ + 1; r < rows_; ++r) {
            std::fill(grid[static_cast<std::size_t>(r)].begin(),
                      grid[static_cast<std::size_t>(r)].end(), blank_cell());
        }
    } else if (mode == 1) {
        for (int r = 0; r < cur_y_; ++r) {
            std::fill(grid[static_cast<std::size_t>(r)].begin(),
                      grid[static_cast<std::size_t>(r)].end(), blank_cell());
        }
        erase_in_line(1, cur_y_);
    } else if (mode == 2) {
        for (auto& row : grid) {
            std::fill(row.begin(), row.end(), blank_cell());
        }
        // Bilder, die im sichtbaren Schirm stehen, verschwinden mit dem Text.
        const int sb = static_cast<int>(primary_.scrollback.size());
        for (size_t k = kitty_placements_.size(); k-- > 0;) {
            if (kitty_placements_[k].absRow >= sb) {
                kitty_placements_.erase(kitty_placements_.begin() + static_cast<std::ptrdiff_t>(k));
            }
        }
    }
}

inline void VtScreen::erase_in_line(int mode, int row) {
    auto& line = current().grid[static_cast<std::size_t>(row)];
    const int start = (mode == 0) ? cur_x_ : 0;
    const int end = (mode == 1) ? cur_x_ + 1 : cols_;
    for (int c = start; c < std::min(end, cols_); ++c) {
        line[static_cast<std::size_t>(c)] = blank_cell();
    }
}

inline void VtScreen::save_cursor() {
    saved_x_ = cur_x_;
    saved_y_ = cur_y_;
    saved_style_ = style_;
    saved_wrap_ = wrap_pending_;
}

inline void VtScreen::restore_cursor() {
    cur_x_ = std::clamp(saved_x_, 0, cols_ - 1);
    cur_y_ = std::clamp(saved_y_, 0, rows_ - 1);
    style_ = saved_style_;
    wrap_pending_ = saved_wrap_;
}

inline void VtScreen::put_char(std::uint32_t cp) {
    auto& grid = current().grid;
    if (wrap_pending_ && autowrap_) {
        cur_x_ = 0;
        linefeed();
    }
    wrap_pending_ = false;
    grid[static_cast<std::size_t>(cur_y_)][static_cast<std::size_t>(cur_x_)] = style_;
    grid[static_cast<std::size_t>(cur_y_)][static_cast<std::size_t>(cur_x_)].ch = cp;
    if (cur_x_ + 1 >= cols_) {
        cur_x_ = cols_ - 1;
        if (autowrap_) wrap_pending_ = true;
    } else {
        ++cur_x_;
    }
}

inline void VtScreen::handle_esc(char ch) {
    switch (ch) {
        case '7': save_cursor(); break;              // DECSC
        case '8': restore_cursor(); break;           // DECRC
        case 'D': linefeed(); break;                 // IND
        case 'E':                                    // NEL
            cur_x_ = 0;
            linefeed();
            break;
        case 'M': reverse_linefeed(); break;         // RI
        case 'c':                                    // RIS: full reset
            for (auto& row : primary_.grid) blank(row);
            for (auto& row : alt_.grid) blank(row);
            primary_.scrollback.clear();
            alt_active_ = false;
            cur_x_ = 0;
            cur_y_ = 0;
            scroll_top_ = 0;
            scroll_bottom_ = rows_ - 1;
            style_ = Cell{};
            cursor_visible_ = true;
            autowrap_ = true;
            app_cursor_keys_ = false;
            bracketed_paste_ = false;
            wrap_pending_ = false;
            break;
        default: break;
    }
}

inline void VtScreen::handle_sgr(const std::vector<int>& params) {
    if (params.empty()) {
        style_ = Cell{};
        return;
    }
    for (std::size_t i = 0; i < params.size(); ++i) {
        const int p = params[i];
        if (p == 0) {
            style_ = Cell{};
        } else if (p == 1) {
            style_.attrs |= kAttrBold;
        } else if (p == 2) {
            style_.attrs |= kAttrDim;
        } else if (p == 3) {
            style_.attrs |= kAttrItalic;
        } else if (p == 4) {
            style_.attrs |= kAttrUnderline;
        } else if (p == 7) {
            style_.attrs |= kAttrReverse;
        } else if (p == 9) {
            style_.attrs |= kAttrStrike;
        } else if (p == 22) {
            style_.attrs &= ~(kAttrBold | kAttrDim);
        } else if (p == 23) {
            style_.attrs &= ~kAttrItalic;
        } else if (p == 24) {
            style_.attrs &= ~kAttrUnderline;
        } else if (p == 27) {
            style_.attrs &= ~kAttrReverse;
        } else if (p == 29) {
            style_.attrs &= ~kAttrStrike;
        } else if (p >= 30 && p <= 37) {
            style_.fg = VtColor::indexed(p - 30);
        } else if (p == 38 || p == 48) {
            // Extended colour: 38;5;n or 38;2;r;g;b (and the colon forms).
            VtColor c = VtColor::default_color();
            bool ok = false;
            if (i + 1 < params.size() && params[i + 1] == 5) {
                if (i + 2 < params.size()) {
                    c = VtColor::indexed(params[i + 2]);
                    ok = true;
                    i += 2;
                }
            } else if (i + 1 < params.size() && params[i + 1] == 2) {
                if (i + 4 < params.size()) {
                    c = VtColor::rgb(params[i + 2], params[i + 3], params[i + 4]);
                    ok = true;
                    i += 4;
                }
            }
            if (ok) {
                if (p == 38) style_.fg = c; else style_.bg = c;
            }
        } else if (p == 39) {
            style_.fg = VtColor::default_color();
        } else if (p >= 40 && p <= 47) {
            style_.bg = VtColor::indexed(p - 40);
        } else if (p == 49) {
            style_.bg = VtColor::default_color();
        } else if (p >= 90 && p <= 97) {
            style_.fg = VtColor::indexed(p - 90 + 8);
        } else if (p >= 100 && p <= 107) {
            style_.bg = VtColor::indexed(p - 100 + 8);
        }
    }
}

inline void VtScreen::handle_csi(char final_ch, const std::vector<int>& params,
                                 const std::string& raw, bool private_marker,
                                 char intermediate) {
    auto arg = [&](int idx, int def) {
        if (idx < 0 || idx >= static_cast<int>(params.size()) || params[idx] <= 0) return def;
        return params[idx];
    };

    if (private_marker) {
        if (final_ch == 'h' || final_ch == 'l') {
            const bool enable = final_ch == 'h';
            for (int p : params) {
                switch (p) {
                    case 1: app_cursor_keys_ = enable; break;
                    case 7: autowrap_ = enable; if (!enable) wrap_pending_ = false; break;
                    case 12: break;  // cursor blink: our renderer decides
                    case 25: cursor_visible_ = enable; break;
                    case 47:
                    case 1047:
                        alt_active_ = enable;
                        if (enable) {
                            for (auto& row : alt_.grid) blank(row);
                        }
                        break;
                    case 1048:
                        if (enable) save_cursor(); else restore_cursor();
                        break;
                    case 1049:
                        if (enable) {
                            save_cursor();
                            alt_active_ = true;
                            for (auto& row : alt_.grid) blank(row);
                            cur_x_ = 0;
                            cur_y_ = 0;
                        } else {
                            alt_active_ = false;
                            restore_cursor();
                        }
                        break;
                    case 2004: bracketed_paste_ = enable; break;
                    default: break;
                }
            }
        }
        // Other private sequences (mouse tracking, focus events) are read and
        // ignored on purpose: this terminal does not report them.
        return;
    }
    if (intermediate != 0) return;  // e.g. CSI ? ... $ p DEC private: unused

    switch (final_ch) {
        case '@': {  // ICH: insert blank characters
            const int n = std::min(arg(0, 1), cols_ - cur_x_);
            auto& line = current().grid[static_cast<std::size_t>(cur_y_)];
            for (int c = cols_ - 1; c >= cur_x_ + n; --c) line[c] = line[c - n];
            for (int c = cur_x_; c < std::min(cur_x_ + n, cols_); ++c) line[c] = blank_cell();
            break;
        }
        case 'A': cur_y_ = std::max(0, cur_y_ - arg(0, 1)); wrap_pending_ = false; break;
        case 'B': cur_y_ = std::min(rows_ - 1, cur_y_ + arg(0, 1)); wrap_pending_ = false; break;
        case 'C':
            cur_x_ = std::min(cols_ - 1, cur_x_ + arg(0, 1));
            wrap_pending_ = false;
            break;
        case 'D':
            cur_x_ = std::max(0, cur_x_ - arg(0, 1));
            wrap_pending_ = false;
            break;
        case 'E': cur_y_ = std::min(rows_ - 1, cur_y_ + arg(0, 1)); cur_x_ = 0; break;
        case 'F': cur_y_ = std::max(0, cur_y_ - arg(0, 1)); cur_x_ = 0; break;
        case 'G':
            cur_x_ = std::clamp(arg(0, 1) - 1, 0, cols_ - 1);
            wrap_pending_ = false;
            break;
        case 'H':
        case 'f':
            cur_y_ = std::clamp(arg(0, 1) - 1, 0, rows_ - 1);
            cur_x_ = std::clamp(arg(1, 1) - 1, 0, cols_ - 1);
            wrap_pending_ = false;
            break;
        case 'I': {  // CHT: forward tabs
            const int n = arg(0, 1);
            for (int i = 0; i < n; ++i) {
                cur_x_ = std::min(cols_ - 1, ((cur_x_ / 8) + 1) * 8);
            }
            break;
        }
        case 'J': erase_in_display(params.empty() ? 0 : params.back()); break;
        case 'K': erase_in_line(params.empty() ? 0 : params.back(), cur_y_); break;
        case 'L': insert_lines(arg(0, 1)); break;
        case 'M': delete_lines(arg(0, 1)); break;
        case 'P': {  // DCH: delete characters
            const int n = std::min(arg(0, 1), cols_ - cur_x_);
            auto& line = current().grid[static_cast<std::size_t>(cur_y_)];
            for (int c = cur_x_; c + n < cols_; ++c) line[c] = line[c + n];
            for (int c = std::max(cur_x_, cols_ - n); c < cols_; ++c) line[c] = blank_cell();
            break;
        }
        case 'S': scroll_region_up(arg(0, 1)); break;
        case 'T': scroll_region_down(arg(0, 1)); break;
        case 'X': {  // ECH: erase n characters without moving
            const int n = std::min(arg(0, 1), cols_ - cur_x_);
            auto& line = current().grid[static_cast<std::size_t>(cur_y_)];
            for (int c = cur_x_; c < std::min(cur_x_ + n, cols_); ++c) line[c] = blank_cell();
            break;
        }
        case 'Z': {  // CBT: backward tab stops
            const int n = std::max(1, arg(0, 1));
            for (int i = 0; i < n && cur_x_ > 0; ++i) {
                cur_x_ = ((cur_x_ - 1) / 8) * 8;
            }
            break;
        }
        case 'b': break;  // REP: repeat last graphic char; rarely needed
        case 'c': break;  // DA: we do not answer device attributes
        case 'd':
            cur_y_ = std::clamp(arg(0, 1) - 1, 0, rows_ - 1);
            wrap_pending_ = false;
            break;
        case 'h':
        case 'l':
            // Non-private set/reset mode: nothing we honour.
            break;
        case 'm': handle_sgr(params); break;
        case 'r': {  // DECSTBM
            const int top = arg(0, 1) - 1;
            const int bottom = arg(1, rows_) - 1;
            if (top >= 0 && bottom < rows_ && top < bottom) {
                scroll_top_ = top;
                scroll_bottom_ = bottom;
                cur_x_ = 0;
                cur_y_ = top;
                wrap_pending_ = false;
            }
            break;
        }
        case 't':
            if (!params.empty() && params.front() == 16) pending_cellsize_query_ = true;
            break;  // CSI 16 t: Zellgroesse in Pixel (Antwort der App)
        case 's': save_cursor(); break;  // SCOSC
        case 'u': restore_cursor(); break;  // SCORC
        default: break;
    }
    (void)raw;
}

inline void VtScreen::feed(const char* data, std::size_t len) {
    for (std::size_t i = 0; i < len; ++i) {
        const unsigned char uch = static_cast<unsigned char>(data[i]);

        // Incremental UTF-8 decoding on the ground state; sequences split
        // across PTY reads reassemble instead of turning into U+FFFD pairs.
        if (state_ == State::Ground && uch >= 0x80) {
            if (utf8_need_ == 0) {
                if ((uch & 0xE0) == 0xC0) { utf8_acc_ = uch & 0x1F; utf8_need_ = 1; }
                else if ((uch & 0xF0) == 0xE0) { utf8_acc_ = uch & 0x0F; utf8_need_ = 2; }
                else if ((uch & 0xF8) == 0xF0) { utf8_acc_ = uch & 0x07; utf8_need_ = 3; }
                else { put_char(0xFFFD); }
                continue;
            }
            if ((uch & 0xC0) != 0x80) {
                // Broken continuation: emit a replacement and restart decoding
                // with this byte instead of reprocessing it.
                utf8_acc_ = 0;
                utf8_need_ = 0;
                if ((uch & 0xE0) == 0xC0) { utf8_acc_ = uch & 0x1F; utf8_need_ = 1; }
                else if ((uch & 0xF0) == 0xE0) { utf8_acc_ = uch & 0x0F; utf8_need_ = 2; }
                else if ((uch & 0xF8) == 0xF0) { utf8_acc_ = uch & 0x07; utf8_need_ = 3; }
                else put_char(0xFFFD);
                continue;
            }
            utf8_acc_ = (utf8_acc_ << 6) | (uch & 0x3F);
            if (--utf8_need_ == 0) put_char(utf8_acc_);
            continue;
        }
        if (state_ == State::Ground && uch < 0x80 && utf8_need_ != 0) {
            // Control byte inside a sequence: give up on the sequence.
            utf8_acc_ = 0;
            utf8_need_ = 0;
        }

        switch (state_) {
            case State::Ground:
                switch (uch) {
                    case 0x1B: state_ = State::Esc; break;
                    case '\r': cur_x_ = 0; wrap_pending_ = false; break;
                    case '\n':
                    case 0x0B:
                    case 0x0C: linefeed(); break;
                    case '\b':
                        if (cur_x_ > 0) --cur_x_;
                        wrap_pending_ = false;
                        break;
                    case '\t': {
                        cur_x_ = std::min(cols_ - 1, ((cur_x_ / 8) + 1) * 8);
                        wrap_pending_ = false;
                        break;
                    }
                    case 0x07: break;  // BEL: silent
                    case 0x0E:
                    case 0x0F: break;  // SO/SI: charset switching unused
                    default:
                        if (uch >= 0x20) put_char(uch);
                        break;
                }
                break;

            case State::Esc:
                if (uch == '[') {
                    state_ = State::Csi;
                    csi_params_.clear();
                    csi_raw_.clear();
                    csi_private_ = false;
                    csi_intermediate_ = 0;
                } else if (uch == ']') {
                    state_ = State::Osc;
                    osc_buf_.clear();
                } else if (uch == '_') {
                    state_ = State::Apc;
                    apc_buf_.clear();
                } else if (uch >= 0x20 && uch <= 0x2F) {
                    state_ = State::EscIntermediate;
                } else {
                    handle_esc(static_cast<char>(uch));
                    state_ = State::Ground;
                }
                break;

            case State::EscIntermediate:
                if (uch >= 0x40 && uch <= 0x7E) {
                    handle_esc(static_cast<char>(uch));  // two-byte ESC sequences
                    state_ = State::Ground;
                } else if (uch < 0x20 || uch > 0x2F) {
                    state_ = State::Ground;  // not an intermediate: resynchronise
                }
                break;

            case State::Csi:
                if (uch >= 0x40 && uch <= 0x7E) {
                    handle_csi(static_cast<char>(uch), csi_params_, csi_raw_, csi_private_,
                               csi_intermediate_);
                    state_ = State::Ground;
                } else if (uch >= '0' && uch <= '9') {
                    if (csi_raw_.empty() || csi_raw_.back() == ';' || csi_raw_.back() == ':') {
                        csi_params_.push_back(0);
                    }
                    if (!csi_params_.empty()) {
                        csi_params_.back() = csi_params_.back() * 10 + (uch - '0');
                    }
                    if (csi_params_.size() > 32) csi_params_.resize(32);
                    csi_raw_.push_back(static_cast<char>(uch));
                } else if (uch == ';' || uch == ':') {
                    csi_raw_.push_back(static_cast<char>(uch));
                } else if (uch >= 0x20 && uch <= 0x2F) {
                    csi_intermediate_ = static_cast<char>(uch);
                } else if (uch == '?' || uch == '>' || uch == '=' || uch == '<') {
                    csi_private_ = true;
                } else {
                    state_ = State::Ground;  // malformed: resynchronise
                }
                break;

            case State::Osc:
                if (uch == 0x07) {
                    osc_done();
                } else if (uch == 0x1B) {
                    state_ = State::OscEsc;
                } else if (osc_buf_.size() < 512) {
                    osc_buf_.push_back(static_cast<char>(uch));
                } else {
                    state_ = State::Ground;  // overlong OSC: drop it
                }
                break;

            case State::OscEsc:
                if (uch == '\\') {
                    osc_done();
                    state_ = State::Ground;
                } else {
                    // Not an OSC terminator: abandon the OSC silently.
                    osc_buf_.clear();
                    state_ = State::Ground;
                    if (uch == '[') {
                        state_ = State::Csi;
                        csi_params_.clear();
                        csi_raw_.clear();
                        csi_private_ = false;
                        csi_intermediate_ = 0;
                    }
                }
                break;

            case State::Apc:
                if (uch == 0x1B) {
                    state_ = State::ApcEsc;
                } else if (apc_buf_.size() < (6u << 20)) {
                    apc_buf_.push_back(static_cast<char>(uch));
                } else {
                    state_ = State::Ground;  // uebergrosses APC: verwerfen
                }
                break;

            case State::ApcEsc:
                if (uch == '\\') {
                    apc_done();
                    state_ = State::Ground;
                } else {
                    apc_buf_.clear();
                    state_ = State::Ground;
                    if (uch == '[') {
                        state_ = State::Csi;
                        csi_params_.clear();
                        csi_raw_.clear();
                        csi_private_ = false;
                        csi_intermediate_ = 0;
                    }
                }
                break;
        }
    }
}

inline void VtScreen::osc_done() {
    // OSC 0 and OSC 2 both set the window title.
    if (osc_buf_.size() >= 2 && (osc_buf_[0] == '0' || osc_buf_[0] == '2') &&
        osc_buf_[1] == ';') {
        set_title(osc_buf_.substr(2));
    }
    // OSC 10;? / 11;? ask for the default fg/bg: the renderer answers.
    if (osc_buf_ == "10;?") pending_color_query_ = 10;
    else if (osc_buf_ == "11;?") pending_color_query_ = 11;
    // OSC 52 ; <selection> ; <base64 ST/BEL> — nur Schreiben; "?" (Lesen)
    // wird ignoriert, damit Remote-Seiten nicht die Zwischenablage lesen.
    if (osc_buf_.rfind("52;", 0) == 0 && osc_buf_.size() > 3) {
        const size_t sep = osc_buf_.find(';', 3);
        if (sep != std::string::npos) {
            const std::string sel = osc_buf_.substr(3, sep - 3);
            const std::string b64 = osc_buf_.substr(sep + 1);
            if (!b64.empty() && b64 != "?" && (sel.find('c') != std::string::npos || sel.empty())) {
                pending_osc52_ = b64;
            }
        }
    }
    osc_buf_.clear();
    state_ = State::Ground;
}

// Base64 (RFC 4648) — im VT-Layer ohne Qt, fuer Kitty-Grafik-Payloads.
inline int b64_value(unsigned char c) noexcept {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

inline void VtScreen::apc_done() {
    // Kitty-Grafik: APC mit G-Kopf, Schluessel/Werte und Base64-Payload.
    if (apc_buf_.empty() || apc_buf_[0] != 'G') { apc_buf_.clear(); return; }
    const size_t semi = apc_buf_.find(';');
    const std::string ctrl = (semi == std::string::npos) ? apc_buf_.substr(1)
                                                         : apc_buf_.substr(1, semi - 1);
    std::string payload;
    if (semi != std::string::npos) payload = apc_buf_.substr(semi + 1);
    apc_buf_.clear();

    char action = 't';
    int fmt = 32, w = 0, h = 0, id = 0, cols = 0, rows = 0, more = 0, quiet = 0;
    {
        size_t pos = 0;
        while (pos < ctrl.size()) {
            const size_t comma = ctrl.find(',', pos);
            const std::string kv = (comma == std::string::npos)
                ? ctrl.substr(pos) : ctrl.substr(pos, comma - pos);
            pos = (comma == std::string::npos) ? ctrl.size() : comma + 1;
            const size_t eq = kv.find('=');
            if (eq == std::string::npos || kv.size() < eq + 1) continue;
            const std::string key = kv.substr(0, eq);
            const std::string val = kv.substr(eq + 1);
            const int num = std::atoi(val.c_str());
            if (key == "a") action = val.empty() ? 't' : val[0];
            else if (key == "f") fmt = num;
            else if (key == "s") w = num;
            else if (key == "v") h = num;
            else if (key == "i") id = num;
            else if (key == "c") cols = num;
            else if (key == "r") rows = num;
            else if (key == "m") more = num;
            else if (key == "q") quiet = num;
        }
    }

    if (action == 'q') {
        if (quiet < 2) { pending_kitty_ack_ = true; kitty_ack_id_ = id; }
        return;
    }
    if (action == 't' || action == 'T' || action == 'f') {
        // Chunk-Akkumulation VOR der Validierung: Folgetranchen tragen nur
        // m (und q) — der Kitty-Spec nach haben sie kein s/v mehr.
        std::vector<unsigned char> raw;
        raw.reserve(payload.size() / 4 * 3 + 3);
        int acc = 0, bits = 0;
        for (const char ch : payload) {
            if (ch == '=') break;
            const int v = b64_value(static_cast<unsigned char>(ch));
            if (v < 0) continue;
            acc = (acc << 6) | v;
            bits += 6;
            if (bits >= 8) {
                bits -= 8;
                raw.push_back(static_cast<unsigned char>((acc >> bits) & 0xFF));
            }
        }
        auto& chunk_acc = kitty_chunk_;
        if (more == 1) {
            if (chunk_acc.empty()) {
                if (fmt != 32 || w <= 0 || h <= 0) return;  // erster Chunk muss
                kitty_chunk_w_ = w; kitty_chunk_h_ = h; kitty_chunk_id_ = id;
            }
            chunk_acc.insert(chunk_acc.end(), raw.begin(), raw.end());
            return;
        }
        std::vector<unsigned char> full;
        int fw = w, fh = h, fid = id;
        if (!chunk_acc.empty()) {
            chunk_acc.insert(chunk_acc.end(), raw.begin(), raw.end());
            full = std::move(chunk_acc);
            chunk_acc.clear();
            fw = kitty_chunk_w_; fh = kitty_chunk_h_; fid = kitty_chunk_id_;
            kitty_chunk_w_ = kitty_chunk_h_ = kitty_chunk_id_ = 0;
        } else {
            if (fmt != 32 || w <= 0 || h <= 0) {
                if (quiet < 1) { pending_kitty_ack_ = true; kitty_ack_id_ = id; }  // Fehlerantwort
                return;
            }
            full = std::move(raw);
        }
        const size_t need = static_cast<size_t>(fw) * static_cast<size_t>(fh) * 4u;
        if (full.size() < need) return;
        full.resize(need);
        // Slot: erstes freies, sonst id-Match, sonst neuer (max 8)
        int slot = -1;
        for (size_t k = 0; k < kitty_images_.size(); ++k) {
            if (kitty_images_[k].rgba.empty()) { slot = static_cast<int>(k); break; }
        }
        if (slot < 0) {
            for (size_t k = 0; k < kitty_images_.size(); ++k) {
                if (id != 0 && kitty_images_[k].w == fw && kitty_images_[k].h == fh) {
                    slot = static_cast<int>(k); break;
                }
            }
        }
        if (slot < 0) {
            if (kitty_images_.size() < 8) kitty_images_.emplace_back();
            else slot = 0;
            if (slot < 0) slot = static_cast<int>(kitty_images_.size() - 1);
        }
        kitty_images_[static_cast<size_t>(slot)] = KittyImageData{std::move(full), fw, fh, fid};
        if (quiet < 2) { pending_kitty_ack_ = true; kitty_ack_id_ = fid; }
        return;
    }
    if (action == 'p') {
        if (!alt_active_ && !kitty_images_.empty()) {
            const KittyImageData* img = nullptr;
            for (const auto& it : kitty_images_) {
                if (!it.rgba.empty()) { img = &it; break; }
            }
            if (img) {
                KittyPlacement pl;
                pl.id = id;
                pl.absRow = static_cast<int>(primary_.scrollback.size()) + cur_y_;
                pl.col = cur_x_;
                pl.cols = cols > 0 ? cols : 1;
                pl.rows = rows > 0 ? rows : 1;
                bool dup = false;
                for (const auto& ex : kitty_placements_) {
                    if (ex.id == pl.id && ex.absRow == pl.absRow && ex.col == pl.col
                        && ex.cols == pl.cols && ex.rows == pl.rows) { dup = true; break; }
                }
                if (!dup) {
                    kitty_placements_.push_back(pl);
                    if (kitty_placements_.size() > 32) {
                        kitty_placements_.erase(kitty_placements_.begin(),
                                                kitty_placements_.begin()
                                                    + static_cast<std::ptrdiff_t>(kitty_placements_.size() - 32));
                    }
                }
            }
        }
        return;
    }
    if (action == 'd') {
        // a=d,A=1: alles loeschen
        for (size_t pos = 0; pos < ctrl.size();) {
            const size_t comma = ctrl.find(',', pos);
            const std::string kv = (comma == std::string::npos) ? ctrl.substr(pos) : ctrl.substr(pos, comma - pos);
            pos = (comma == std::string::npos) ? ctrl.size() : comma + 1;
            const size_t eq = kv.find('=');
            if (eq != std::string::npos && kv.substr(0, eq) == "A") {
                kitty_images_.clear();
                kitty_placements_.clear();
            }
        }
        return;
    }
}

}  // namespace finn::term

#endif  // FINN_COMMON_TERMINAL_VT_HPP

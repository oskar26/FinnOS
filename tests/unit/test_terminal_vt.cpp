// Host tests for the Qt-free VT model in src/common/terminal_vt.hpp — the
// parser finn-terminal renders from. No display and no Qt involved.

#include "common/terminal_vt.hpp"

#include <cstdio>
#include <string>

namespace {

#define CHECK(condition)                                                   \
    do {                                                                   \
        if (!(condition)) {                                                \
            std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__,    \
                         __LINE__, #condition);                            \
            return false;                                                  \
        }                                                                  \
    } while (false)

using finn::term::Cell;
using finn::term::kAttrBold;
using finn::term::kAttrReverse;
using finn::term::kAttrUnderline;
using finn::term::VtColor;
using finn::term::VtScreen;

bool test_basic_printing_and_wrap() {
    VtScreen term(10, 3);
    term.feed("hello");
    CHECK(term.cursor_x() == 5);
    CHECK(term.at(0, 0).ch == 'h');
    CHECK(term.at(0, 4).ch == 'o');
    // Filling the line arms deferred wrap: the cursor stays on the last cell
    // until the next printable character arrives.
    term.feed("12345");
    CHECK(term.cursor_x() == 9);
    term.feed("x");
    CHECK(term.cursor_y() == 1);
    CHECK(term.cursor_x() == 1);
    CHECK(term.at(1, 0).ch == 'x');
    // \r\n moves without the wrap-pending of the previous line interfering.
    term.feed("\r\n");
    CHECK(term.cursor_y() == 2);
    CHECK(term.cursor_x() == 0);
    return true;
}

bool test_scrollback_and_clear() {
    VtScreen term(10, 3);
    for (int i = 0; i < 5; ++i) {
        term.feed("line " + std::to_string(i) + "\r\n");
    }
    CHECK(term.scrollback_size() >= 2);
    CHECK(term.at(0, 0).ch == 'l');  // "line 3" after five wrapped lines
    term.feed("\x1b[3J");  // clear screen + scrollback (Ctrl+Shift+K behaviour)
    CHECK(term.scrollback_size() == 0);
    return true;
}

bool test_cursor_movement_and_erasure() {
    VtScreen term(20, 5);
    term.feed("abcdefghijklmnop");
    CHECK(term.cursor_x() == 16);
    term.feed("\x1b[2D");  // CUB 2
    CHECK(term.cursor_x() == 14);
    term.feed("\x1b[K");  // erase to end of line
    CHECK(term.at(0, 14).ch == 0);
    CHECK(term.at(0, 13).ch == 'n');
    // CHA + VPA absolute positioning.
    term.feed("\x1b[3G\x1b[2d");
    CHECK(term.cursor_x() == 2);
    CHECK(term.cursor_y() == 1);
    // ED modes 0 and 1.
    term.feed("\x1b[1;1H\x1b[1;1Habc\x1b[1J");
    CHECK(term.at(0, 0).ch == 0);  // erased from start through cursor
    CHECK(term.cursor_y() == 0);
    return true;
}

bool test_sgr_colours_and_attributes() {
    VtScreen term(10, 2);
    term.feed("\x1b[1;31mAB\x1b[0mC");
    CHECK(term.at(0, 0).attrs & kAttrBold);
    CHECK(term.at(0, 0).fg == VtColor::indexed(1));
    CHECK(term.at(0, 2).attrs == 0);
    CHECK(term.at(0, 2).fg == VtColor::default_color());
    // 256-colour and truecolor forms, written as real glyphs.
    term.feed("\x1b[1;1H\x1b[38;5;196mA");
    CHECK(term.at(0, 0).fg == VtColor::indexed(196));
    term.feed("\x1b[1;2H\x1b[38;2;12;34;56mB");
    CHECK(term.at(0, 1).fg == VtColor::rgb(12, 34, 56));
    // Backgrounds, reverse, underline.
    term.feed("\x1b[1;3H\x1b[44;7;4mC");
    CHECK(term.at(0, 2).bg == VtColor::indexed(4));
    CHECK(term.at(0, 2).attrs & kAttrReverse);
    CHECK(term.at(0, 2).attrs & kAttrUnderline);
    // Back-colour erase: ECH keeps the current background.
    term.feed("\x1b[1;4H\x1b[41m\x1b[2X");
    CHECK(term.at(0, 3).bg == VtColor::indexed(1));
    return true;
}

bool test_scroll_region_and_alt_screen() {
    VtScreen term(10, 4);
    // DECSTBM to the bottom three rows; the row above the region never moves.
    term.feed("\x1b[2;4r\x1b[1;1Htop\x1b[4;1Hbottom");
    term.feed("\n");  // linefeed at the region bottom scrolls only the region
    CHECK(term.scrollback_size() == 0);  // region scrolling stays on screen
    CHECK(term.at(0, 0).ch == 't');      // top row untouched
    CHECK(term.at(2, 0).ch == 'b');      // 'bottom' scrolled up one row
    // Alternate screen: scrollback must not gain vim/less redraws, and the
    // primary content comes back after ?1049l.
    term.feed("\x1b[3J");  // clean slate
    term.feed("\x1b[?1049h");
    CHECK(term.alt_screen_active());
    term.feed("alternate");
    CHECK(term.at(0, 0).ch == 'a');
    term.feed("\x1b[?1049l");
    CHECK(!term.alt_screen_active());
    CHECK(term.at(0, 0).ch == 0);  // primary content restored, not 'a'
    return true;
}

bool test_insert_delete_lines_and_chars() {
    VtScreen term(10, 4);
    term.feed("AAAA\r\nBBBB\r\nCCCC\r\nDDDD");
    term.feed("\x1b[1;1H\x1b[2L");  // insert two blank lines at the top
    CHECK(term.at(0, 0).ch == 0);
    CHECK(term.at(2, 0).ch == 'A');
    CHECK(term.at(3, 0).ch == 'B');  // pushed out of the screen
    term.feed("\x1b[1;1H\x1b[2M");   // delete them again
    CHECK(term.at(0, 0).ch == 'A');
    term.feed("\x1b[2;2H\x1b[2X");   // erase two characters under the cursor
    CHECK(term.at(1, 1).ch == 0);
    CHECK(term.at(1, 0).ch == 'B');
    return true;
}

bool test_saved_cursor_and_utf8_across_reads() {
    VtScreen term(20, 4);
    term.feed("\x1b[2;5H" "\x1b" "7");
    term.feed("\x1b[4;1Hmoved");
    term.feed("\x1b" "8");
    CHECK(term.cursor_x() == 4);
    CHECK(term.cursor_y() == 1);
    // A multibyte character split across two feed() calls (PTY boundary).
    term.feed("\x1b[1;1H");
    term.feed("\xC3");
    term.feed("\xA4");
    CHECK(term.at(0, 0).ch == 0xE4);  // ä
    // An emoji (surrogate range in UTF-16, single code point here).
    term.feed("\xF0\x9F\x98\x80");
    CHECK(term.at(0, 1).ch == 0x1F600);
    // Odd truncation right before a control byte must not desynchronise.
    term.feed("\xC3");
    term.feed("x");
    CHECK(term.at(0, 2).ch == 'x');
    return true;
}

bool test_modes_title_and_paste() {
    VtScreen term(10, 3);
    term.feed("\x1b[?25l");  // hide cursor (pacman progress bars do this)
    CHECK(!term.cursor_visible());
    term.feed("\x1b[?25h");
    CHECK(term.cursor_visible());
    term.feed("\x1b[?1h");  // application cursor keys
    CHECK(term.app_cursor_keys());
    term.feed("\x1b[?2004h");  // bracketed paste
    CHECK(term.bracketed_paste());
    term.feed("\x1b]0;finn shell\x07");
    CHECK(term.title() == "finn shell");
    term.feed("\x1b]2;other title" "\x1b" "\\");  // ST-terminated OSC
    CHECK(term.title() == "other title");
    return true;
}

bool test_bell_and_controls_do_not_print() {
    VtScreen term(10, 3);
    term.feed("\a" "\x7f" "\r\n" "\n" "\x0b" "\x0c" "AB");
    CHECK(term.at(2, 0).ch == 'A');
    CHECK(term.at(2, 1).ch == 'B');
    return true;
}

}  // namespace

int main() {
    struct Named {
        const char* name;
        bool (*fn)();
    };
    const Named tests[] = {
        {"printing_and_wrap", test_basic_printing_and_wrap},
        {"scrollback_and_clear", test_scrollback_and_clear},
        {"cursor_movement_and_erasure", test_cursor_movement_and_erasure},
        {"sgr_colours_and_attributes", test_sgr_colours_and_attributes},
        {"scroll_region_and_alt_screen", test_scroll_region_and_alt_screen},
        {"insert_delete_lines_and_chars", test_insert_delete_lines_and_chars},
        {"saved_cursor_and_utf8_across_reads", test_saved_cursor_and_utf8_across_reads},
        {"modes_title_and_paste", test_modes_title_and_paste},
        {"bell_and_controls_do_not_print", test_bell_and_controls_do_not_print},
    };
    int failed = 0;
    for (const auto& t : tests) {
        if (!t.fn()) {
            std::fprintf(stderr, "FAIL %s\n", t.name);
            ++failed;
        } else {
            std::printf("ok   %s\n", t.name);
        }
    }
    if (failed == 0) std::printf("all terminal_vt tests passed\n");
    return failed == 0 ? 0 : 1;
}

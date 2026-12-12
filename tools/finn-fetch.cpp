// ============================================================================
// tools/finn-fetch.cpp — FinnOS System Fetch · Edition 2 (Ultra / Live)
// Lizenz: MIT (Finn-Technologies / FinnOS)
// Abhängigkeiten: Keine (reine C++20 STL + POSIX/Linux /proc, /sys, termios)
//
//   1. Perzeptuelle OKLab-Farbengine für strahlende Verläufe, AA & Glanzlichter
//   2. 2-Phasen-Pipeline:
//        Phase A — 340 ms gestaffelter Bloom + Braille-Resolve + Hex-Decode
//        Phase B — Ruhige 24-FPS-Live-Idle-Animation (Polar-Prism-Sweep alle
//                  3,6 s, phasenverschobener Rim-Glow, ±4,5° Stern-Oszillation,
//                  pulsierender Wayland-Punkt, Block-Balken-Shimmer ▓▓▒░)
//   3. Echtzeit-Telemetrie (500-ms-Takt): /proc/stat CPU-Delta + 8-Spalten
//      Braille-Sparkline (⣀⣤⣶⣿), CPU-Temp, Live-RAM & Uptime-Sekunden
//   4. Echtes Front/Back-Buffer-Zell-Diffing + DEC Mode 2026 (meist <1.8 KB/f)
//   5. Interaktive Hotkeys im Idle (RAII termios + poll):
//        [1-7] Theme   [s] Shader (▀▄█ / ▘▟ / ⣿)   [r] Replay
//        [p]   Pause   [q / Enter / Esc]           Sauber mit Ruheframe beenden
//   6. Responsives TIOCGWINSZ + SIGWINCH Layout (nebeneinander / gestapelt)
// ============================================================================

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <dirent.h>
#include <fstream>
#include <filesystem>
#include <optional>
#include <poll.h>
#include <pwd.h>
#include <string>
#include <string_view>
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <termios.h>
#include <thread>
#include <unistd.h>
#include <climits>
#include <vector>

namespace finn::ultra {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

struct RGB {
    uint8_t r{0}, g{0}, b{0};
    constexpr bool operator==(const RGB&) const = default;
};

struct OKLab {
    float L{0.0f}, a{0.0f}, b{0.0f};
};

enum class ColorDepth { TrueColor, Ansi256, Ansi16, NoColor };
enum class ShaderMode { HalfBlock, Quadrant, Braille };

struct Theme {
    std::string_view id;
    std::string_view label;
    RGB defaultBg;
    RGB fg;
    RGB muted;
    RGB subtle;
    RGB borderGlow;
    RGB accent;
    RGB ok;
    RGB warn;
    RGB hot;
    std::array<RGB, 4> shapes; // 0: Quadrat, 1: Kreis, 2: Stern, 3: Raute
    std::array<RGB, 8> swatches;
    bool isLight{false};
    bool perShapeColor{true};
    bool custom{false};        // Hacker: Matrix-Regen + Monochrom
};

// 7 kuratierte FinnOS-Farbschemata (Taste 1..7 im Idle umschaltbar): der
// FinnOS-Standard plus die Themes, nach denen die Community wirklich sucht
// (Dracula, Nord, Gruvbox, Tokyo Night, Solarized Light) und der
// grüne Phosphor-Hacker mit eigenem Fetch.
constexpr std::array<Theme, 7> kThemes{{
    // [1] FinnOS — Ultra-Standard (OKLab-abgestimmtes 4-Formen-Quartett)
    Theme{
        .id = "finnos",
        .label = "FinnOS",
        .defaultBg = {9, 14, 22},       // #090E16
        .fg = {234, 241, 249},          // #EAF1F9
        .muted = {132, 151, 175},       // #8497AF
        .subtle = {52, 67, 88},         // #344358
        .borderGlow = {88, 128, 168},   // #5880A8
        .accent = {76, 210, 255},       // #4CD2FF
        .ok = {60, 230, 168},           // #3CE6A8
        .warn = {255, 200, 87},         // #FFC857
        .hot = {255, 110, 145},         // #FF6E91
        .shapes = {{{76, 210, 255}, {60, 230, 168}, {255, 200, 87}, {255, 110, 145}}},
        .swatches = {{
            {76, 210, 255}, {60, 230, 168}, {255, 200, 87}, {255, 110, 145},
            {142, 154, 255}, {56, 226, 213}, {255, 154, 98}, {230, 238, 248},
        }},
        .isLight = false,
        .perShapeColor = true,
    },
    // [2] Dracula — die meistgenutzte Community-Palette
    Theme{
        .id = "dracula",
        .label = "Dracula",
        .defaultBg = {40, 42, 54},      // #282A36
        .fg = {248, 248, 242},          // #F8F8F2
        .muted = {98, 114, 164},        // #6272A4
        .subtle = {68, 71, 90},         // #44475A
        .borderGlow = {98, 114, 164},
        .accent = {189, 147, 249},      // #BD93F9
        .ok = {80, 250, 123},           // #50FA7B
        .warn = {241, 250, 140},        // #F1FA8C
        .hot = {255, 121, 198},         // #FF79C6
        .shapes = {{{189, 147, 249}, {80, 250, 123}, {255, 184, 108}, {139, 233, 253}}},
        .swatches = {{
            {189, 147, 249}, {255, 121, 198}, {255, 85, 85}, {241, 250, 140},
            {80, 250, 123}, {139, 233, 253}, {68, 71, 90}, {248, 248, 242},
        }},
        .isLight = false,
        .perShapeColor = true,
    },
    // [3] Nord — kühles Polar-Blau
    Theme{
        .id = "nord",
        .label = "Nord",
        .defaultBg = {46, 52, 64},      // #2E3440
        .fg = {236, 239, 244},          // #ECEFF4
        .muted = {143, 188, 187},       // #8FBCBB
        .subtle = {59, 66, 82},         // #3B4252
        .borderGlow = {76, 86, 106},    // #4C566A
        .accent = {136, 192, 208},      // #88C0D0
        .ok = {163, 190, 140},          // #A3BE8C
        .warn = {235, 203, 139},        // #EBCB8B
        .hot = {191, 97, 106},          // #BF616A
        .shapes = {{{136, 192, 208}, {163, 190, 140}, {235, 203, 139}, {129, 161, 193}}},
        .swatches = {{
            {136, 192, 208}, {163, 190, 140}, {235, 203, 139}, {191, 97, 106},
            {180, 142, 173}, {129, 161, 193}, {94, 129, 172}, {236, 239, 244},
        }},
        .isLight = false,
        .perShapeColor = true,
    },
    // [4] Gruvbox Dark — warmes Retro-Palette
    Theme{
        .id = "gruvbox-dark",
        .label = "Gruvbox Dark",
        .defaultBg = {40, 40, 40},      // #282828
        .fg = {235, 219, 178},          // #EBDBB2
        .muted = {146, 131, 116},       // #928374
        .subtle = {80, 73, 69},         // #504945
        .borderGlow = {146, 131, 116},
        .accent = {250, 189, 47},       // #FABD2F
        .ok = {184, 187, 38},           // #B8BB26
        .warn = {254, 128, 25},         // #FE8019
        .hot = {251, 73, 52},           // #FB4934
        .shapes = {{{250, 189, 47}, {184, 187, 38}, {254, 128, 25}, {251, 73, 52}}},
        .swatches = {{
            {250, 189, 47}, {184, 187, 38}, {142, 192, 124}, {254, 128, 25},
            {251, 73, 52}, {212, 134, 155}, {131, 165, 152}, {235, 219, 178},
        }},
        .isLight = false,
        .perShapeColor = true,
    },
    // [5] Tokyo Night — Neon-Blau/Lila der VS-Code-Welt
    Theme{
        .id = "tokyo-night",
        .label = "Tokyo Night",
        .defaultBg = {26, 27, 38},      // #1A1B26
        .fg = {192, 202, 245},          // #C0CAF5
        .muted = {65, 72, 104},         // #414868
        .subtle = {54, 59, 88},         // #363B54
        .borderGlow = {65, 72, 104},
        .accent = {122, 162, 247},      // #7AA2F7
        .ok = {158, 206, 106},          // #9ECE6A
        .warn = {224, 175, 104},        // #E0AF68
        .hot = {247, 118, 142},         // #F7768E
        .shapes = {{{122, 162, 247}, {158, 206, 106}, {224, 175, 104}, {187, 154, 247}}},
        .swatches = {{
            {122, 162, 247}, {187, 154, 247}, {247, 118, 142}, {224, 175, 104},
            {158, 206, 106}, {125, 207, 255}, {65, 72, 104}, {192, 202, 245},
        }},
        .isLight = false,
        .perShapeColor = true,
    },
    // [6] Solarized Light — der klassische helle Favorit
    Theme{
        .id = "solarized-light",
        .label = "Solarized Light",
        .defaultBg = {253, 246, 227},   // #FDF6E3
        .fg = {88, 110, 117},           // #586E75
        .muted = {131, 148, 150},       // #839496
        .subtle = {238, 232, 213},      // #EEE8D5
        .borderGlow = {147, 161, 161},
        .accent = {38, 139, 210},       // #268BD2
        .ok = {133, 153, 0},            // #859900
        .warn = {181, 137, 0},          // #B58900
        .hot = {211, 54, 130},          // #D33682
        .shapes = {{{38, 139, 210}, {133, 153, 0}, {181, 137, 0}, {211, 54, 130}}},
        .swatches = {{
            {38, 139, 210}, {133, 153, 0}, {181, 137, 0}, {203, 75, 22},
            {211, 54, 130}, {108, 113, 196}, {42, 161, 152}, {88, 110, 117},
        }},
        .isLight = true,
        .perShapeColor = true,
    },
    // [7] Hacker — grüner Phosphor, Monochrom, Matrix-Regen
    Theme{
        .id = "hacker",
        .label = "Hacker",
        .defaultBg = {5, 8, 5},         // #050805
        .fg = {51, 255, 102},           // #33FF66
        .muted = {26, 102, 26},         // #1A661A
        .subtle = {10, 31, 10},         // #0A1F0A
        .borderGlow = {0, 191, 51},     // #00BF33
        .accent = {51, 255, 102},
        .ok = {102, 255, 153},
        .warn = {51, 255, 102},
        .hot = {153, 255, 153},
        .shapes = {{{51, 255, 102}, {51, 255, 102}, {102, 255, 153}, {51, 255, 102}}},
        .swatches = {{
            {5, 20, 5}, {10, 40, 10}, {16, 64, 16}, {26, 102, 26},
            {38, 140, 38}, {51, 179, 51}, {51, 255, 102}, {153, 255, 153},
        }},
        .isLight = false,
        .perShapeColor = false,
        .custom = true,
    },
}};

// Nutzer-Themes: gleiche Konf-Dateien wie das Terminal
// (~/.config/finn/terminal-themes/*.conf). Werden nach den Built-ins geladen
// und per Name (label) gefunden.
bool parseHex(std::string_view hex, RGB& out) noexcept;
static std::vector<std::string> g_userThemeNames; // besitzt die label-Strings

static std::vector<Theme> loadUserThemes() {
    std::vector<Theme> out;
    const char* home = std::getenv("HOME");
    if (!home || !*home) return out;
    const std::string dirPath = std::string(home) + "/.config/finn/terminal-themes";
    DIR* d = ::opendir(dirPath.c_str());
    if (!d) return out;
    while (struct dirent* e = ::readdir(d)) {
        const std::string fn = e->d_name;
        if (fn.size() < 6 || fn.substr(fn.size() - 5) != ".conf") continue;
        std::ifstream f(dirPath + "/" + fn);
        if (!f) continue;
        Theme th{};
        th.perShapeColor = true;
        bool hasName = false, hasBg = false, hasFg = false;
        RGB normal[8];
        bool hasNormal[8] = {};
        std::string line;
        auto hexLine = [&](const std::string& v, RGB& c) {
            RGB r{};
            if (parseHex(v.rfind('#', 0) == 0 ? v : "#" + v, r)) { c = r; return true; }
            return false;
        };
        while (std::getline(f, line)) {
            const auto trim = [](std::string t) {
                const auto a = t.find_first_not_of(" \t\r");
                if (a == std::string::npos) return std::string();
                const auto b = t.find_last_not_of(" \t\r");
                return t.substr(a, b - a + 1);
            };
            line = trim(line);
            if (line.empty() || line[0] == '#') continue;
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = trim(line.substr(0, eq));
            const std::string val = trim(line.substr(eq + 1));
            if (key == "name") {
                g_userThemeNames.push_back(val);
                th.label = g_userThemeNames.back();
                hasName = true;
            }
            else if (key == "bg") { hasBg = hexLine(val, th.defaultBg); }
            else if (key == "fg") { hasFg = hexLine(val, th.fg); }
            else if (key == "muted") { hexLine(val, th.muted); }
            else if (key == "subtle") { hexLine(val, th.subtle); }
            else if (key == "border") { hexLine(val, th.borderGlow); }
            else if (key == "accent") { hexLine(val, th.accent); }
            else if (key == "ok") { hexLine(val, th.ok); }
            else if (key == "warn") { hexLine(val, th.warn); }
            else if (key == "hot") { hexLine(val, th.hot); }
            else if (key.rfind("normal", 0) == 0 || key.rfind("bright", 0) == 0) {
                // Liste: comma-getrennt
                size_t i = 0, pos = 0;
                while (pos <= val.size()) {
                    const auto comma = val.find(',', pos);
                    const std::string part = trim(val.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos));
                    RGB c{};
                    if (!part.empty() && hexLine(part, c)) {
                        if (key == "normal" && i < 8) { normal[i] = c; hasNormal[i] = true; }
                        if (key == "bright" && i < 8) th.swatches[i] = c;
                    }
                    if (comma == std::string::npos) break;
                    pos = comma + 1; ++i;
                }
            }
        }
        if (!hasName || !hasBg || !hasFg) continue;
        th.id = th.label; // Nutzer-Theme: id == label
        const float lum = 0.2126f * th.defaultBg.r + 0.7152f * th.defaultBg.g + 0.0722f * th.defaultBg.b;
        th.isLight = lum > 140.0f;
        bool all = true;
        for (int i = 0; i < 8; ++i) if (!hasNormal[i]) all = false;
        if (all) {
            th.shapes = {{th.accent, th.ok, th.warn, th.hot}};
            for (int i = 0; i < 8; ++i) th.swatches[i] = normal[i];
        }
        if (th.muted.r == 0 && th.muted.g == 0 && th.muted.b == 0) {
            th.muted = RGB{uint8_t(th.fg.r * 0.55f), uint8_t(th.fg.g * 0.55f), uint8_t(th.fg.b * 0.55f)};
        }
        if (th.subtle.r == 0 && th.subtle.g == 0 && th.subtle.b == 0) {
            th.subtle = RGB{uint8_t(th.defaultBg.r * 2 > 255 ? 255 : th.defaultBg.r * 2 + 20),
                            uint8_t(th.defaultBg.g * 2 > 255 ? 255 : th.defaultBg.g * 2 + 20),
                            uint8_t(th.defaultBg.b * 2 > 255 ? 255 : th.defaultBg.b * 2 + 20)};
        }
        if (th.borderGlow.r == 0 && th.borderGlow.g == 0 && th.borderGlow.b == 0) th.borderGlow = th.accent;
        out.push_back(th);
    }
    ::closedir(d);
    return out;
}

// Geteilte Fetch-Konfiguration (~/.config/finn/fetch.conf): Regen-Stufe und
// Shader werden vom Darstellungs-Panel gesetzt, Hotkeys schreiben zurück und
// laufende Fetches folgen der Datei live.
static std::string fetchConfPath() noexcept {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    std::string base = (xdg && *xdg) ? xdg : "";
    if (base.empty()) {
        const char* home = std::getenv("HOME");
        base = (home && *home) ? std::string(home) + "/.config" : "";
    }
    if (base.empty()) return {};
    return base + "/finn/fetch.conf";
}

static int shaderOrdinal(ShaderMode m) noexcept {
    return m == ShaderMode::Quadrant ? 1 : m == ShaderMode::Braille ? 2 : 0;
}

struct FetchConf {
    int rain = -1;   // -1 = nicht in der Datei
    int shader = -1; // 0 half, 1 quad, 2 braille
    int logo = -1;   // 0 = ascii, 1 = bild (Kitty-Grafik)
};

static FetchConf readFetchConf() noexcept {
    FetchConf out;
    const std::string path = fetchConfPath();
    if (path.empty()) return out;
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto trim = [](std::string v) {
            const auto a = v.find_first_not_of(" \t\r");
            if (a == std::string::npos) return std::string();
            return v.substr(a, v.find_last_not_of(" \t\r") - a + 1);
        };
        const std::string k = trim(line.substr(0, eq));
        const std::string v = trim(line.substr(eq + 1));
        try {
            if (k == "rain") out.rain = std::clamp(std::stoi(v), 0, 2);
            else if (k == "shader") {
                out.shader = v == "quad" ? 1 : v == "braille" ? 2 : 0;
            } else if (k == "logo") {
                out.logo = (v == "image" || v == "1" || v == "true") ? 1
                         : (v == "ascii" || v == "0" || v == "false") ? 0 : -1;
            }
        } catch (...) {}
    }
    return out;
}

static void writeFetchConf(int rain, int shader) noexcept {
    const std::string path = fetchConfPath();
    if (path.empty()) return;
    std::ifstream in(path);
    std::vector<std::string> lines;
    std::string line;
    bool hasRain = false, hasShader = false;
    const std::string rainLine = "rain=" + std::to_string(std::clamp(rain, 0, 2));
    const std::string shaderLine = std::string("shader=") + (shader == 1 ? "quad" : shader == 2 ? "braille" : "half");
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        std::string k = eq == std::string::npos ? line : line.substr(0, eq);
        const auto a = k.find_first_not_of(" \t\r");
        k = a == std::string::npos ? k : k.substr(a, k.find_last_not_of(" \t\r") - a + 1);
        if (k == "rain") { line = rainLine; hasRain = true; }
        else if (k == "shader") { line = shaderLine; hasShader = true; }
        lines.push_back(line);
    }
    in.close();
    if (!hasRain) lines.push_back(rainLine);
    if (!hasShader) lines.push_back(shaderLine);
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    for (const auto& l : lines) out << l << '\n';
}

// Aktuelles Terminal-Schema (finn-terminal schreibt bei jedem Wechsel den
// Scheme-Namen in diese Datei — der laufende Fetch folgt live).
static std::string readPublishedTheme() {
    const char* xdg = std::getenv("XDG_RUNTIME_DIR");
    std::string path = (xdg && *xdg)
        ? std::string(xdg) + "/finn/terminal-theme"
        : std::string(std::getenv("HOME") ? std::getenv("HOME") : "") + "/.cache/finn/terminal-theme";
    std::ifstream f(path);
    std::string line;
    if (f.good() && std::getline(f, line)) {
        const auto a = line.find_first_not_of(" \t\r");
        if (a == std::string::npos) return {};
        return line.substr(a, line.find_last_not_of(" \t\r") - a + 1);
    }
    return {};
}

// Gesamte Theme-Liste: Built-ins + Nutzer-Themes (Reihenfolge = Hotkey-Reihenfolge).
static const std::vector<Theme>& allThemes() {
    static const std::vector<Theme> kAll = [] {
        std::vector<Theme> v(kThemes.begin(), kThemes.end());
        for (auto& t : loadUserThemes()) v.push_back(t);
        // Kontrast-Hebung: Labels/Fusszeilen müssen auf jedem Hintergrund
        // lesbar bleiben (Beschwerde: Schrift teils kaum erkennbar).
        const auto lift = [](RGB c, float f) {
            return RGB{uint8_t(std::min(255.0f, c.r * f)),
                       uint8_t(std::min(255.0f, c.g * f)),
                       uint8_t(std::min(255.0f, c.b * f))};
        };
        for (auto& t : v) {
            if (!t.isLight) {
                t.muted = lift(t.muted, 1.22f);
                t.subtle = lift(t.subtle, 1.30f);
            }
        }
        return v;
    }();
    return kAll;
}

struct Config {
    int logoCols = 28;
    int ssaa = 4;
    int resolveMs = 340;
    int idleFps = 24;
    double idleMaxSecs = 0.0; // 0 = läuft bis q / Esc / Enter / Ctrl-C
    bool animate = true;
    bool idle = true;
    bool edgeSharpen = true;
    bool showBars = true;
    bool showSwatches = true;
    bool showHints = true;
    bool probeOsc11 = true;
    bool bench = false;
    bool quietIdle = false; // Idle ohne Tastenabfrage (Auto-Banner)
    size_t themeIdx = 0; // FinnOS (Standard)
    int rainLevel = 0;   // 0 = aus, 1 = dezent, 2 = stark (Taste [m]); Hacker-Theme: immer an
    ShaderMode shader = ShaderMode::HalfBlock;
    bool bgTrusted = false; // OSC-11-Probe erfolgreich: cell.bg ist sicher nutzbar
    bool logoImage = true;  // Logo als echtes Bild (Kitty-Grafik) statt Glyphen
    ColorDepth depth = ColorDepth::TrueColor;
    std::optional<RGB> bgOverride;
};

static volatile sig_atomic_t gStop = 0;
static volatile sig_atomic_t gResized = 0;
void onStopSignal(int) noexcept { gStop = 1; }
void onWinchSignal(int) noexcept { gResized = 1; }

inline float clampf(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float smoothstep(float e0, float e1, float x) noexcept {
    const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float easeOutCubic(float t) noexcept {
    const float u = 1.0f - clampf(t, 0.0f, 1.0f);
    return 1.0f - u * u * u;
}

inline float easeOutBack(float t, float overshoot = 0.72f) noexcept {
    const float x = clampf(t, 0.0f, 1.0f) - 1.0f;
    return 1.0f + (overshoot + 1.0f) * x * x * x + overshoot * x * x;
}

inline float hash01(int a, int b, int seed) noexcept {
    uint32_t n = static_cast<uint32_t>(a) * 374761393u
               + static_cast<uint32_t>(b) * 668265263u
               + static_cast<uint32_t>(seed) * 1442695041u;
    n = (n ^ (n >> 13u)) * 1274126177u;
    return static_cast<float>(n ^ (n >> 16u)) / 4294967295.0f;
}

// ----------------------------------------------------------------------------
// Perzeptuelle OKLab-Farbraumkonvertierung (Björn Ottosson, Public Domain/MIT)
// ----------------------------------------------------------------------------
inline float srgbToLinear(uint8_t c) noexcept {
    const float x = static_cast<float>(c) / 255.0f;
    return (x <= 0.04045f) ? (x / 12.92f) : std::pow((x + 0.055f) / 1.055f, 2.4f);
}

inline uint8_t linearToSrgb(float x) noexcept {
    const float c = clampf(x, 0.0f, 1.0f);
    const float s = (c <= 0.0031308f) ? (12.92f * c) : (1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f);
    return static_cast<uint8_t>(std::lround(clampf(s, 0.0f, 1.0f) * 255.0f));
}

inline OKLab rgbToOklab(RGB c) noexcept {
    const float r = srgbToLinear(c.r);
    const float g = srgbToLinear(c.g);
    const float b = srgbToLinear(c.b);
    const float l = std::cbrtf(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const float m = std::cbrtf(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const float s = std::cbrtf(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    return {
        0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s,
        1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s,
        0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s,
    };
}

inline RGB oklabToRgb(OKLab lab) noexcept {
    const float l_ = lab.L + 0.3963377774f * lab.a + 0.2158037573f * lab.b;
    const float m_ = lab.L - 0.1055613458f * lab.a - 0.0638541728f * lab.b;
    const float s_ = lab.L - 0.0894841775f * lab.a - 1.2914855480f * lab.b;
    const float l = l_ * l_ * l_;
    const float m = m_ * m_ * m_;
    const float s = s_ * s_ * s_;
    return {
        linearToSrgb(+4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s),
        linearToSrgb(-1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s),
        linearToSrgb(-0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s),
    };
}

inline RGB mixOklab(RGB a, RGB b, float t) noexcept {
    const float k = clampf(t, 0.0f, 1.0f);
    if (k <= 0.001f) return a;
    if (k >= 0.999f) return b;
    const OKLab la = rgbToOklab(a);
    const OKLab lb = rgbToOklab(b);
    return oklabToRgb({
        la.L + (lb.L - la.L) * k,
        la.a + (lb.a - la.a) * k,
        la.b + (lb.b - la.b) * k,
    });
}

inline RGB boostOklab(RGB c, float deltaL, float chromaScale = 1.0f) noexcept {
    OKLab lab = rgbToOklab(c);
    lab.L = clampf(lab.L + deltaL, 0.0f, 1.0f);
    lab.a *= chromaScale;
    lab.b *= chromaScale;
    return oklabToRgb(lab);
}

inline RGB mixLinearRgb(RGB a, RGB b, float t) noexcept {
    const float k = clampf(t, 0.0f, 1.0f);
    return {
        static_cast<uint8_t>(std::lround(a.r + (b.r - a.r) * k)),
        static_cast<uint8_t>(std::lround(a.g + (b.g - a.g) * k)),
        static_cast<uint8_t>(std::lround(a.b + (b.b - a.b) * k)),
    };
}

inline bool closeRgb(RGB a, RGB b, int tol) noexcept {
    return std::abs(int(a.r) - int(b.r)) <= tol
        && std::abs(int(a.g) - int(b.g)) <= tol
        && std::abs(int(a.b) - int(b.b)) <= tol;
}

void writeAll(std::string_view s) noexcept {
    const char* p = s.data();
    size_t rem = s.size();
    while (rem > 0) {
        const ssize_t w = ::write(STDOUT_FILENO, p, rem);
        if (w <= 0) break;
        p += w;
        rem -= static_cast<size_t>(w);
    }
}

void appendUtf8(std::string& out, char32_t cp) {
    if (cp < 0x80u) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800u) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6u)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp < 0x10000u) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

int getTerminalHeight() noexcept {
    struct winsize ws{};
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0) {
        return ws.ws_row;
    }
    return 24;
}

int getTerminalWidth() noexcept {
    struct winsize ws{};
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) {
        return static_cast<int>(ws.ws_col);
    }
    return 100;
}

// RAII-Schutz für Raw-Mode + versteckten Cursor (stellt Terminal immer sauber her)
class TerminalGuard {
public:
    void enterInteractive(bool enableRawKeys) noexcept {
        if (!cursorHidden_) {
            writeAll("\x1b[?25l");
            cursorHidden_ = true;
        }
        if (enableRawKeys && !rawActive_ && ::isatty(STDIN_FILENO)) {
            if (::tcgetattr(STDIN_FILENO, &orig_) == 0) {
                struct termios raw = orig_;
                raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
                raw.c_cc[VMIN] = 0;
                raw.c_cc[VTIME] = 0;
                if (::tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0) {
                    rawActive_ = true;
                }
            }
        }
    }

    void restore() noexcept {
        if (rawActive_) {
            ::tcsetattr(STDIN_FILENO, TCSANOW, &orig_);
            rawActive_ = false;
        }
        if (cursorHidden_) {
            writeAll("\x1b[0m\x1b[?25h");
            cursorHidden_ = false;
        }
    }

    ~TerminalGuard() { restore(); }

private:
    struct termios orig_{};
    bool rawActive_{false};
    bool cursorHidden_{false};
};

static bool gOsc11Answered = false;

std::optional<RGB> queryOsc11Background(int timeoutMs = 10) noexcept {
    if (!::isatty(STDIN_FILENO) || !::isatty(STDOUT_FILENO)) return std::nullopt;
    const char* term = std::getenv("TERM");
    if (!term || std::strcmp(term, "dumb") == 0 || std::strcmp(term, "linux") == 0) {
        return std::nullopt;
    }
    struct termios orig{};
    if (::tcgetattr(STDIN_FILENO, &orig) != 0) return std::nullopt;
    struct termios raw = orig;
    raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    if (::tcsetattr(STDIN_FILENO, TCSANOW, &raw) != 0) return std::nullopt;

    writeAll("\x1b]11;?\x1b\\");
    std::string resp;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline && resp.size() < 64) {
        struct pollfd pfd{STDIN_FILENO, POLLIN, 0};
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (::poll(&pfd, 1, static_cast<int>(std::max<long long>(1, left))) <= 0) break;
        char ch = 0;
        if (::read(STDIN_FILENO, &ch, 1) != 1) break;
        resp.push_back(ch);
        if (ch == '\a' || (resp.size() >= 2 && resp[static_cast<size_t>(resp.size()) - 2] == '\x1b' && ch == '\\')) break;
    }
    ::tcsetattr(STDIN_FILENO, TCSANOW, &orig);

    const size_t pos = resp.find("rgb:");
    if (pos == std::string::npos) return std::nullopt;
    gOsc11Answered = true;
    unsigned r = 0, g = 0, b = 0;
    int rn = 0, gn = 0, bn = 0;
    if (std::sscanf(resp.c_str() + pos + 4, "%x%n/%x%n/%x%n", &r, &rn, &g, &gn, &b, &bn) != 3) {
        return std::nullopt;
    }
    auto norm = [](unsigned val, int digits) noexcept -> uint8_t {
        if (digits <= 1) return static_cast<uint8_t>(val * 17u);
        if (digits == 2) return static_cast<uint8_t>(val);
        if (digits == 3) return static_cast<uint8_t>(val >> 4u);
        return static_cast<uint8_t>(val >> 8u);
    };
    return RGB{norm(r, rn), norm(g, gn - rn - 1), norm(b, bn - gn - 1)};
}

// ----------------------------------------------------------------------------
// Front/Back-Buffer Zell-Diff-Renderer (scrollback-schonend, DEC Mode 2026)
// ----------------------------------------------------------------------------
struct Cell {
    char32_t cp{U' '};
    std::optional<RGB> fg;
    std::optional<RGB> bg;
    uint8_t attr{0}; // bit0: bold, bit1: dim
    bool operator==(const Cell&) const = default;
};

struct ScreenBuffer {
    int rows{0};
    int cols{0};
    std::vector<Cell> cells;

    void resize(int r, int c) {
        rows = r;
        cols = c;
        cells.assign(static_cast<size_t>(r * c), Cell{});
    }

    Cell& at(int r, int c) { return cells[static_cast<size_t>(r * cols + c)]; }
    const Cell& at(int r, int c) const { return cells[static_cast<size_t>(r * cols + c)]; }

    void putUtf8(int r, int c, std::string_view text, std::optional<RGB> fg,
                 uint8_t attr = 0, std::optional<RGB> bg = std::nullopt) {
        if (r < 0 || r >= rows) return;
        size_t i = 0;
        while (i < text.size() && c < cols) {
            const unsigned char b0 = static_cast<unsigned char>(text[i]);
            char32_t cp = U' ';
            size_t len = 1;
            if (b0 < 0x80u) {
                cp = b0;
            } else if ((b0 & 0xE0u) == 0xC0u && i + 1 < text.size()) {
                cp = ((b0 & 0x1Fu) << 6u) | (static_cast<unsigned char>(text[i + 1]) & 0x3Fu);
                len = 2;
            } else if ((b0 & 0xF0u) == 0xE0u && i + 2 < text.size()) {
                cp = ((b0 & 0x0Fu) << 12u)
                   | ((static_cast<unsigned char>(text[i + 1]) & 0x3Fu) << 6u)
                   | (static_cast<unsigned char>(text[i + 2]) & 0x3Fu);
                len = 3;
            } else if ((b0 & 0xF8u) == 0xF0u && i + 3 < text.size()) {
                cp = ((b0 & 0x07u) << 18u)
                   | ((static_cast<unsigned char>(text[i + 1]) & 0x3Fu) << 12u)
                   | ((static_cast<unsigned char>(text[i + 2]) & 0x3Fu) << 6u)
                   | (static_cast<unsigned char>(text[i + 3]) & 0x3Fu);
                len = 4;
            }
            if (c >= 0) at(r, c) = Cell{cp, fg, bg, attr};
            ++c;
            i += len;
        }
    }
};

int rgbToAnsi256(RGB c) noexcept {
    static constexpr int kCube[6] = {0, 95, 135, 175, 215, 255};
    auto near = [](int v) noexcept {
        int bi = 0, bd = 9999;
        for (int i = 0; i < 6; ++i) {
            const int d = std::abs(v - kCube[i]);
            if (d < bd) { bd = d; bi = i; }
        }
        return bi;
    };
    const int ri = near(c.r), gi = near(c.g), bi = near(c.b);
    const int cd = (c.r - kCube[ri]) * (c.r - kCube[ri])
                 + (c.g - kCube[gi]) * (c.g - kCube[gi])
                 + (c.b - kCube[bi]) * (c.b - kCube[bi]);
    const int avg = (int(c.r) + int(c.g) + int(c.b)) / 3;
    const int gi2 = std::clamp((avg - 3) / 10, 0, 23);
    const int gv = 8 + gi2 * 10;
    const int gd = (c.r - gv) * (c.r - gv) + (c.g - gv) * (c.g - gv) + (c.b - gv) * (c.b - gv);
    return (gd * 100 < cd * 92) ? (232 + gi2) : (16 + 36 * ri + 6 * gi + bi);
}

int rgbToAnsi16(RGB c) noexcept {
    static constexpr RGB kP[16] = {
        {12, 12, 12}, {197, 15, 31}, {19, 161, 14}, {193, 156, 0},
        {0, 55, 218}, {136, 23, 152}, {58, 150, 221}, {204, 204, 204},
        {118, 118, 118}, {231, 72, 86}, {22, 198, 12}, {249, 241, 165},
        {59, 120, 255}, {180, 0, 158}, {97, 214, 214}, {242, 242, 242},
    };
    int best = 7;
    double bestD = 1e18;
    for (int i = 0; i < 16; ++i) {
        const double dr = c.r - kP[i].r, dg = c.g - kP[i].g, db = c.b - kP[i].b;
        const double d = dr * dr * 0.30 + dg * dg * 0.59 + db * db * 0.11;
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

class FrameDiffRenderer {
public:
    size_t present(const ScreenBuffer& next, ColorDepth depth, bool forceFull = false, bool syncFrame = true) {
        std::string out;
        out.reserve(4096);
        if (syncFrame) out.append("\x1b[?2026h");

        const bool full = forceFull || !hasPrev_ || prev_.rows != next.rows || prev_.cols != next.cols;
        if (full) {
            if (hasPrev_ && prev_.rows > 0) {
                out.append("\x1b[" + std::to_string(prev_.rows) + "A\r\x1b[J");
            }
            for (int r = 0; r < next.rows; ++r) {
                int end = next.cols;
                while (end > 0 && next.at(r, end - 1).cp == U' ' && !next.at(r, end - 1).bg.has_value()) {
                    --end;
                }
                SgrState sgr{};
                for (int c = 0; c < end; ++c) emitCell(out, next.at(r, c), sgr, depth);
                if (sgr.dirty()) out.append("\x1b[0m");
                out.push_back('\n');
            }
            prev_ = next;
            hasPrev_ = true;
            if (syncFrame) out.append("\x1b[?2026l");
            writeAll(out);
            return out.size();
        }

        // Cursor steht nach dem letzten Present auf Zeile next.rows, Spalte 0
        int curR = next.rows;
        int curC = 0;
        SgrState sgr{};
        bool changed = false;

        for (int r = 0; r < next.rows; ++r) {
            for (int c = 0; c < next.cols; ++c) {
                const Cell& nc = next.at(r, c);
                if (nc == prev_.at(r, c)) continue;
                changed = true;
                if (r < curR) out.append("\x1b[" + std::to_string(curR - r) + "A");
                else if (r > curR) out.append("\x1b[" + std::to_string(r - curR) + "B");
                if (r != curR || c != curC) {
                    if (c == 0) out.push_back('\r');
                    else out.append("\x1b[" + std::to_string(c + 1) + "G");
                }
                emitCell(out, nc, sgr, depth);
                prev_.at(r, c) = nc;
                curR = r;
                curC = c + 1;
            }
        }

        if (!changed) return 0;
        if (sgr.dirty()) out.append("\x1b[0m");
        if (curR < next.rows) out.append("\x1b[" + std::to_string(next.rows - curR) + "B");
        out.push_back('\r');
        out.append("\x1b[?2026l");
        writeAll(out);
        return out.size();
    }

    void reset() noexcept {
        hasPrev_ = false;
        prev_ = ScreenBuffer{};
    }

private:
    struct SgrState {
        std::optional<RGB> fg;
        std::optional<RGB> bg;
        uint8_t attr{0};
        bool dirty() const noexcept { return fg.has_value() || bg.has_value() || attr != 0; }
    };

    static void appendColorCode(std::string& seq, std::optional<RGB> col, bool isBg, ColorDepth depth) {
        if (!col) { seq.append(isBg ? "49" : "39"); return; }
        char tmp[24];
        if (depth == ColorDepth::TrueColor) {
            const int n = std::snprintf(tmp, sizeof(tmp), "%d;2;%u;%u;%u",
                                        isBg ? 48 : 38, col->r, col->g, col->b);
            seq.append(tmp, static_cast<size_t>(n));
        } else if (depth == ColorDepth::Ansi256) {
            const int n = std::snprintf(tmp, sizeof(tmp), "%d;5;%d",
                                        isBg ? 48 : 38, rgbToAnsi256(*col));
            seq.append(tmp, static_cast<size_t>(n));
        } else if (depth == ColorDepth::Ansi16) {
            const int idx = rgbToAnsi16(*col);
            const int code = idx < 8 ? (isBg ? 40 : 30) + idx : (isBg ? 100 : 90) + (idx - 8);
            const int n = std::snprintf(tmp, sizeof(tmp), "%d", code);
            seq.append(tmp, static_cast<size_t>(n));
        }
    }

    static void emitCell(std::string& out, const Cell& c, SgrState& sgr, ColorDepth depth) {
        if (depth != ColorDepth::NoColor) {
            std::string seq;
            auto sep = [&]() { if (!seq.empty()) seq.push_back(';'); };
            if ((sgr.attr & ~c.attr) != 0) {
                sep(); seq.append("22");
                sgr.attr = 0;
            }
            if ((c.attr & 1u) && !(sgr.attr & 1u)) { sep(); seq.push_back('1'); sgr.attr |= 1u; }
            if ((c.attr & 2u) && !(sgr.attr & 2u)) { sep(); seq.push_back('2'); sgr.attr |= 2u; }
            if (c.cp != U' ' && c.fg != sgr.fg) {
                sep(); appendColorCode(seq, c.fg, false, depth);
                sgr.fg = c.fg;
            }
            if (c.bg != sgr.bg) {
                sep(); appendColorCode(seq, c.bg, true, depth);
                sgr.bg = c.bg;
            }
            if (!seq.empty()) {
                out.append("\x1b[");
                out.append(seq);
                out.push_back('m');
            }
        }
        appendUtf8(out, c.cp);
    }

    ScreenBuffer prev_{};
    bool hasPrev_{false};
};

// ----------------------------------------------------------------------------
// Analytische 2D SDFs + Animationszustand (Resolve + kontinuierliches Idle)
// ----------------------------------------------------------------------------
inline float sdRoundedBox(float px, float py, float bx, float by, float r) noexcept {
    const float qx = std::fabs(px) - bx + r;
    const float qy = std::fabs(py) - by + r;
    return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f))
         + std::min(std::max(qx, qy), 0.0f) - r;
}

inline float sdCircle(float px, float py, float r) noexcept {
    return std::hypot(px, py) - r;
}

// Isoceles-Dreieck (iq): Spitze im Ursprung, Basis bei (+/-q.x, q.y).
inline float sdTriIso(float px, float py, float qx, float qy) noexcept {
    px = std::fabs(px);
    const float t1 = std::clamp((px * qx + py * qy) / (qx * qx + qy * qy), 0.0f, 1.0f);
    const float ax = px - qx * t1;
    const float ay = py - qy * t1;
    const float t2 = std::clamp(px / qx, 0.0f, 1.0f);
    const float bx = px - qx * t2;
    const float by = py - qy;
    const float s = -1.0f; // -sign(q.y), q.y ist hier immer positiv
    const float d1x = ax * ax + ay * ay;
    const float d1y = s * (px * qy - py * qx);
    const float d2x = bx * bx + by * by;
    const float d2y = s * (py - qy);
    float dx, dy;
    if (d1x < d2x || (d1x == d2x && d1y < d2y)) { dx = d1x; dy = d1y; }
    else { dx = d2x; dy = d2y; }
    return -std::sqrt(dx) * ((dy >= 0.0f) ? 1.0f : -1.0f);
}

// Klassischer Vier-Spitzen-Sparkle: vier isoceles Dreiecke von der Mitte zu
// den Spitzen — fette Mitte, linear schmalere Arme, feine Tips.
inline float sdSparkle4(float px, float py, float rOuter, float wb) noexcept {
    auto armVertical = [&](float x, float y) {
        return sdTriIso(x, y + rOuter, wb, rOuter);
    };
    const float dUp = armVertical(px, py);
    const float dDown = armVertical(px, -py);
    const float dLeft = armVertical(-py, px);
    const float dRight = armVertical(py, -px);
    return std::min(std::min(dUp, dDown), std::min(dLeft, dRight));
}

inline float sdStar4(float px, float py, float rOuter, float rInner, float angleRad) noexcept {
    const float ca = std::cos(angleRad);
    const float sa = std::sin(angleRad);
    float x = std::fabs(px * ca - py * sa);
    float y = std::fabs(px * sa + py * ca);
    if (y > x) std::swap(x, y);
    constexpr float kInv = 0.7071067811865475f;
    const float ex = rInner * kInv - rOuter;
    const float ey = rInner * kInv;
    const float wx = x - rOuter;
    const float wy = y;
    const float t = clampf((wx * ex + wy * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
    const float dist = std::hypot(wx - ex * t, wy - ey * t);
    return (ex * wy - ey * wx >= 0.0f) ? -dist : dist;
}

inline float sdDiamond(float px, float py, float halfDiag, float rTip = 0.034f) noexcept {
    constexpr float kInv = 0.7071067811865475f;
    const float rx = (px + py) * kInv;
    const float ry = (-px + py) * kInv;
    return sdRoundedBox(rx, ry, halfDiag * kInv, halfDiag * kInv, rTip);
}

struct AnimParams {
    std::array<float, 4> scale{1, 1, 1, 1};
    std::array<float, 4> opacity{1, 1, 1, 1};
    std::array<float, 4> glow{0, 0, 0, 0};
    float starAngle{0.0f};
    float starInner{0.158f};
    float sweepPos{-9.0f};
    float sweepStrength{0.0f};
    float resolveT{1.0f};
    int resolveFrame{99};
    float idleSec{0.0f};
    bool isIdle{false};
};

AnimParams makeResolveAnim(float t, int frameIdx) noexcept {
    AnimParams ap{};
    ap.resolveT = t;
    ap.resolveFrame = frameIdx;
    constexpr std::array<float, 4> kStart{0.00f, 0.08f, 0.16f, 0.24f};
    for (size_t i = 0; i < 4; ++i) {
        const float lt = clampf((t - kStart[i]) / 0.54f, 0.0f, 1.0f);
        ap.scale[i] = 0.80f + 0.20f * easeOutBack(lt, 0.58f);
        ap.opacity[i] = easeOutCubic(clampf(lt * 1.45f, 0.0f, 1.0f));
    }
    if (t > 0.50f) {
        const float st = (t - 0.50f) / 0.50f;
        ap.sweepPos = -0.25f + easeOutCubic(st) * 1.55f;
        ap.sweepStrength = 0.22f * std::sin(st * kPi);
    }
    return ap;
}

AnimParams makeIdleAnim(float idleSec) noexcept {
    AnimParams ap{};
    ap.idleSec = idleSec;
    ap.isIdle = true;

    // Ruhiger, harmonischer Atemimpuls mit π/2 Phasenversatz über alle 4 Formen
    for (size_t i = 0; i < 4; ++i) {
        const float phase = idleSec * 1.65f - static_cast<float>(i) * (kPi * 0.5f);
        const float wave = 0.5f + 0.5f * std::sin(phase);
        ap.glow[i] = wave * 0.055f;
        ap.scale[i] = 1.0f + (wave - 0.5f) * 0.014f;
    }

    // Feine, hypnotisch ruhige Stern-Oszillation (±4.5°)
    ap.starAngle = std::sin(idleSec * 1.15f) * (4.5f * kPi / 180.0f);
    ap.starInner = 0.158f + 0.011f * std::sin(idleSec * 2.30f);

    // Polar-Prism-Specular-Sweep alle 3.6 Sekunden (1.05 s Durchlauf, 2.55 s Ruhe)
    constexpr float kCycle = 3.6f;
    const float local = std::fmod(idleSec + 2.1f, kCycle);
    if (local < 1.05f) {
        const float u = local / 1.05f;
        ap.sweepPos = -0.30f + easeOutCubic(u) * 1.65f;
        ap.sweepStrength = 0.17f * std::sin(u * kPi);
    }
    return ap;
}

struct Sample {
    float alpha{0.0f};
    RGB color{0, 0, 0};
};

RGB evalShapeOklab(const Theme& th, float x, float y, int id) noexcept {
    if (th.perShapeColor) {
        const float shift = clampf(-(x + y) * 0.048f, -0.055f, 0.055f);
        return boostOklab(th.shapes[static_cast<size_t>(id)], shift, 1.04f);
    }
    const float diag = clampf((x + 0.92f) * 0.34f + (y + 0.92f) * 0.26f, 0.0f, 1.0f);
    RGB c = (diag < 0.5f)
        ? mixOklab(th.shapes[0], th.shapes[1], diag * 2.0f)
        : mixOklab(th.shapes[1], th.shapes[3], (diag - 0.5f) * 2.0f);
    if (id == 0) c = boostOklab(c, 0.025f);
    if (id == 2) c = boostOklab(c, 0.045f);
    if (id == 3) c = boostOklab(c, -0.02f);
    return c;
}

// Formzentren: werden von drawLogoInto auf die Zellmitten des Logorasters
// eingerastet — ohne dieses Snapping landen Arme asymmetrisch in Zellen
// (abgebrochene Spitzen, Loch in der Sternmitte).
static float g_logoCenters[4][2] = {
    {-0.44f, -0.44f}, {0.44f, -0.44f}, {-0.44f, 0.44f}, {0.44f, 0.44f},
};

// Welche Form ist an diesem Punkt dominant (kleinste SDF)? Wird genutzt,
// um dem Stern feinere Braille-Subpixel zu goennen als den massiven Formen.
int dominantShapeAt(float x, float y, const AnimParams& ap) noexcept {
    int best = 0;
    float bestD = 1e9f;
    for (int id = 0; id < 4; ++id) {
        const size_t idx = static_cast<size_t>(id);
        const float sc = ap.scale[idx];
        float d = 0.0f;
        switch (id) {
            case 0: d = sdRoundedBox(x - g_logoCenters[0][0], y - g_logoCenters[0][1], 0.352f, 0.352f, 0.100f) * sc; break;
            case 1: d = sdCircle(x - g_logoCenters[1][0], y - g_logoCenters[1][1], 0.378f) * sc; break;
            case 2: {
                const float lx = x - g_logoCenters[2][0];
                const float ly = y - g_logoCenters[2][1];
                d = sdSparkle4(lx, ly, 0.460f, 0.170f) * sc;
                break;
            }
            default: d = sdDiamond(x - g_logoCenters[3][0], y - g_logoCenters[3][1], 0.395f, 0.030f) * sc; break;
        }
        if (d < bestD) { bestD = d; best = id; }
    }
    return best;
}

Sample evalLogo(float x, float y, float pxSize, const Config& cfg,
                const Theme& th, RGB termBg, const AnimParams& ap) noexcept {
    const float aa = cfg.edgeSharpen ? (pxSize * 0.30f) : (pxSize * 0.60f);

    float outA = 0.0f;
    RGB outC = termBg;

    for (int id = 0; id < 4; ++id) {
        const size_t idx = static_cast<size_t>(id);
        const float sc = ap.scale[idx];
        const float op = ap.opacity[idx];
        if (sc <= 0.05f || op <= 0.004f) continue;

        const float lx = (x - g_logoCenters[idx][0]) / sc;
        const float ly = (y - g_logoCenters[idx][1]) / sc;
        float d = 10.0f;
        switch (id) {
            case 0: d = sdRoundedBox(lx, ly, 0.352f, 0.352f, 0.100f) * sc; break;
            case 1: d = sdCircle(lx, ly, 0.378f) * sc; break;
            case 2: {
                // Idle: nur Arm-Puls — Rotation zerzaust die schmalen Arme
                // auf dem Zellraster.
                const float wb = 0.170f + 0.006f * std::sin(ap.idleSec * 2.30f);
                d = sdSparkle4(lx, ly, 0.460f, wb) * sc;
                break;
            }
            default: d = sdDiamond(lx, ly, 0.395f, 0.030f) * sc; break;
        }

        const float a = (1.0f - smoothstep(-aa, aa, d)) * op;
        if (a <= 0.001f) continue;

        RGB col = evalShapeOklab(th, x, y, id);
        // Voller Look: Top-Light-Verlauf, feiner Rim-Schimmer und Idle-Glow —
        // die Kanten bleiben sauber, weil Zell-Hintergründe jetzt als
        // Rechtecke gemalt werden und die Canvas-Farbe stimmt.
        // Der Sparkle braucht eine geschlossene Silhouette: der kanten-
        // bezogene Rim-Schimmer zerreißt ihn optisch an den Spitzen.
        const float rim = (id == 2) ? 0.0f : (1.0f - clampf((-d) * 4.6f, 0.0f, 1.0f));
        const float topLight = clampf(-ly * 0.62f - lx * 0.30f, 0.0f, 0.72f);
        const float lBoost = topLight * (0.105f + 0.055f * rim)
                           + (cfg.edgeSharpen && !th.isLight ? rim * 0.055f : 0.0f)
                           + ap.glow[idx] * (0.55f + 0.85f * rim);
        col = boostOklab(col, th.isLight ? -lBoost * 0.35f : lBoost, 1.0f + ap.glow[idx] * 0.9f);

        const float nextA = a + outA * (1.0f - a);
        outC = (nextA > 0.0f) ? mixLinearRgb(outC, col, a / nextA) : col;
        outA = nextA;
    }

    if (ap.sweepStrength > 0.002f && outA > 0.02f) {
        const float coord = (x * 0.60f + y * 0.40f + 1.0f) * 0.5f;
        const float dist = coord - ap.sweepPos;
        const float band = std::exp(-(dist * dist) / 0.015f);
        if (band > 0.01f) {
            outC = boostOklab(outC, band * ap.sweepStrength, 1.0f - band * 0.35f);
        }
    }
    return {clampf(outA, 0.0f, 1.0f), outC};
}

// Crisp-Sampling: Deckungsgrad (Mittel der Alphas) plus Farbmittel der
// getroffenen Subsamples — die Kantenfarbe wird nicht mehr Richtung
// Hintergrund verwässert (Quelle der Schattensäume).
struct CrispSample {
    float coverage{0.0f};
    RGB color{0, 0, 0};
};

CrispSample sampleCrisp(float x0, float y0, float x1, float y1, int ssaa, float pxSize,
                        const Config& cfg, const Theme& th, RGB termBg, const AnimParams& ap) noexcept {
    const float dx = (x1 - x0) / float(ssaa);
    const float dy = (y1 - y0) / float(ssaa);
    float sa = 0, sr = 0, sg = 0, sb = 0, sn = 0;
    for (int sy = 0; sy < ssaa; ++sy) {
        for (int sx = 0; sx < ssaa; ++sx) {
            const float jx = 0.5f, jy = 0.5f;
            const Sample s = evalLogo(x0 + (float(sx) + jx) * dx, y0 + (float(sy) + jy) * dy,
                                      pxSize, cfg, th, termBg, ap);
            sa += s.alpha;
            if (s.alpha > 0.02f) {
                sr += float(s.color.r); sg += float(s.color.g); sb += float(s.color.b);
                sn += 1.0f;
            }
        }
    }
    CrispSample out;
    out.coverage = sa / float(ssaa * ssaa);
    if (sn > 0.0f) {
        out.color = RGB{
            static_cast<uint8_t>(std::lround(sr / sn)),
            static_cast<uint8_t>(std::lround(sg / sn)),
            static_cast<uint8_t>(std::lround(sb / sn)),
        };
    } else {
        out.color = termBg;
    }
    return out;
}

Sample sampleBox(float x0, float y0, float x1, float y1, int ssaa, float pxSize,
                 const Config& cfg, const Theme& th, RGB termBg, const AnimParams& ap) noexcept {
    const float dx = (x1 - x0) / float(ssaa);
    const float dy = (y1 - y0) / float(ssaa);
    float sa = 0, sr = 0, sg = 0, sb = 0;
    for (int sy = 0; sy < ssaa; ++sy) {
        for (int sx = 0; sx < ssaa; ++sx) {
            const float jx = (ssaa == 4) ? ((sy % 2 == 0) ? 0.38f : 0.62f) : 0.5f;
            const float jy = (ssaa == 4) ? ((sx % 2 == 0) ? 0.62f : 0.38f) : 0.5f;
            const Sample s = evalLogo(x0 + (float(sx) + jx) * dx, y0 + (float(sy) + jy) * dy,
                                      pxSize, cfg, th, termBg, ap);
            sa += s.alpha;
            sr += float(s.color.r) * s.alpha;
            sg += float(s.color.g) * s.alpha;
            sb += float(s.color.b) * s.alpha;
        }
    }
    if (sa <= 0.0001f) return {0.0f, termBg};
    return {
        sa / float(ssaa * ssaa),
        RGB{
            static_cast<uint8_t>(std::lround(sr / sa)),
            static_cast<uint8_t>(std::lround(sg / sa)),
            static_cast<uint8_t>(std::lround(sb / sa)),
        },
    };
}

// ----------------------------------------------------------------------------
// Kitty-Grafikprotokoll: das Logo als echtes Pixelbild statt Halbblock-Glyphen.
// Probe (a=q) + Zellgroesse (CSI 16 t), Ubertragung (a=t, f=32, chunked) und
// Platzierung (a=p, C=1, c/r Zellspanne).
// ----------------------------------------------------------------------------
struct KittyProbe {
    bool ack = false;
    int cellW = 0;
    int cellH = 0;
};

// Antwortstrom bis zu einem Muster lesen (roh, VMIN=0/VTIME=0).
static void readReplyInto(std::string& resp, bool (*done)(const std::string&),
                          int timeoutMs) noexcept {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        struct pollfd pfd{STDIN_FILENO, POLLIN, 0};
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (::poll(&pfd, 1, static_cast<int>(std::max<long long>(1, left))) <= 0) break;
        char buf[64];
        const ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
        if (n <= 0) continue;
        resp.append(buf, static_cast<size_t>(n));
        if (done(resp)) break;
    }
}

static KittyProbe probeKittyGraphics(int timeoutMs = 300) noexcept {
    KittyProbe out;
    if (!::isatty(STDIN_FILENO) || !::isatty(STDOUT_FILENO)) return out;
    struct termios orig{};
    if (::tcgetattr(STDIN_FILENO, &orig) != 0) return out;
    struct termios raw = orig;
    raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    if (::tcsetattr(STDIN_FILENO, TCSANOW, &raw) != 0) return out;

    // 1) Zellgroesse: CSI 16 t -> ESC[6;<h>;<w>t
    writeAll("\x1b[16t");
    std::string resp;
    readReplyInto(resp, [](const std::string& r) {
        const size_t p = r.find("\x1b[6;");
        return p != std::string::npos && r.find('t', p + 4) != std::string::npos;
    }, timeoutMs);
    const size_t p = resp.find("\x1b[6;");
    if (p != std::string::npos) {
        int h = 0, w = 0;
        if (std::sscanf(resp.c_str() + p + 4, "%d;%d", &h, &w) == 2 && h > 0 && w > 0) {
            out.cellH = h;
            out.cellW = w;
        }
    }
    // 2) Grafik-Support: a=q -> ESC_Gi=<id>;OK
    std::string resp2;
    writeAll("\x1b_Ga=q,f=32,s=1,v=1,i=7;AQID\x1b\\");
    readReplyInto(resp2, [](const std::string& r) {
        return r.find("\x1b_Gi=7;") != std::string::npos
            && r.size() >= 2 && r[r.size() - 2] == '\x1b' && r.back() == '\\';
    }, timeoutMs);
    ::tcsetattr(STDIN_FILENO, TCSANOW, &orig);

    if (resp2.find("\x1b_Gi=7;") != std::string::npos) out.ack = true;
    return out;
}

static std::string b64encode(const unsigned char* data, size_t len) noexcept {
    static const char* tab = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((len + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < len; i += 3) {
        const unsigned n = (unsigned(data[i]) << 16) | (unsigned(data[i + 1]) << 8) | data[i + 2];
        out.push_back(tab[(n >> 18) & 63]);
        out.push_back(tab[(n >> 12) & 63]);
        out.push_back(tab[(n >> 6) & 63]);
        out.push_back(tab[n & 63]);
    }
    if (i + 1 == len) {
        const unsigned n = unsigned(data[i]) << 16;
        out.push_back(tab[(n >> 18) & 63]);
        out.push_back(tab[(n >> 12) & 63]);
        out.append("==");
    } else if (i + 2 == len) {
        const unsigned n = (unsigned(data[i]) << 16) | (unsigned(data[i + 1]) << 8);
        out.push_back(tab[(n >> 18) & 63]);
        out.push_back(tab[(n >> 12) & 63]);
        out.push_back(tab[(n >> 6) & 63]);
        out.push_back('=');
    }
    return out;
}

// Das Logo als RGBA-Bitmap rendern: dieselben SDF-Formeln und dieselbe
// Farblogik wie evalLogo, aber in Pixel-Aufloesung — saubere Kanten ohne
// Halbblock-Treppen. 2x2-Supersampling an den Kanten.
static std::vector<unsigned char> renderLogoBitmap(int W, int H, const Config& cfg,
                                                   const Theme& th, RGB termBg,
                                                   const AnimParams& ap) noexcept {
    std::vector<unsigned char> px(static_cast<size_t>(W) * static_cast<size_t>(H) * 4u, 0);
    if (W <= 0 || H <= 0) return px;
    const float stepX = 2.0f / float(W);
    const float stepY = 2.0f / float(H);
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float r = 0, g = 0, b = 0, a = 0;
            for (int sy = 0; sy < 2; ++sy) {
                for (int sx = 0; sx < 2; ++sx) {
                    const float fx = -1.0f + (float(x) + 0.25f + 0.5f * float(sx)) * stepX;
                    const float fy = -1.0f + (float(y) + 0.25f + 0.5f * float(sy)) * stepY;
                    const Sample smp = evalLogo(fx, fy, std::max(stepX, stepY), cfg, th, termBg, ap);
                    r += smp.color.r; g += smp.color.g; b += smp.color.b;
                    a += smp.alpha;
                }
            }
            r *= 0.25f; g *= 0.25f; b *= 0.25f; a *= 0.25f;
            // Die Kantenfarbe war gegen termBg vorgemischt (evalLogo mischt
            // innen). Fuer echtes Alpha im Bild zurueckrechnen, damit das
            // Terminal den Hintergrund durchscheinen laesst — kein schwarzer
            // Kasten mehr um die Formen.
            if (a > 0.004f) {
                r = (r - (1.0f - a) * float(termBg.r)) / a;
                g = (g - (1.0f - a) * float(termBg.g)) / a;
                b = (b - (1.0f - a) * float(termBg.b)) / a;
            }
            // Pixeliger Overlay-Dissolve zur oberen Kante: hash-basierte
            // Ausloeschung, die nach oben dichter wird.
            const float edge = float(H) * 0.20f;
            if (y < edge) {
                const float t = 1.0f - float(y) / edge;  // 1 ganz oben
                const unsigned h = static_cast<unsigned>(hash01(x, y, 991) * 65535.0f);
                if ((h % 1000u) < static_cast<unsigned>(t * t * 940.0f)) a = 0.0f;
                else a *= 1.0f - t * 0.25f;
            }
            unsigned char* dst = &px[(static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)) * 4u];
            dst[0] = static_cast<unsigned char>(std::clamp(r, 0.0f, 255.0f));
            dst[1] = static_cast<unsigned char>(std::clamp(g, 0.0f, 255.0f));
            dst[2] = static_cast<unsigned char>(std::clamp(b, 0.0f, 255.0f));
            dst[3] = static_cast<unsigned char>(std::clamp(a, 0.0f, 1.0f) * 255.0f);
        }
    }
    return px;
}

// Bild einmalig (oder bei Groessen-/Farbwechsel) uebertragen, chunked base64.
static void transmitKittyImage(const std::vector<unsigned char>& rgba, int w, int h,
                               int id = 1) noexcept {
    const std::string b64 = b64encode(rgba.data(), rgba.size());
    constexpr size_t kChunk = 4096;
    size_t off = 0;
    int part = 0;
    const size_t parts = (b64.size() + kChunk - 1) / kChunk;
    while (off < b64.size()) {
        const size_t n = std::min(kChunk, b64.size() - off);
        char head[96];
        if (part == 0) {
            std::snprintf(head, sizeof(head), "\x1b_Ga=t,f=32,s=%d,v=%d,i=%d,m=%d,q=2;",
                          w, h, id, parts > 1 ? 1 : 0);
        } else {
            std::snprintf(head, sizeof(head), "\x1b_Gm=%d,q=2;", parts - 1 == static_cast<size_t>(part) ? 0 : 1);
        }
        std::string out(head);
        out.append(b64, off, n);
        out.append("\x1b\\");
        writeAll(out);
        ++part;
        ++off;
        off += n - 1;
    }
}

// Platzierung an Logo-Ursprung; Cursor danach zurueck an (rows+1,1).
static bool gKittyActive = false;  // nur setzen, wenn Probe + Zellgroesse ok

static void placeKittyImage(int logoRow, int logoCol, int logoCols, int logoRows,
                            int termRows, int id = 1) noexcept {
    if (!gKittyActive || logoCols <= 0 || logoRows <= 0) return;
    char seq[128];
    std::snprintf(seq, sizeof(seq),
                  "\x1b[%d;%dH\x1b_Ga=p,i=%d,C=1,c=%d,r=%d,q=2\x1b\\\x1b[%d;1H",
                  logoRow + 1, logoCol + 1, id, logoCols, logoRows, termRows + 1);
    writeAll(std::string(seq));
}

void drawLogoInto(ScreenBuffer& buf, int offR, int offC, const Config& cfg,
                  const Theme& th, RGB termBg, const AnimParams& ap,
                  bool blankOnly = false) {
    const int cols = cfg.logoCols;
    const int rows = cols / 2;
    const float cw = 2.0f / float(cols);
    const float ch = 2.0f / float(rows);
    const bool resolving = ap.resolveT < 0.999f;

    static constexpr int kBit[4][2] = {{0x01, 0x08}, {0x02, 0x10}, {0x04, 0x20}, {0x40, 0x80}};
    static constexpr char32_t kQuad[16] = {
        U' ', U'\u2598', U'\u259D', U'\u2580', U'\u2596', U'\u258C', U'\u259E', U'\u259B',
        U'\u2597', U'\u259A', U'\u2590', U'\u259C', U'\u2584', U'\u2599', U'\u259F', U'\u2588',
    };

    // Zentren auf Zellmitten einrasten
    {
        const auto snap = [](float v, float step, float off) {
            return off + std::round((v - off) / step) * step;
        };
        const float base[4][2] = {{-0.44f, -0.44f}, {0.44f, -0.44f}, {-0.44f, 0.44f}, {0.44f, 0.44f}};
        for (int i = 0; i < 4; ++i) {
            g_logoCenters[i][0] = snap(base[i][0], cw * 0.5f, -1.0f + cw * 0.5f);
            g_logoCenters[i][1] = snap(base[i][1], ch * 0.5f, -1.0f + ch * 0.5f);
        }
    }

    if (blankOnly) {
        // Das Logo kommt als Kitty-Grafik-Bild ueber diese Zellen: hier
        // bleiben sie leer, damit keine Glyphen darunter durchscheinen.
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                buf.at(offR + r, offC + c) = Cell{};
            }
        }
        return;
    }

    for (int r = 0; r < rows; ++r) {
        const float y0 = -1.0f + float(r) * ch;
        const float ym = y0 + ch * 0.5f;
        const float y1 = y0 + ch;

        for (int c = 0; c < cols; ++c) {
            const float x0 = -1.0f + float(c) * cw;
            const float xm = x0 + cw * 0.5f;
            const float x1 = x0 + cw;

            const float diag = (float(c) / float(cols)) * 0.54f + (float(r) / float(rows)) * 0.46f;
            const float jit = hash01(c, r, 17) * 0.21f;
            const bool forceBraille = resolving && (ap.resolveT < diag * 0.64f + jit + 0.13f);
            const bool showDots = resolving && (ap.resolveT > diag * 0.36f + jit * 0.35f);
            const ShaderMode mode = forceBraille ? ShaderMode::Braille : cfg.shader;

            Cell cell{};

            // Braille-Subpixel (2x4 je Zelle) — für Resolve-Wellen und
            // weiche Kanten von Halbblock-Zellen.
            auto emitBraille = [&](bool resolvingWave, float dotThresh = 0.35f) {
                uint8_t bits = 0;
                float sr = 0, sg = 0, sb = 0, sn = 0;
                for (int by = 0; by < 4; ++by) {
                    for (int bx = 0; bx < 2; ++bx) {
                        const Sample s = evalLogo(x0 + (float(bx) + 0.5f) * cw * 0.5f,
                                                  y0 + (float(by) + 0.5f) * ch * 0.25f,
                                                  cw * 0.5f, cfg, th, termBg, ap);
                        if (s.alpha >= dotThresh && (!resolvingWave || (showDots && hash01(c * 2 + bx, r * 4 + by, ap.resolveFrame + 5) < 0.66f))) {
                            bits = static_cast<uint8_t>(bits | kBit[by][bx]);
                            sr += float(s.color.r); sg += float(s.color.g); sb += float(s.color.b);
                            sn += 1.0f;
                        }
                    }
                }
                if (bits != 0 && sn > 0.0f) {
                    RGB avg{
                        static_cast<uint8_t>(std::lround(sr / sn)),
                        static_cast<uint8_t>(std::lround(sg / sn)),
                        static_cast<uint8_t>(std::lround(sb / sn)),
                    };
                    cell.cp = 0x2800u + bits;
                    cell.fg = resolvingWave ? boostOklab(avg, 0.12f, 0.9f) : avg;
                }
            };

            if (mode == ShaderMode::Braille) {
                emitBraille(forceBraille);
            } else if (mode == ShaderMode::Quadrant) {
                const int qss = 3;
                const float qx[2] = {x0, xm}, qy[2] = {y0, ym};
                CrispSample q[4];
                int n = 0;
                for (int i = 0; i < 4; ++i) {
                    q[i] = sampleCrisp(qx[i & 1], qy[i >> 1], qx[(i & 1) + 0] + (xm - x0), qy[(i >> 1) + 0] + (ym - y0),
                                       qss, cw * 0.5f, cfg, th, termBg, ap);
                }
                // Sample-Fenster korrekt: Q0=(x0,y0,xm,ym) Q1=(xm,y0,x1,ym) Q2=(x0,ym,xm,y1) Q3=(xm,ym,x1,y1)
                q[0] = sampleCrisp(x0, y0, xm, ym, qss, cw * 0.5f, cfg, th, termBg, ap);
                q[1] = sampleCrisp(xm, y0, x1, ym, qss, cw * 0.5f, cfg, th, termBg, ap);
                q[2] = sampleCrisp(x0, ym, xm, y1, qss, cw * 0.5f, cfg, th, termBg, ap);
                q[3] = sampleCrisp(xm, ym, x1, y1, qss, cw * 0.5f, cfg, th, termBg, ap);
                uint8_t mask = 0;
                float fR = 0, fG = 0, fB = 0, fN = 0;
                for (int i = 0; i < 4; ++i) {
                    if (q[i].coverage >= 0.5f) {
                        mask = static_cast<uint8_t>(mask | (1u << i));
                        fR += float(q[i].color.r); fG += float(q[i].color.g); fB += float(q[i].color.b);
                        ++fN;
                    }
                }
                if (mask != 0 && fN > 0) {
                    const RGB fg{uint8_t(std::lround(fR / fN)), uint8_t(std::lround(fG / fN)), uint8_t(std::lround(fB / fN))};
                    cell.cp = (mask == 15) ? U'\u2588' : kQuad[mask];
                    cell.fg = fg;
                }
                (void)n;
            } else {
                const Sample top = sampleBox(x0, y0, x1, ym, cfg.ssaa, cw, cfg, th, termBg, ap);
                const Sample bot = sampleBox(x0, ym, x1, y1, cfg.ssaa, cw, cfg, th, termBg, ap);
                const float minVis = (cfg.depth == ColorDepth::NoColor) ? 0.42f : 0.055f;
                const bool onT = top.alpha >= minVis;
                const bool onB = bot.alpha >= minVis;
                // Der Tri-Sparkle (fette Mitte, linear schmalere Arme)
                // funktioniert im reinen Halbblock-Raster sauber — keine
                // Braille-Sonderbehandlung mehr, die nur Streu erzeugte.
                // Weiche Kante: eine nur knapp getroffene Zelle bekommt
                // Braille-Subpixel statt eines harten Halbblocks.
                const bool softEdge = (!onT && !onB && std::max(top.alpha, bot.alpha) >= 0.42f)
                                   || (onT != onB && std::min(top.alpha, bot.alpha) >= 0.22f);
                if (onT || onB) {
                    const RGB ct = mixLinearRgb(termBg, top.color, top.alpha);
                    const RGB cb = mixLinearRgb(termBg, bot.color, bot.alpha);
                    if (softEdge) {
                        emitBraille(false);
                    } else if (onT && onB) {
                        // Vollblock mit einer Zellfarbe: Shading pro Zelle
                        // statt pro Halbzelle — sonst zeichnen sich die
                        // Verläufe als harte horizontale Bänder ab.
                        if (cfg.depth == ColorDepth::NoColor || closeRgb(ct, cb, 4)) { cell.cp = U'\u2588'; cell.fg = ct; }
                        else {
                            RGB mid{
                                static_cast<uint8_t>((ct.r + cb.r) / 2),
                                static_cast<uint8_t>((ct.g + cb.g) / 2),
                                static_cast<uint8_t>((ct.b + cb.b) / 2),
                            };
                            cell.cp = U'\u2588'; cell.fg = mid;
                        }
                    } else if (onT) {
                        cell.cp = U'\u2580'; cell.fg = ct;
                    } else if (onB) {
                        cell.cp = U'\u2584'; cell.fg = cb;
                    }
                }
            }
            buf.at(offR + r, offC + c) = cell;
        }
    }
}

// ----------------------------------------------------------------------------
// Live-Telemetrie aus /proc & /sys inkl. CPU-Sparkline-Verlauf
// ----------------------------------------------------------------------------
struct CpuTicks { uint64_t idle{0}, total{0}; };

CpuTicks readCpuTicks() {
    std::ifstream f("/proc/stat");
    std::string tag;
    uint64_t u = 0, n = 0, s = 0, id = 0, io = 0, iq = 0, si = 0, st = 0;
    if (f >> tag >> u >> n >> s >> id >> io >> iq >> si >> st) {
        return {id + io, u + n + s + id + io + iq + si + st};
    }
    return {};
}

std::optional<int> readCpuTempC() {
    for (int z = 0; z < 10; ++z) {
        const std::string base = "/sys/class/thermal/thermal_zone" + std::to_string(z);
        std::ifstream tf(base + "/type");
        std::string type;
        std::getline(tf, type);
        if (type.find("pkg") != std::string::npos || type.find("Tctl") != std::string::npos
            || type.find("cpu") != std::string::npos || z == 0) {
            std::ifstream vf(base + "/temp");
            long milli = 0;
            if (vf >> milli && milli > 10000 && milli < 125000) {
                return static_cast<int>(milli / 1000);
            }
        }
    }
    return std::nullopt;
}

std::string readStaticOs() {
    std::ifstream f("/etc/os-release");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("PRETTY_NAME=", 0) == 0) {
            std::string v = line.substr(12);
            while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back();
            if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
            return v;
        }
    }
    return "FinnOS Rolling";
}

std::string readStaticCpu() {
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("model name", 0) == 0) {
            const size_t c = line.find(':');
            if (c == std::string::npos) continue;
            std::string m = line.substr(c + 1);
            while (!m.empty() && (m.front() == ' ' || m.front() == '\t')) m.erase(m.begin());
            for (std::string_view drop : {"AMD ", "Intel(R) ", "Core(TM) ", "Processor", "w/ Radeon Graphics"}) {
                const size_t p = m.find(drop);
                if (p != std::string::npos) m.erase(p, drop.size());
            }
            while (m.find("  ") != std::string::npos) m.erase(m.find("  "), 1);
            while (!m.empty() && m.back() == ' ') m.pop_back();
            return m;
        }
    }
    return std::to_string(std::max(1L, ::sysconf(_SC_NPROCESSORS_ONLN))) + "-Core CPU";
}

std::string readStaticGpu() {
    DIR* d = ::opendir("/sys/class/drm");
    if (!d) return "DRM / KMS";
    std::string gpu;
    while (struct dirent* e = ::readdir(d)) {
        const std::string n = e->d_name;
        if (n.rfind("card", 0) != 0 || n.find('-') != std::string::npos) continue;
        std::ifstream f("/sys/class/drm/" + n + "/device/uevent");
        std::string line, drv;
        while (std::getline(f, line)) {
            if (line.rfind("DRIVER=", 0) == 0) drv = line.substr(7);
        }
        if (drv == "amdgpu") { gpu = "AMD Radeon (amdgpu)"; break; }
        if (drv == "i915" || drv == "xe") { gpu = "Intel Graphics (" + drv + ")"; break; }
        if (drv == "nvidia") { gpu = "NVIDIA GPU"; break; }
        if (drv == "virtio-pci") { gpu = "VirtIO GPU"; break; }
        if (!drv.empty() && gpu.empty()) gpu = drv;
    }
    ::closedir(d);
    return gpu.empty() ? "Wayland / KMS" : gpu;
}

std::string readStaticDisplay() {
    DIR* d = ::opendir("/sys/class/drm");
    if (!d) return "Wayland";
    std::string res;
    while (struct dirent* e = ::readdir(d)) {
        const std::string n = e->d_name;
        if (n.rfind("card", 0) != 0 || n.find('-') == std::string::npos) continue;
        std::ifstream sf("/sys/class/drm/" + n + "/status");
        std::string st;
        std::getline(sf, st);
        if (st != "connected") continue;
        std::ifstream mf("/sys/class/drm/" + n + "/modes");
        if (std::getline(mf, res) && !res.empty()) break;
    }
    ::closedir(d);
    return res.empty() ? "Wayland Surface" : res;
}

int countPacman() {
    DIR* d = ::opendir("/var/lib/pacman/local");
    if (!d) return 0;
    int n = 0;
    while (struct dirent* e = ::readdir(d)) {
        if (e->d_name[0] != '.' && std::strcmp(e->d_name, "ALPM_DB_VERSION") != 0) ++n;
    }
    ::closedir(d);
    return n;
}

struct LiveTelemetry {
    std::string userHost;
    std::string osShort;
    std::string kernel;
    std::string session;
    std::string sessionTag;
    std::string shell;
    std::string uiKit;
    std::string display;
    std::string cwd;
    std::string cpuName;
    std::string gpuName;
    int pkgs{0};

    std::string uptimeLive;
    std::string loadAvg;
    std::string ramText;
    std::string diskText;
    std::optional<int> cpuTempC;
    float cpuRatio{0.16f};
    float ramRatio{0.32f};
    float diskRatio{0.48f};
    CpuTicks prevTicks{};
    std::deque<float> cpuHistory; // 16 Halbsamples -> 8 Braille-Spalten

    void init() {
        const char* u = std::getenv("USER");
        std::string user = u ? u : "";
        if (user.empty()) {
            if (struct passwd* pw = ::getpwuid(::geteuid())) user = pw->pw_name;
            else user = "finn";
        }
        char host[128]{};
        if (::gethostname(host, sizeof(host) - 1) != 0 || host[0] == '\0') std::snprintf(host, sizeof(host), "finnos");
        userHost = user + "@" + host;

        osShort = readStaticOs();
        if (osShort.size() > 14) osShort.resize(14);

        struct utsname uts{};
        kernel = (::uname(&uts) == 0) ? (std::string(uts.release) + " (" + uts.machine + ")") : "Linux";

        const char* desk = std::getenv("XDG_CURRENT_DESKTOP");
        const char* wl = std::getenv("WAYLAND_DISPLAY");
        session = desk ? std::string(desk) + (wl ? " · Wayland" : "") : (wl ? "finn-comp · Wayland" : "Linux TTY");
        sessionTag = wl ? "wayland" : "tty";

        const char* sh = std::getenv("SHELL");
        std::string shName = sh ? sh : "sh";
        if (const size_t p = shName.rfind('/'); p != std::string::npos) shName = shName.substr(p + 1);
        const char* tp = std::getenv("TERM_PROGRAM");
        shell = shName + " · " + (tp ? std::string(tp) : "finn-terminal");

        const char* qt = std::getenv("QT_QPA_PLATFORMTHEME");
        uiKit = qt ? (std::string("Qt6 · ") + qt) : "FinnSDK · libfinnstyle.so";
        display = readStaticDisplay();
        // Home-abbreviated working directory for the Dir row.
        {
            char cwb[PATH_MAX]{};
            if (::getcwd(cwb, sizeof(cwb) - 1) == nullptr) std::snprintf(cwb, sizeof(cwb), "~");
            std::string home = (std::getenv("HOME") ? std::getenv("HOME") : "");
            std::string dir = cwb;
            if (!home.empty() && dir.rfind(home, 0) == 0) {
                dir = "~" + dir.substr(home.size());
            }
            if (dir.size() > 26) dir = "~/" + dir.substr(dir.rfind('/') + 1);
            cwd = dir;
        }
        cpuName = readStaticCpu();
        gpuName = readStaticGpu();
        pkgs = countPacman();
        prevTicks = readCpuTicks();
        cpuHistory.assign(16, 0.12f);
        refresh(false);
    }

    void refresh(bool sampleCpuDelta = true) {
        if (sampleCpuDelta) {
            const CpuTicks now = readCpuTicks();
            if (now.total > prevTicks.total) {
                const uint64_t dt = now.total - prevTicks.total;
                const uint64_t di = (now.idle >= prevTicks.idle) ? (now.idle - prevTicks.idle) : 0;
                cpuRatio = clampf(float(dt - di) / float(dt), 0.0f, 1.0f);
                cpuHistory.push_back(cpuRatio);
                while (cpuHistory.size() > 16) cpuHistory.pop_front();
                prevTicks = now;
            }
        }

        double up = 0.0;
        { std::ifstream f("/proc/uptime"); f >> up; }
        const long sec = static_cast<long>(up);
        const long d = sec / 86400;
        const long h = (sec / 3600) % 24;
        const long m = (sec / 60) % 60;
        const long s = sec % 60;
        char ubuf[48];
        if (d > 0) std::snprintf(ubuf, sizeof(ubuf), "%ldd %02ld:%02ld:%02ld", d, h, m, s);
        else       std::snprintf(ubuf, sizeof(ubuf), "%ldh %02ldm %02lds", h, m, s);
        uptimeLive = ubuf;
        if (pkgs > 0) uptimeLive += " · " + std::to_string(pkgs) + " pkgs";

        {
            std::ifstream lf("/proc/loadavg");
            std::string l1, l5;
            if (lf >> l1 >> l5) loadAvg = l1 + " " + l5;
        }
        cpuTempC = readCpuTempC();

        uint64_t tot = 0, avail = 0;
        {
            std::ifstream mf("/proc/meminfo");
            std::string k, u;
            uint64_t v = 0;
            while (mf >> k >> v >> u) {
                if (k == "MemTotal:") tot = v;
                else if (k == "MemAvailable:") avail = v;
            }
        }
        if (tot > 0) {
            const uint64_t used = (tot >= avail) ? (tot - avail) : 0;
            char mbuf[32];
            std::snprintf(mbuf, sizeof(mbuf), "%.1f / %.0f GiB",
                          double(used) / 1048576.0, double(tot) / 1048576.0);
            ramText = mbuf;
            ramRatio = clampf(float(used) / float(tot), 0.0f, 1.0f);
        } else {
            ramText = "n/a";
        }

        struct statvfs vfs{};
        if (::statvfs("/", &vfs) == 0 && vfs.f_blocks > 0) {
            const double tg = (double(vfs.f_blocks) * double(vfs.f_frsize)) / 1073741824.0;
            const double ag = (double(vfs.f_bavail) * double(vfs.f_frsize)) / 1073741824.0;
            const double ug = std::max(0.0, tg - ag);
            char dbuf[32];
            std::snprintf(dbuf, sizeof(dbuf), "%.0f / %.0f GiB", ug, tg);
            diskText = dbuf;
            diskRatio = clampf(float(ug / tg), 0.0f, 1.0f);
        }
    }

    std::string buildBrailleSparkline(size_t cols = 8) const {
        static constexpr int kLeft[4]  = {0x40, 0x04, 0x02, 0x01};
        static constexpr int kRight[4] = {0x80, 0x20, 0x10, 0x08};
        std::string out;
        out.reserve(cols * 3);
        for (size_t i = 0; i < cols; ++i) {
            const size_t li = i * 2;
            const size_t ri = i * 2 + 1;
            const float lv = (li < cpuHistory.size()) ? cpuHistory[li] : 0.05f;
            const float rv = (ri < cpuHistory.size()) ? cpuHistory[ri] : 0.05f;
            const int lh = std::clamp(int(std::ceil(lv * 4.0f)), 1, 4);
            const int rh = std::clamp(int(std::ceil(rv * 4.0f)), 1, 4);
            uint8_t bits = 0;
            for (int y = 0; y < lh; ++y) bits = static_cast<uint8_t>(bits | kLeft[y]);
            for (int y = 0; y < rh; ++y) bits = static_cast<uint8_t>(bits | kRight[y]);
            appendUtf8(out, 0x2800u + bits);
        }
        return out;
    }
};

size_t utf8Cols(std::string_view s) noexcept {
    size_t n = 0;
    for (unsigned char b : s) {
        if ((b & 0xC0u) != 0x80u) ++n;
    }
    return n;
}

std::string fitStr(std::string_view s, size_t w) {
    const size_t cols = utf8Cols(s);
    if (cols <= w) {
        std::string out(s);
        out.append(w - cols, ' ');
        return out;
    }
    // Wortfreundlich: wenn an einer Wortgrenze geschnitten werden kann, dort
    // kuerzen statt mitten im Wort ("i3-12100F" statt "12th G~").
    size_t cut = (w >= 2) ? (w - 1) : w;
    size_t seen = 0;
    size_t lastBreak = 0;
    bool hasBreak = false;
    for (size_t i = 0; i < s.size() && seen < cut; ++i) {
        const unsigned char ch = static_cast<unsigned char>(s[i]);
        const bool start = (ch & 0xC0) != 0x80;
        if (start && seen > 0 && s[i] == ' ') {
            lastBreak = seen; hasBreak = true;
        }
        if (start) ++seen;
    }
    if (hasBreak && lastBreak >= 3 && cut - lastBreak >= 2) {
        std::string out(s.substr(0, lastBreak));
        const size_t bc = utf8Cols(out);
        if (bc < w) out.append(w - bc, ' ');
        return out;
    }
    const size_t keep = (w >= 2) ? (w - 1) : w;
    std::string out;
    out.reserve(s.size());
    seen = 0;
    for (size_t i = 0; i < s.size();) {
        const unsigned char b = static_cast<unsigned char>(s[i]);
        size_t len = 1;
        if ((b & 0xE0u) == 0xC0u) len = 2;
        else if ((b & 0xF0u) == 0xE0u) len = 3;
        else if ((b & 0xF8u) == 0xF0u) len = 4;
        len = std::min(len, s.size() - i);
        if (seen + 1 > keep) break;
        out.append(s.substr(i, len));
        ++seen;
        i += len;
    }
    if (w >= 2) { out.push_back('~'); ++seen; }
    while (seen < w) { out.push_back(' '); ++seen; }
    return out;
}

std::string decodeStr(std::string_view v, float ratio, int row, int frame) {
    if (ratio >= 0.99f) return std::string(v);
    static constexpr std::string_view kHex = "0123456789abcdef.:";
    const size_t locked = static_cast<size_t>(std::floor(float(v.size()) * ratio));
    std::string out;
    out.reserve(v.size());
    for (size_t i = 0; i < v.size(); ++i) {
        const char ch = v[i];
        if (ch == ' ' || ch == '/' || ch == '(' || ch == ')' || ch == ':' || i < locked) {
            out.push_back(ch);
        } else if (i > locked + 5) {
            out.push_back(' ');
        } else {
            const size_t idx = static_cast<size_t>(hash01(int(i), row, frame * 7 + 3) * float(kHex.size()));
            out.push_back(kHex[std::min(idx, kHex.size() - 1)]);
        }
    }
    return out;
}

// Balkenstil 3: Block-Meter mit weicher Zwischenstufe (▓ / ▒ / ░) + Idle-Shimmer
void drawShimmerBlockBar(ScreenBuffer& buf, int r, int c, float ratio, int width,
                         RGB fillCol, RGB trackCol, float idleSec, bool isIdle, bool isLight) {
    const float exact = clampf(ratio, 0.0f, 1.0f) * float(width);
    const int full = static_cast<int>(std::floor(exact));
    const float frac = exact - float(full);
    const float shimmerPos = isIdle ? (std::fmod(idleSec * 3.1f, float(width) + 6.0f) - 2.0f) : -9.0f;

    for (int i = 0; i < width; ++i) {
        if (i < full) {
            const float dist = std::fabs(float(i) - shimmerPos);
            const float sheen = isIdle ? std::exp(-(dist * dist) * 1.1f) * 0.12f : 0.0f;
            const RGB col = (sheen > 0.01f) ? boostOklab(fillCol, isLight ? -sheen * 0.5f : sheen, 0.9f) : fillCol;
            buf.at(r, c + i) = Cell{U'\u2593', col, std::nullopt, 0};
        } else if (i == full && frac >= 0.35f) {
            buf.at(r, c + i) = Cell{U'\u2592', fillCol, std::nullopt, 0};
        } else {
            buf.at(r, c + i) = Cell{U'\u2591', trackCol, std::nullopt, 2};
        }
    }
}

// Hacker-Theme: fallende Matrix-Regen-Spalten waehrend des Resolve. Zeichnet
// nur in leere Zellen, deterministisch pro Frame, gruen-mono.
void drawMatrixRain(ScreenBuffer& buf, const Theme& th, const AnimParams& ap, const Config& cfg) {
    // Resolve: dichter Regen. Idle: dezent weiterlaufender Regen (die
    // Deterministik pro Frame raeumt verlassene Zellen selbst ab).
    if (!th.custom && cfg.rainLevel <= 0) return; // Nicht-Hacker: Regen nur via [m]
    const bool resolving = ap.resolveT < 0.995f;
    if (!resolving && !ap.isIdle) return;
    // Nicht-Hacker-Themes: Regen dezent und blasser, damit der Panel-Look bleibt.
    const float dimming = th.custom ? 1.0f : 0.45f;
    static constexpr char32_t kGlyphs[] = {
        U'0', U'1', U'<', U'>', U'/', U'\\', U'#', U'*', U'+', U':', U';', U'=',
        U'\u2591', U'\u2592', U'\u2800', U'\u2801', U'\u2840', U'\u2880',
    };
    static int idleTick = 0;
    const int t = ap.isIdle ? (idleTick += 1) : ap.resolveFrame;
    float keep = 1.0f;
    float tailBoost = 0.0f;
    // R8-1: Code-Regen ausschließlich im Hacker-Theme (th.custom) — in allen
    // anderen Schemes bleibt er aus, egal was fetch.conf sagt (früher lief
    // rainLevel>0 in jedem Theme und liess den Standard permanent regnen).
    // Im Hacker-Theme steuert der Rain-Level weiterhin: 0=aus, 1=dezent, 2=stark.
    if (!th.custom) return;
    if (cfg.rainLevel == 0) return;
    if (cfg.rainLevel == 1) keep = resolving ? 0.55f : 0.30f;
    if (cfg.rainLevel == 2) { keep = 1.0f; tailBoost = 4.0f; }
    for (int c = 0; c < buf.cols; ++c) {
        if (hash01(c, 9, 13) > keep) continue;
        const float speed = (resolving ? 0.85f : 0.55f) + hash01(c, 0, 97) * (cfg.rainLevel == 2 ? 3.2f : 2.4f);
        const float phase = hash01(c, 1, 37) * float(buf.rows + 8);
        const float headF = std::fmod(phase + float(t) * speed, float(buf.rows + 12));
        const int head = static_cast<int>(headF) - 2;
        if (head < 0 || head >= buf.rows) continue;
        const int tail = head - (3 + static_cast<int>(hash01(c, 2, 59) * 9.0f) + static_cast<int>(tailBoost));
        for (int r = std::max(0, tail); r <= std::min(buf.rows - 1, head); ++r) {
            Cell& cell = buf.at(r, c);
            if (cell.cp != U' ') continue; // nie ueber Inhalt schreiben
            const float depth = float(head - r) / 6.0f;
            const uint8_t a = depth < 0.35f ? 0 : 1;
            RGB col = depth < 0.35f ? th.fg
                                    : RGB{uint8_t(th.fg.r / (2 + int(depth * 5.0f))),
                                          uint8_t(th.fg.g / (2 + int(depth * 5.0f))),
                                          uint8_t(th.fg.b / (2 + int(depth * 5.0f)))};
            if (r == head) col = th.borderGlow; // heller Kopf
            if (dimming < 1.0f) {
                col = RGB{uint8_t(col.r * dimming), uint8_t(col.g * dimming), uint8_t(col.b * dimming)};
            }
            const size_t gi = static_cast<size_t>(hash01(c, r * 11 + t, 113) * 17.99f);
            cell = Cell{kGlyphs[gi < 18 ? gi : 0], col, std::nullopt, a};
        }
    }
}

void buildScreen(ScreenBuffer& buf, const Config& cfg, const LiveTelemetry& tel,
                 RGB termBg, const AnimParams& ap, bool stacked, bool paused,
                 bool finalClean, size_t lastDeltaBytes,
                 int* outLogoRow = nullptr, int* outLogoCol = nullptr,
                 int* outLogoCols = nullptr, int* outLogoRows = nullptr) {
    const Theme& th = allThemes()[cfg.themeIdx];

    // Responsive: in schmalen Panes (Split) Logo verkleinern, unter ~46
    // Spalten ganz weglassen — das Panel bleibt immer voll lesbar.
    int logoCols = cfg.logoCols;
    const int termW = getTerminalWidth();
    if (termW > 8 && termW < 50) logoCols = 0;
    else if (termW > 8 && termW < 68) logoCols = std::min(logoCols, 20);
    // Dynamische Innenbreite: die Box passt sich dem Pane an (Split!), statt
    // mit fixen 44 Spalten ueber den Rand zu laufen. Balken-Spalten entfallen,
    // wenn der Platz nicht reicht.
    int kInnerW = 44;
    {
        const int overhead = 2 + logoCols + (logoCols ? 4 : 0) + 4; // Rand+Logo+Boxrahmen
        kInnerW = std::clamp(termW - overhead, 16, 48);
    }
    const bool wideBox = kInnerW >= 36 && cfg.showBars;
    const int valW = wideBox ? std::min(20, kInnerW - 28) : (kInnerW - 11);
    const int boxW = kInnerW + 2;

    const int logoRows = logoCols / 2;
    const int boxRows = 14 + (cfg.showSwatches ? 1 : 0);
    const int hintRows = (cfg.showHints && !finalClean) ? 1 : 0;

    int totalCols = stacked ? (boxW + 4) : (2 + logoCols + (logoCols ? 4 : 0) + boxW + 2);
    int rainRows = 0;
    if (th.custom || cfg.rainLevel > 0) {
        // Regen-Rand nur, wenn er ins Terminal passt — ein ueberhoehender
        // Buffer wuerde beim ANSI-Adressieren in die oberen Zeilen wappen.
        rainRows = std::max(0, std::min(6, getTerminalHeight() - 4
                                        - (stacked ? (logoRows + 1 + boxRows + hintRows)
                                                   : (std::max(logoRows, boxRows) + hintRows))));
        // Seitlich Platz für den Regen: Buffer auf Terminalbreite erweitern.
        if (rainRows > 0 || th.custom) {
            totalCols = std::max(totalCols, std::min(getTerminalWidth(), 120));
        }
    }
    int totalRows = stacked ? (logoRows + 1 + boxRows + hintRows) : (std::max(logoRows, boxRows) + hintRows);
    totalRows += rainRows;
    // Hacker-Theme: die Matrix-Regen braucht Platz — Frame so breit wie das
    // Terminal (deckelt auf 120 Spalten).
    if (th.custom) {
        const int termW = getTerminalWidth();
        if (termW > 20) totalCols = std::max(totalCols, std::min(termW, 120));
    }
    // Regen-Rand: einige Zeilen extra unter dem Panel, damit der Regen an
    // den Seiten des Terminals weiterläuft (Hacker immer, sonst via [m]).
    buf.resize(totalRows, totalCols);

    const int logoR = stacked ? 0 : (std::max(logoRows, boxRows) - logoRows) / 2;
    const int logoC = stacked ? std::max(2, (totalCols - logoCols) / 2) : 2;
    const int boxR = stacked ? (logoRows + (logoRows ? 1 : 0))
                             : (std::max(logoRows, boxRows) - boxRows) / 2;
    const int boxC = stacked ? 2 : (2 + logoCols + (logoCols ? 4 : 0));

    if (logoCols > 0) {
        // Responsive Logo-Breite an die Zeichnung durchreichen — sonst
        // zeichnet drawLogoInto mit der vollen Breite und das Layout rechnet
        // mit der schmalen (Overlap im Split!).
        Config lcfg = cfg;
        lcfg.logoCols = logoCols;
        drawLogoInto(buf, logoR, logoC, lcfg, th, termBg, ap, cfg.logoImage);
        if (outLogoRow) *outLogoRow = logoR;
        if (outLogoCol) *outLogoCol = logoC;
        if (outLogoCols) *outLogoCols = logoCols;
        if (outLogoRows) *outLogoRows = logoRows;
    }

    // Hacker-Theme: Matrix-Regen legt sich ueber die leeren Bereiche.
    drawMatrixRain(buf, th, ap, cfg);

    const float barT = ap.isIdle ? 1.0f : easeOutCubic(clampf((ap.resolveT - 0.14f) / 0.86f, 0.0f, 1.0f));
    const float revealT = ap.isIdle ? 1.0f : easeOutCubic(clampf(ap.resolveT / 0.78f, 0.0f, 1.0f));
    const float pulse = ap.isIdle ? (0.5f + 0.5f * std::sin(ap.idleSec * 2.4f)) : 1.0f;
    const RGB dotCol = boostOklab(th.ok, th.isLight ? -pulse * 0.04f : (pulse - 0.35f) * 0.14f);
    const RGB borderTop = (ap.sweepStrength > 0.02f)
        ? mixOklab(th.subtle, th.borderGlow, clampf(ap.sweepStrength * 3.8f, 0.0f, 0.85f))
        : th.subtle;

    auto lineVisible = [&](int idx) -> std::pair<bool, uint8_t> {
        if (revealT >= 0.995f) return {true, 0};
        const float thres = (float(idx) / float(boxRows)) * 0.80f;
        if (revealT < thres) return {false, 0};
        return {true, uint8_t((revealT - thres) < 0.09f ? 2 : 0)};
    };

    auto valFmt = [&](const std::string& raw, int idx) {
        if (ap.isIdle || ap.resolveT >= 0.92f) return raw;
        return decodeStr(raw, clampf((ap.resolveT - float(idx) * 0.025f) / 0.60f, 0.0f, 1.0f), idx, ap.resolveFrame);
    };

    // Zeile 0: Kopfrahmen mit pulsierendem Session-Punkt
    if (auto [vis, dim] = lineVisible(0); vis) {
        // Kopf: userHost dem schmalen Pane anpassen, damit ╰-Rahmen und
        // Session-Tag nie überstehen.
        // Ganz schmale Panes: Session-Tag weglassen, damit der Kopf passt.
        const bool showTag = kInnerW >= 20;
        int uhCap = 22;
        const int sessionCols = showTag ? int(utf8Cols(tel.sessionTag)) : 0;
        const int headRoom = kInnerW - sessionCols - (showTag ? 9 : 4);
        if (headRoom < uhCap) uhCap = std::max(4, headRoom);
        const std::string uh = (utf8Cols(tel.userHost) > size_t(uhCap)) ? fitStr(tel.userHost, size_t(uhCap)) : tel.userHost;
        const int dashCount = std::max(1, kInnerW - int(utf8Cols(uh)) - sessionCols - (showTag ? 7 : 2));
        std::string dashes;
        for (int i = 0; i < dashCount; ++i) dashes += "\u2500";
        int x = boxC;
        buf.putUtf8(boxR, x, "\u256D\u2500 ", borderTop, dim); x += 3;
        buf.putUtf8(boxR, x, uh, th.accent, uint8_t(1 | dim)); x += int(utf8Cols(uh));
        buf.putUtf8(boxR, x, " " + dashes, borderTop, dim); x += dashCount + 1;
        if (showTag) {
            buf.putUtf8(boxR, x, " \u25CF", dotCol, dim); x += 2;
            buf.putUtf8(boxR, x, " " + tel.sessionTag + " ", th.muted, dim);
        }
        buf.putUtf8(boxR, boxC + boxW - 1, "\u256E", borderTop, dim);
    }

    auto putKv = [&](int rowOff, std::string_view label, const std::string& val, int idx) {
        auto [vis, dim] = lineVisible(rowOff);
        if (!vis) return;
        const int r = boxR + rowOff;
        buf.putUtf8(r, boxC, "\u2502 ", th.subtle, dim);
        buf.putUtf8(r, boxC + 2, fitStr(std::string(label), 9), th.muted, dim);
        std::string shown = valFmt(val, idx);
        if (int(utf8Cols(shown)) > std::max(8, valW)) {
            // Kompakt-Fallback: alles ab dem ersten " · " wegwerfen, damit
            // der Kern des Werts lesbar bleibt ("FinnOS" statt "FinnOS · 7.~").
            const auto sep = shown.find(" \u00b7 ");
            if (sep != std::string::npos) shown.resize(sep);
        }
        buf.putUtf8(r, boxC + 11, fitStr(shown, valW), th.fg, dim);
        buf.putUtf8(r, boxC + boxW - 2, " \u2502", th.subtle, dim);
    };

    putKv(1, "OS",      tel.osShort + " \u00b7 " + tel.kernel, 1);
    putKv(2, "Session", tel.session, 2);
    putKv(3, "Shell",   tel.shell, 3);
    putKv(4, "UI Kit",  tel.uiKit, 4);
    putKv(5, "Display", tel.display, 5);
    if (valW < 16) {
        std::string up = tel.uptimeLive;
        const auto pk = up.find(" · ");
        if (pk != std::string::npos) up.resize(pk);
        std::string compact;
        for (const char ch : up) if (ch != ' ') compact += ch;
        putKv(6, "Uptime", compact, 6);
    } else {
        putKv(6, "Uptime", tel.uptimeLive, 6);
    }
    putKv(7, "Dir",     tel.cwd, 12);

    if (auto [vis, dim] = lineVisible(8); vis) {
        std::string mid = "\u251C";
        for (int i = 0; i < kInnerW; ++i) mid += "\u2500";
        mid += "\u2524";
        buf.putUtf8(boxR + 8, boxC, mid, borderTop, dim);
    }

    // Zeile 9: CPU + Live-Braille-Sparkline
    if (auto [vis, dim] = lineVisible(9); vis) {
        const int r = boxR + 9;
        std::string cpuLabel = tel.cpuName;
        // Schmaler Split: laestige Praefixe ("12th Gen ") streichen.
        if (valW <= 20) {
            const auto gen = cpuLabel.find("Gen ");
            if (gen != std::string::npos) cpuLabel = cpuLabel.substr(gen + 4);
        }
        if (tel.cpuTempC) {
            const std::string tStr = " " + std::to_string(*tel.cpuTempC) + "C";
            cpuLabel = fitStr(cpuLabel, std::max(3, valW - int(tStr.size()))) + tStr;
        }
        buf.putUtf8(r, boxC, "\u2502 ", th.subtle, dim);
        buf.putUtf8(r, boxC + 2, fitStr("CPU", 9), th.muted, dim);
        buf.putUtf8(r, boxC + 11, fitStr(valFmt(cpuLabel, 7), valW), th.fg, dim);
        if (wideBox) {
            const int bx = boxC + 11 + valW + 2;
            buf.putUtf8(r, bx, tel.buildBrailleSparkline(8), th.ok, dim);
            char pct[8];
            std::snprintf(pct, sizeof(pct), " %3d%%", int(std::lround(tel.cpuRatio * barT * 100.0f)));
            buf.putUtf8(r, bx + 8, pct, th.muted, dim);
        }
        buf.putUtf8(r, boxC + boxW - 2, " \u2502", th.subtle, dim);
    }

    // Zeile 9: GPU + Load Average
    {
        std::string g = tel.gpuName;
        if (!tel.loadAvg.empty() && g.size() < 22) g += " · " + tel.loadAvg;
        putKv(10, "GPU", g, 8);
    }

    auto putMeter = [&](int rowOff, std::string_view label, const std::string& val,
                        float ratio, RGB col, float phaseOff, int idx) {
        auto [vis, dim] = lineVisible(rowOff);
        if (!vis) return;
        const int r = boxR + rowOff;
        buf.putUtf8(r, boxC, "\u2502 ", th.subtle, dim);
        buf.putUtf8(r, boxC + 2, fitStr(std::string(label), 9), th.muted, dim);
        buf.putUtf8(r, boxC + 11, fitStr(valFmt(val, idx), valW), th.fg, dim);
        if (wideBox) {
            const int bx = boxC + 11 + valW + 2;
            const RGB dynCol = (ratio > 0.82f) ? th.hot : col;
            drawShimmerBlockBar(buf, r, bx, ratio * barT, 8, dynCol, th.subtle,
                                ap.idleSec + phaseOff, ap.isIdle, th.isLight);
            char pct[8];
            std::snprintf(pct, sizeof(pct), " %3d%%", int(std::lround(ratio * barT * 100.0f)));
            buf.putUtf8(r, bx + 8, pct, th.muted, dim);
        }
        buf.putUtf8(r, boxC + boxW - 2, " \u2502", th.subtle, dim);
    };

    putMeter(11, "RAM",    tel.ramText,  tel.ramRatio,  th.accent, 0.0f, 9);
    putMeter(12, "Disk /", tel.diskText, tel.diskRatio, th.warn,   1.3f, 10);

    if (auto [vis, dim] = lineVisible(13); vis) {
        std::string bot = "\u2570";
        for (int i = 0; i < kInnerW; ++i) bot += "\u2500";
        bot += "\u256F";
        buf.putUtf8(boxR + 13, boxC, bot, th.subtle, dim);
    }

    // Zeile 14: Farb-Swatches mit wanderndem Idle-Glanzpunkt
    if (cfg.showSwatches) {
        if (auto [vis, dim] = lineVisible(14); vis) {
            const int r = boxR + 14;
            // Schmale Panes: erst Label-Platz reservieren, dann so viele
            // Swatches zeichnen, wie passen — nie ueber den Boxrand hinaus.
            const int labelCols = int(utf8Cols(th.label));
            int room = kInnerW - 2 - (labelCols > 0 ? labelCols + 1 : 0);
            size_t drawN = th.swatches.size();
            if (room < int(drawN) * 3) {
                if (room < 6) {
                    drawN = 0;          // zu eng: Label zeigen, Swatches opfern
                } else {
                    drawN = size_t(std::max(2, room / 3));
                }
            }
            int x = boxC + 2;
            const float activeIdx = ap.isIdle ? std::fmod(ap.idleSec * 2.2f, 14.0f) : -9.0f;
            for (size_t i = 0; i < drawN; ++i) {
                const bool on = barT >= (float(i) + 0.5f) / float(drawN);
                const float d = std::fabs(float(i) - activeIdx);
                const float hi = (ap.isIdle && d < 1.2f) ? (1.0f - d / 1.2f) * 0.14f : 0.0f;
                const RGB c = on ? boostOklab(th.swatches[i], th.isLight ? -hi * 0.5f : hi) : th.subtle;
                buf.putUtf8(r, x, "\u2501\u2501", c, on ? dim : uint8_t(2));
                x += 3;
            }
            if (x + 1 + labelCols <= boxC + kInnerW) {
                buf.putUtf8(r, x + 1, std::string(th.label), th.subtle, dim);
            }
        }
    }

    // Dezente Live-Hotkey-Zeile (wird beim Beenden automatisch entfernt)
    if (hintRows > 0) {
        const char* shTag = (cfg.shader == ShaderMode::HalfBlock) ? "half"
                          : (cfg.shader == ShaderMode::Quadrant)  ? "quad" : "braille";
        const char* rainTag = (cfg.rainLevel == 0) ? "aus" : (cfg.rainLevel == 1) ? "rain" : "RAIN";
        char hint[140];
        std::snprintf(hint, sizeof(hint),
                      "  [1-9] theme  [s] %s  [m] %s  [r] replay  [p] %s  [q] quit  ·  \u0394 %.2f KB",
                      shTag, rainTag, paused ? "resume" : "pause", double(lastDeltaBytes) / 1024.0);
        buf.putUtf8(totalRows - 1, 0, hint, th.muted, 0);
    }
}

bool parseHex(std::string_view hex, RGB& out) noexcept {
    if (!hex.empty() && hex.front() == '#') hex.remove_prefix(1);
    if (hex.size() != 6) return false;
    unsigned r = 0, g = 0, b = 0;
    if (std::sscanf(std::string(hex).c_str(), "%2x%2x%2x", &r, &g, &b) != 3) return false;
    out = {uint8_t(r), uint8_t(g), uint8_t(b)};
    return true;
}

void printHelp() {
    std::puts(
        "finn-fetch (Edition 2 — OKLab + Live-Idle + Diff-Renderer) · FinnOS\n\n"
        "Optionen:\n"
        "  --once                    Nach dem 340-ms-Resolve direkt beenden (kein Idle)\n"
        "  --idle-quiet              Idle-Animationen ohne Tastensteuerung (Auto-Banner)\n"
        "  --no-anim                 Sofortiger statischer Ruhe-Frame (0 ms)\n"
        "  --idle-secs=N             Idle automatisch nach N Sekunden sauber beenden\n"
        "  --fps=N                   Idle-Bildrate (10..60, Standard: 24)\n"
        "  --ms=N                    Resolve-Dauer in ms (80..1000, Standard: 340)\n"
        "  --theme=NAME              finnos | dracula | nord | gruvbox-dark | tokyo-night |\n"
        "                            solarized-light | hacker | <eigenes Theme>\n"
        "  --shader=MODE             halfblock | quadrant | braille\n"
        "  --color=MODE              24 | 256 | 16 | none\n"
        "  --bg=#RRGGBB              Terminal-Hintergrund für AA manuell setzen\n"
        "  --no-osc11                OSC-11 Hintergrundabfrage deaktivieren\n"
        "  --no-hints                Hotkey-Fußzeile im Idle ausblenden\n"
        "  --bench                   Byte- & Delta-Zusammenfassung auf stderr\n"
        "  -h, --help                Diese Hilfe anzeigen"
    );
}

} // namespace finn::ultra

static bool theme_given = false;

int main(int argc, char** argv) {
    using namespace finn::ultra;
    Config cfg{};
    if (std::getenv("NO_COLOR") != nullptr) cfg.depth = ColorDepth::NoColor;

    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "-h" || a == "--help") { printHelp(); return 0; }
        else if (a == "--version") { std::puts("finn-fetch 3.0.0"); return 0; }
        else if (a == "--once")         cfg.idle = false;
        else if (a == "--no-anim")      { cfg.animate = false; cfg.idle = false; }
        else if (a == "--no-osc11")     cfg.probeOsc11 = false;
        else if (a == "--no-hints")     cfg.showHints = false;
        else if (a == "--bench")        cfg.bench = true;
        else if (a.rfind("--ms=", 0) == 0) {
            cfg.resolveMs = std::clamp(std::atoi(std::string(a.substr(5)).c_str()), 80, 1000);
        } else if (a.rfind("--fps=", 0) == 0) {
            cfg.idleFps = std::clamp(std::atoi(std::string(a.substr(6)).c_str()), 10, 60);
        } else if (a.rfind("--idle-secs=", 0) == 0) {
            cfg.idleMaxSecs = std::max(0.0, std::atof(std::string(a.substr(12)).c_str()));
        } else if (a.rfind("--shader=", 0) == 0) {
            const auto v = a.substr(9);
            if (v == "halfblock") cfg.shader = ShaderMode::HalfBlock;
            else if (v == "quadrant") cfg.shader = ShaderMode::Quadrant;
            else if (v == "braille") cfg.shader = ShaderMode::Braille;
        } else if (a.rfind("--color=", 0) == 0) {
            const auto v = a.substr(8);
            if (v == "24" || v == "truecolor") cfg.depth = ColorDepth::TrueColor;
            else if (v == "256") cfg.depth = ColorDepth::Ansi256;
            else if (v == "16") cfg.depth = ColorDepth::Ansi16;
            else if (v == "none" || v == "0") cfg.depth = ColorDepth::NoColor;
        } else if (a.rfind("--theme=", 0) == 0) {
            const auto v = a.substr(8);
            theme_given = true;
            for (size_t idx = 0; idx < allThemes().size(); ++idx) {
                if (allThemes()[idx].id == v) cfg.themeIdx = idx;
            }
        } else if (a == "--idle-quiet") {
            cfg.quietIdle = true;
            cfg.showHints = false;
        } else if (a.rfind("--logo=", 0) == 0) {
        const auto v = a.substr(7);
        cfg.logoImage = (v == "image" || v == "1");
        if (v == "ascii" || v == "0") cfg.logoImage = false;
    } else if (a.rfind("--bg=", 0) == 0) {
            RGB parsed{};
            if (parseHex(a.substr(5), parsed)) cfg.bgOverride = parsed;
        }
    }

    const char* term = std::getenv("TERM");
    const bool tty = ::isatty(STDOUT_FILENO) != 0
                  && std::getenv("CI") == nullptr
                  && std::getenv("NO_COLOR") == nullptr
                  && (!term || std::strcmp(term, "dumb") != 0);
    if (!tty) { cfg.animate = false; cfg.idle = false; }

    std::optional<RGB> probedBg;
    if (!cfg.bgOverride && cfg.probeOsc11 && tty && cfg.depth == ColorDepth::TrueColor) {
        probedBg = queryOsc11Background(250);
    }
    // Geteilte Fetch-Konfiguration anwenden (Panel/Hooks schreiben hierher).
    {
        const FetchConf conf = readFetchConf();
        if (conf.rain >= 0) cfg.rainLevel = conf.rain;
        if (conf.shader == 1) cfg.shader = ShaderMode::Quadrant;
        else if (conf.shader == 2) cfg.shader = ShaderMode::Braille;
        else if (conf.shader == 0) cfg.shader = ShaderMode::HalfBlock;
        if (conf.logo == 0) cfg.logoImage = false;
    }

    // Follow the terminal scheme by name (finn-terminal exports
    // FINN_TERM_THEME); fall back to light/dark matching via OSC 11.
    if (!theme_given) {
        if (const char* envTheme = std::getenv("FINN_TERM_THEME")) {
            for (size_t idx = 0; idx < allThemes().size(); ++idx) {
                if (allThemes()[idx].label == envTheme) { cfg.themeIdx = idx; break; }
            }
        }
    }
    if (!theme_given && allThemes()[cfg.themeIdx].id == "finnos") {
        const RGB bg = cfg.bgOverride ? *cfg.bgOverride
                     : (probedBg ? *probedBg : allThemes()[cfg.themeIdx].defaultBg);
        const float lum = 0.2126f * bg.r + 0.7152f * bg.g + 0.0722f * bg.b;
        if (lum > 150.0f && !allThemes()[cfg.themeIdx].isLight) {
            for (size_t idx = 0; idx < allThemes().size(); ++idx) {
                if (allThemes()[idx].isLight) { cfg.themeIdx = idx; break; }
            }
        }
    }
    auto activeBg = [&]() noexcept -> RGB {
        if (cfg.bgOverride) return *cfg.bgOverride;
        if (probedBg) return *probedBg;
        return allThemes()[cfg.themeIdx].defaultBg;
    };

    cfg.bgTrusted = probedBg.has_value() || cfg.bgOverride.has_value();

    // Logo als Bild: Kitty-Grafik-Support und Zellgroesse erfragen. Ohne
    // Bestaetigung faellt das Logo auf die klassische Glyphendarstellung
    // zurueck — nie Base64-Muell im Schirm.
    KittyProbe kitty{};
    bool kittyOk = false;
    if (cfg.logoImage && tty && cfg.depth == ColorDepth::TrueColor) {
        kitty = probeKittyGraphics(250);
        kittyOk = kitty.ack && kitty.cellW > 0 && kitty.cellH > 0;
        if (!kittyOk) cfg.logoImage = false;
        gKittyActive = kittyOk;
    }
    // Frischer Start: alte Logo-Platzierungen und Bilder wegwerfen und den
    // Schirm raemen — dann landet das Banner nie ueber dem alten.
    if (tty) {
        writeAll("\x1b_Ga=d,A=1,q=2\x1b\\\x1b[H\x1b[2J");
        std::fflush(stdout);
    }
    int kittyLastCols = -1;
    size_t kittyLastTheme = static_cast<size_t>(-1);
    RGB kittyLastBg{};

    LiveTelemetry tel{};
    tel.init();
    FrameDiffRenderer renderer{};
    ScreenBuffer screen{};

    auto isStacked = [&]() noexcept { return getTerminalWidth() < (cfg.logoCols + 58); };

    // Logo-Bitmap bei Groessen-/Farbwechsel neu uebertragen (id=1 ersetzt).
    auto ensureKittyImage = [&](int logoCols) {
        if (!kittyOk || logoCols <= 0) return;
        const int logoRows = logoCols / 2;
        if (logoCols == kittyLastCols && kittyLastTheme == cfg.themeIdx
            && kittyLastBg == activeBg()) return;
        const int W = logoCols * kitty.cellW;
        const int H = logoRows * kitty.cellH;
        if (W <= 0 || H <= 0 || W > 2048 || H > 2048) return;
        AnimParams rest{};
        const auto px = renderLogoBitmap(W, H, cfg, allThemes()[cfg.themeIdx], activeBg(), rest);
        transmitKittyImage(px, W, H, 1);
        kittyLastCols = logoCols;
        kittyLastTheme = cfg.themeIdx;
        kittyLastBg = activeBg();
    };

    if (!cfg.animate) {
        AnimParams rest{};
        int lgoR = 0, lgoC = 0, lgoCols = 0, lgoRows = 0;
        buildScreen(screen, cfg, tel, activeBg(), rest, isStacked(), false, true, 0,
                    &lgoR, &lgoC, &lgoCols, &lgoRows);
        ensureKittyImage(lgoCols);
        const size_t bytes = renderer.present(screen, cfg.depth, true, tty);
        placeKittyImage(lgoR, lgoC, lgoCols, lgoRows, screen.rows);
        if (cfg.bench) {
            std::fprintf(stderr, "finn-fetch: static · %zu bytes\n", bytes);
        }
        return 0;
    }

    std::signal(SIGINT, onStopSignal);
    std::signal(SIGTERM, onStopSignal);
    std::signal(SIGWINCH, onWinchSignal);

    TerminalGuard guard{};
    guard.enterInteractive(cfg.idle);

    using clock = std::chrono::steady_clock;
    auto runResolve = [&]() -> size_t {
        constexpr int kFrames = 21;
        const auto t0 = clock::now();
        const auto step = std::chrono::microseconds((cfg.resolveMs * 1000) / (kFrames - 1));
        size_t sum = 0;
        for (int f = 0; f < kFrames && !gStop; ++f) {
            if (f == 8 || f == kFrames - 1) tel.refresh(true);
            const float u = float(f) / float(kFrames - 1);
            const AnimParams ap = makeResolveAnim(u, f);
            const bool force = (gResized != 0);
            if (gResized) {
                // Größenwechsel: Schirm sauber räumen, damit keine
                // umgebrochenen Altzeilen stehen bleiben.
                std::fputs("\x1b[H\x1b[2J\x1b[3J", stdout);
                std::fflush(stdout);
                renderer.reset();
            }
            gResized = 0;
            int lgoR = 0, lgoC = 0, lgoCols = 0, lgoRows = 0;
            buildScreen(screen, cfg, tel, activeBg(), ap, isStacked(), false, !cfg.idle && f == kFrames - 1, 0,
                        &lgoR, &lgoC, &lgoCols, &lgoRows);
            ensureKittyImage(lgoCols);
            sum += renderer.present(screen, cfg.depth, force);
            placeKittyImage(lgoR, lgoC, lgoCols, lgoRows, screen.rows);
            if (f + 1 < kFrames) std::this_thread::sleep_until(t0 + step * (f + 1));
        }
        return sum;
    };

    const size_t resolveBytes = runResolve();
    size_t idleFrames = 0;
    size_t idleBytes = 0;
    size_t lastDelta = 0;

    if (cfg.idle && !gStop) {
        const auto idleStep = std::chrono::microseconds(1000000 / cfg.idleFps);
        auto idleStart = clock::now();
        auto lastRefresh = idleStart;
        bool paused = false;
        bool forceNext = false;
        float simSec = 0.0f;
        std::chrono::steady_clock::time_point confLastWrite{};
        std::string lastPublishedTheme(allThemes()[cfg.themeIdx].label);
        auto lastTick = idleStart;

        while (!gStop) {
            const auto now = clock::now();
            if (cfg.idleMaxSecs > 0.0
                && std::chrono::duration<double>(now - idleStart).count() >= cfg.idleMaxSecs) {
                break;
            }
            if (!paused) {
                simSec += std::chrono::duration<float>(now - lastTick).count();
            }
            lastTick = now;

            if (now - lastRefresh >= std::chrono::milliseconds(500)) {
                tel.refresh(true);
                // Fetch-Konfiguration live folgen (Panel-Änderungen).
                const FetchConf conf = readFetchConf();
                bool confChanged = false;
                const bool ownWriteRecent =
                    std::chrono::steady_clock::now() - confLastWrite < std::chrono::milliseconds(1200);
                if (!ownWriteRecent) {
                    if (conf.rain >= 0 && conf.rain != cfg.rainLevel) {
                        cfg.rainLevel = conf.rain;
                        confChanged = true;
                    }
                    if (conf.shader >= 0) {
                        const ShaderMode want = conf.shader == 1 ? ShaderMode::Quadrant
                                              : conf.shader == 2 ? ShaderMode::Braille : ShaderMode::HalfBlock;
                        if (want != cfg.shader) { cfg.shader = want; confChanged = true; }
                    }
                }
                if (confChanged) {
                    forceNext = true;
                    confLastWrite = std::chrono::steady_clock::now();
                }
                lastRefresh = now;
                // Dem Terminal-Schema live folgen (Darstellung-Panel-Wechsel).
                const std::string pub = readPublishedTheme();
                if (!pub.empty() && pub != lastPublishedTheme) {
                    lastPublishedTheme = pub;
                    for (size_t idx = 0; idx < allThemes().size(); ++idx) {
                        if (allThemes()[idx].label == pub) {
                            if (cfg.themeIdx != idx) {
                                cfg.themeIdx = idx;
                                forceNext = true;
                            }
                            break;
                        }
                    }
                }
            }

            const bool force = forceNext || (gResized != 0);
            forceNext = false;
            if (gResized) {
                std::fputs("\x1b[H\x1b[2J\x1b[3J", stdout);
                std::fflush(stdout);
                renderer.reset();
            }
            gResized = 0;
            const AnimParams ap = makeIdleAnim(simSec);
            int lgoR = 0, lgoC = 0, lgoCols = 0, lgoRows = 0;
            buildScreen(screen, cfg, tel, activeBg(), ap, isStacked(), paused, false, lastDelta,
                        &lgoR, &lgoC, &lgoCols, &lgoRows);
            ensureKittyImage(lgoCols);
            const size_t sent = renderer.present(screen, cfg.depth, force);
            placeKittyImage(lgoR, lgoC, lgoCols, lgoRows, screen.rows);
            if (sent > 0) {
                lastDelta = sent;
                idleBytes += sent;
                ++idleFrames;
            }

            // Non-blocking Tastenabfrage bis zum nächsten Idle-Frame; im
            // Quiet-Modus (Auto-Banner): stdin bleibt unberührt, damit
            // getippte Zeichen an die Shell durchkommen — ABER der erste
            // Tastendruck beendet die Animation sofort (poll meldet lesbar,
            // wir lesen NICHT), sodass man nie auf das Banner warten muss.
            const auto nextWake = now + idleStep;
            const auto waitMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                nextWake - clock::now()).count();
            struct pollfd pfd{STDIN_FILENO, POLLIN, 0};
            if (cfg.quietIdle) {
                if (::poll(&pfd, 1, static_cast<int>(std::max<long long>(1, waitMs))) > 0) {
                    break; // Eingabe: Animation sofort beenden, Bytes bleiben im Puffer
                }
                continue;
            }
            if (::poll(&pfd, 1, static_cast<int>(std::max<long long>(1, waitMs))) > 0) {
                char key = 0;
                if (::read(STDIN_FILENO, &key, 1) == 1) {
                    if (key == 'q' || key == 'Q' || key == '\x1b' || key == '\n' || key == '\r') {
                        break;
                    } else if (key >= '1' && key <= '9') {
                        const size_t pick = static_cast<size_t>(key - '1');
                        if (pick < allThemes().size()) cfg.themeIdx = pick;
                        forceNext = true;
                    } else if (key == 'm' || key == 'M') {
                        cfg.rainLevel = (cfg.rainLevel + 1) % 3;
                        forceNext = true;
                        writeFetchConf(cfg.rainLevel, shaderOrdinal(cfg.shader));
                        confLastWrite = std::chrono::steady_clock::now();
                    } else if (key == 's' || key == 'S') {
                        cfg.shader = (cfg.shader == ShaderMode::HalfBlock) ? ShaderMode::Quadrant
                                   : (cfg.shader == ShaderMode::Quadrant)  ? ShaderMode::Braille
                                                                           : ShaderMode::HalfBlock;
                        forceNext = true;
                        writeFetchConf(cfg.rainLevel, shaderOrdinal(cfg.shader));
                        confLastWrite = std::chrono::steady_clock::now();
                    } else if (key == 'p' || key == 'P' || key == ' ') {
                        paused = !paused;
                    } else if (key == 'r' || key == 'R') {
                        runResolve();
                        simSec = 0.0f;
                        lastTick = clock::now();
                    }
                }
            }
        }
    }

    // Sauberer Ruhe-Endframe ohne Hotkey-Zeile, damit die Shell aufgeräumt weiterläuft
    if (cfg.idle || gStop) {
        AnimParams rest{};
        int lgoR = 0, lgoC = 0, lgoCols = 0, lgoRows = 0;
        buildScreen(screen, cfg, tel, activeBg(), rest, isStacked(), false, true, 0,
                    &lgoR, &lgoC, &lgoCols, &lgoRows);
        ensureKittyImage(lgoCols);
        renderer.present(screen, cfg.depth, true);
        placeKittyImage(lgoR, lgoC, lgoCols, lgoRows, screen.rows);
    }

    if (!gOsc11Answered) {
        // Terminal hat nie geantwortet: alles, was jetzt noch im Eingabepuffer
        // liegt, ist eine verspätete OSC-Antwort — weg damit, damit sie nie im
        // Shell-Prompt landet.
        struct termios dr{};
        if (::tcgetattr(STDIN_FILENO, &dr) == 0) {
            struct termios raw = dr;
            raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
            raw.c_cc[VMIN] = 0;
            raw.c_cc[VTIME] = 0;
            ::tcsetattr(STDIN_FILENO, TCSANOW, &raw);
            char sink[256];
            while (::read(STDIN_FILENO, sink, sizeof(sink)) > 0) {}
            ::tcsetattr(STDIN_FILENO, TCSANOW, &dr);
        }
    }
    guard.restore();

    if (cfg.bench) {
        const double avg = idleFrames > 0 ? (double(idleBytes) / double(idleFrames)) : 0.0;
        std::fprintf(stderr, "finn-fetch: resolve %.2f KB · idle %zu frames (avg %.2f KB/frame)\n",
                     double(resolveBytes) / 1024.0, idleFrames, avg / 1024.0);
    }
    return 0;
}

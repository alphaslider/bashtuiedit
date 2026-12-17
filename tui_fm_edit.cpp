#include "syntax_color.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <termios.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

enum KeyCode {
    KEY_NONE      = -1,
    KEY_UP        = 1001,
    KEY_DOWN      = 1002,
    KEY_RIGHT     = 1003,
    KEY_LEFT      = 1004,
    KEY_MOUSE     = 2000,
    KEY_WHEEL_UP  = 2001,
    KEY_WHEEL_DN  = 2002
};

struct MouseEvent {
    int button = 0;
    int col = 1;
    int row = 1;
    bool press = true;
};

static MouseEvent g_last_mouse{};

// Tsoding-inspired dark gunmetal + amber/green/cyan 256-color ANSI palette
namespace theme {
    const std::string RESET   = "\x1b[0m";
    const std::string BG      = "\x1b[48;5;234m";
    const std::string BAR_BG  = "\x1b[48;5;236m";
    const std::string SEL_BG  = "\x1b[48;5;238m";
    const std::string FG      = "\x1b[38;5;252m";
    const std::string DIM     = "\x1b[38;5;242m";
    const std::string AMBER   = "\x1b[1;38;5;214m";
    const std::string DIR_CLR = "\x1b[1;38;5;75m";
    const std::string EXE_CLR = "\x1b[1;38;5;114m";
    const std::string TITLE   = "\x1b[1;38;5;220;48;5;236m";
    const std::string STATUS  = "\x1b[38;5;250;48;5;236m";
    const std::string GUTTER  = "\x1b[38;5;240;48;5;235m";
    const std::string HLINE   = "\x1b[38;5;238m";

    const std::string TOK_KW    = "\x1b[1;38;5;214m";
    const std::string TOK_TYPE  = "\x1b[1;38;5;81m";
    const std::string TOK_STR   = "\x1b[38;5;150m";
    const std::string TOK_CMT   = "\x1b[38;5;243m";
    const std::string TOK_NUM   = "\x1b[38;5;209m";
}

std::string token_color(TokenKind kind) {
    switch (kind) {
        case TokenKind::Keyword:   return theme::TOK_KW;
        case TokenKind::Type:      return theme::TOK_TYPE;
        case TokenKind::StringLit: return theme::TOK_STR;
        case TokenKind::Comment:   return theme::TOK_CMT;
        case TokenKind::Number:    return theme::TOK_NUM;
        case TokenKind::Normal:
        default:                   return theme::FG;
    }
}

struct TermGuard {
    termios orig{};
    bool active = false;

    TermGuard() {
        if (isatty(STDIN_FILENO)) {
            tcgetattr(STDIN_FILENO, &orig);
            enter_raw();
            active = true;
        }
    }

    void enter_raw() {
        termios raw = orig;
        raw.c_lflag &= ~(ICANON | ECHO | ISIG);
        raw.c_iflag &= ~(IXON | ICRNL);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
        std::cout << "\x1b[?25l\x1b[?1000h\x1b[?1006h"
                  << theme::BG << theme::FG << "\x1b[2J\x1b[H" << std::flush;
    }

    void restore() {
        std::cout << "\x1b[?1006l\x1b[?1000l\x1b[?25h" << theme::RESET << "\x1b[2J\x1b[H" << std::flush;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig);
    }

    ~TermGuard() {
        if (active) restore();
    }
};

struct Entry {
    std::string name;
    fs::path path;
    bool is_dir = false;
    bool is_exe = false;
    uintmax_t size = 0;
};

struct TermSize {
    int rows = 24;
    int cols = 80;
};

TermSize get_term_size() {
    winsize ws{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 && ws.ws_col > 0) {
        return {static_cast<int>(ws.ws_row), static_cast<int>(ws.ws_col)};
    }
    return {24, 80};
}

std::string fit_line(const std::string& s, int width) {
    if (width <= 0) return "";
    if (static_cast<int>(s.size()) <= width) return s;
    if (width <= 3) return s.substr(0, width);
    return s.substr(0, width - 3) + "...";
}

std::string pad_line(const std::string& s, int width) {
    std::string out = fit_line(s, width);
    if (static_cast<int>(out.size()) < width) {
        out.append(width - static_cast<int>(out.size()), ' ');
    }
    return out;
}

std::string marquee_text(const std::string& text, int width, int tick) {
    if (width <= 0) return "";
    if (static_cast<int>(text.size()) <= width) return pad_line(text, width);
    std::string padded = text + "   ///   " + text + "   ///   ";
    int span = static_cast<int>(text.size()) + 9;
    int start = tick % std::max(1, span);
    return pad_line(padded.substr(static_cast<size_t>(start), static_cast<size_t>(width)), width);
}

std::string format_size(uintmax_t bytes) {
    std::ostringstream oss;
    if (bytes < 1024) {
        oss << bytes << " B";
    } else if (bytes < 1024 * 1024) {
        oss << std::fixed << std::setprecision(1) << (bytes / 1024.0) << " KB";
    } else {
        oss << std::fixed << std::setprecision(1) << (bytes / (1024.0 * 1024.0)) << " MB";
    }
    return oss.str();
}

bool read_byte_timeout(unsigned char& out, int usec) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(STDIN_FILENO, &set);
    timeval tv{0, usec};
    if (select(STDIN_FILENO + 1, &set, nullptr, nullptr, &tv) > 0) {
        return read(STDIN_FILENO, &out, 1) == 1;
    }
    return false;
}

int read_key() {
    unsigned char c = 0;
    if (read(STDIN_FILENO, &c, 1) <= 0) return KEY_NONE;
    if (c == 27) {
        unsigned char seq1 = 0;
        if (!read_byte_timeout(seq1, 30000)) return 27;
        if (seq1 == '[') {
            unsigned char seq2 = 0;
            if (!read_byte_timeout(seq2, 30000)) return 27;
            if (seq2 == 'A') return KEY_UP;
            if (seq2 == 'B') return KEY_DOWN;
            if (seq2 == 'C') return KEY_RIGHT;
            if (seq2 == 'D') return KEY_LEFT;
            if (seq2 == '<') {
                std::string buf;
                char final_ch = 0;
                for (int i = 0; i < 32; ++i) {
                    unsigned char ch = 0;
                    if (!read_byte_timeout(ch, 30000)) break;
                    if (ch == 'M' || ch == 'm') {
                        final_ch = static_cast<char>(ch);
                        break;
                    }
                    buf.push_back(static_cast<char>(ch));
                }
                if (final_ch == 'M' || final_ch == 'm') {
                    int b = 0, col = 1, row = 1;
                    char s1 = 0, s2 = 0;
                    std::istringstream iss(buf);
                    if (iss >> b >> s1 >> col >> s2 >> row && s1 == ';' && s2 == ';') {
                        if (b == 64) return KEY_WHEEL_UP;
                        if (b == 65) return KEY_WHEEL_DN;
                        g_last_mouse = {b, col, row, final_ch == 'M'};
                        return KEY_MOUSE;
                    }
                }
            }
        }
        return 27;
    }
    return static_cast<int>(c);
}

bool is_executable_file(const fs::path& p, std::error_code& ec) {
    if (!fs::is_regular_file(p, ec)) return false;
    return ::access(p.c_str(), X_OK) == 0;
}

std::vector<Entry> load_dir(const fs::path& dir, std::string& status) {
    std::vector<Entry> items;
    std::error_code ec;
    if (dir.has_parent_path() && dir != dir.root_path()) {
        items.push_back({"..", dir.parent_path(), true, false, 0});
    }
    for (const auto& entry : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
        std::error_code sec;
        bool is_d = entry.is_directory(sec);
        bool is_x = is_d ? false : is_executable_file(entry.path(), sec);
        uintmax_t sz = is_d ? 0 : entry.file_size(sec);
        items.push_back({entry.path().filename().string(), entry.path(), is_d, is_x, sz});
    }
    if (ec) status = "Error reading directory: " + ec.message();
    std::sort(items.begin(), items.end(), [](const Entry& a, const Entry& b) {
        if (a.name == "..") return true;
        if (b.name == "..") return false;
        if (a.is_dir != b.is_dir) return a.is_dir > b.is_dir;
        return a.name < b.name;
    });
    return items;
}

std::string prompt_filename(const TermSize& ts, const std::string& label) {
    std::string input;
    while (true) {
        std::cout << "\x1b[" << ts.rows << ";1H" << theme::AMBER << theme::BAR_BG
                  << pad_line(" " + label + input, ts.cols) << theme::RESET << std::flush;
        int k = read_key();
        if (k == 27) return "";
        if (k == '\r' || k == '\n') return input;
        if (k == 127 || k == 8) {
            if (!input.empty()) input.pop_back();
        } else if (k >= 32 && k < 127) {
            input.push_back(static_cast<char>(k));
        }
    }
}

void run_binary(const fs::path& bin_path, TermGuard& term, std::string& status) {
    if (term.active) term.restore();
    std::cout << theme::AMBER << "[EXEC] " << theme::RESET << bin_path.string() << "\n\n" << std::flush;

    pid_t pid = ::fork();
    int wait_status = 0;
    if (pid == 0) {
        std::string cmd = bin_path.string();
        char* argv[] = { cmd.data(), nullptr };
        ::execv(cmd.c_str(), argv);
        ::_exit(127);
    } else if (pid > 0) {
        ::waitpid(pid, &wait_status, 0);
    }

    std::cout << "\n" << theme::AMBER << "[Exited - press Enter to return to FM]" << theme::RESET << std::flush;
    std::string dummy;
    std::getline(std::cin, dummy);

    if (term.active) term.enter_raw();
    if (WIFEXITED(wait_status)) {
        status = bin_path.filename().string() + " exited with code " + std::to_string(WEXITSTATUS(wait_status));
    } else {
        status = bin_path.filename().string() + " terminated abnormally";
    }
}

void render_syntax_line(std::ostringstream& out, const std::string& line, const std::string& lang,
                        int text_w, const std::string& row_bg) {
    if (line.empty()) {
        out << row_bg << std::string(text_w, ' ');
        return;
    }
    std::vector<ColoredSpan> spans = colorize_line(line, lang);
    int printed = 0;
    for (const auto& sp : spans) {
        if (printed >= text_w) break;
        int rem = text_w - printed;
        std::string chunk = sp.text.substr(0, static_cast<size_t>(std::min<int>(static_cast<int>(sp.text.size()), rem)));
        out << row_bg << token_color(sp.kind) << chunk;
        printed += static_cast<int>(chunk.size());
    }
    if (printed < text_w) {
        out << row_bg << std::string(text_w - printed, ' ');
    }
}

void slide_editor_transition(const fs::path& filepath, const std::string& lang, bool dirty,
                             const std::vector<std::string>& lines, int row_offset, bool slide_in) {
    TermSize ts = get_term_size();
    if (ts.cols < 20 || ts.rows < 6) return;

    int view_rows = std::max(1, ts.rows - 2);
    int gutter_w = 5;
    int text_w = std::max(1, ts.cols - gutter_w);
    int steps = std::max(8, std::min(18, ts.cols / 5));

    std::string title = " EDIT [" + lang + "] :: " + filepath.filename().string() + (dirty ? " [*]" : "");

    for (int s = 1; s <= steps; ++s) {
        int reveal = slide_in ? (ts.cols * s) / steps : (ts.cols * (steps - s)) / steps;
        int start_col = slide_in ? std::max(1, ts.cols - reveal + 1) : 1;
        int active_cols = slide_in ? reveal : std::max(0, ts.cols - reveal);

        std::ostringstream out;
        out << "\x1b[1;" << start_col << "H" << theme::TITLE
            << fit_line(pad_line(title, ts.cols), active_cols) << theme::RESET;

        for (int r = 0; r < view_rows; ++r) {
            int row_num = r + 2;
            int idx = row_offset + r;
            std::string row_plain;
            if (idx < static_cast<int>(lines.size())) {
                std::ostringstream lnum;
                lnum << std::setw(gutter_w - 1) << (idx + 1) << " ";
                row_plain = lnum.str() + pad_line(lines[idx], text_w);
            } else {
                row_plain = std::string(gutter_w - 1, ' ') + " " + pad_line("~", text_w);
            }
            out << "\x1b[" << row_num << ";" << start_col << "H"
                << theme::BG << theme::FG
                << fit_line(row_plain, active_cols) << theme::RESET;
        }

        std::string foot = " Ctrl+S: Save | Esc: Back";
        out << "\x1b[" << ts.rows << ";" << start_col << "H" << theme::STATUS
            << fit_line(pad_line(foot, ts.cols), active_cols) << theme::RESET;

        std::cout << out.str() << std::flush;
        std::this_thread::sleep_for(std::chrono::milliseconds(14));
    }
}

void run_editor(const fs::path& filepath, std::string& fm_status) {
    std::vector<std::string> lines;
    std::ifstream in(filepath);
    if (in.is_open()) {
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
        }
    }
    if (lines.empty()) lines.push_back("");

    const std::string lang = detect_lang(filepath.filename().string());
    int cx = 0, cy = 0;
    int row_offset = 0;
    int marquee_tick = 0;
    bool dirty = false;
    std::string status = "Ctrl+S: Save | Esc: Back | Click to move cursor";

    slide_editor_transition(filepath, lang, dirty, lines, row_offset, true);

    while (true) {
        TermSize ts = get_term_size();
        int view_rows = std::max(1, ts.rows - 2);
        int gutter_w = 5;
        int text_w = std::max(1, ts.cols - gutter_w);

        if (cy < row_offset) row_offset = cy;
        if (cy >= row_offset + view_rows) row_offset = cy - view_rows + 1;
        cx = std::clamp(cx, 0, static_cast<int>(lines[cy].size()));

        std::ostringstream out;
        out << "\x1b[H" << theme::TITLE;
        std::string header = " EDIT [" + lang + "] :: " + filepath.string() + (dirty ? " [*]" : "");
        out << marquee_text(header, ts.cols, marquee_tick++) << theme::BG << "\n";

        for (int r = 0; r < view_rows; ++r) {
            int idx = row_offset + r;
            if (idx < static_cast<int>(lines.size())) {
                std::ostringstream lnum;
                lnum << std::setw(gutter_w - 1) << (idx + 1) << " ";
                std::string row_bg = (idx == cy) ? theme::SEL_BG : theme::BG;
                out << theme::GUTTER << lnum.str();
                render_syntax_line(out, lines[idx], lang, text_w, row_bg);
            } else {
                out << theme::GUTTER << std::string(gutter_w - 1, ' ') << " "
                    << theme::BG << theme::DIM << pad_line("~", text_w);
            }
            out << "\n";
        }

        std::string footer = " " + status + " | Ln " + std::to_string(cy + 1) + "/" + std::to_string(lines.size()) + ", Col " + std::to_string(cx + 1);
        out << theme::STATUS << pad_line(footer, ts.cols) << theme::RESET;
        out << "\x1b[" << (cy - row_offset + 2) << ";" << (std::min(cx, text_w - 1) + gutter_w + 1) << "H\x1b[?25h";
        std::cout << out.str() << std::flush;

        int k = read_key();
        std::cout << "\x1b[?25l";

        if (k == 27) {
            slide_editor_transition(filepath, lang, dirty, lines, row_offset, false);
            fm_status = dirty ? "Closed (unsaved changes discarded)" : "Closed " + filepath.filename().string();
            return;
        }
        if (k == KEY_MOUSE) {
            if (g_last_mouse.press && g_last_mouse.button == 0) {
                int clicked_row = g_last_mouse.row - 2;
                if (clicked_row >= 0 && clicked_row < view_rows) {
                    int target_line = row_offset + clicked_row;
                    if (target_line < static_cast<int>(lines.size())) {
                        cy = target_line;
                        int clicked_col = std::max(0, g_last_mouse.col - gutter_w - 1);
                        cx = std::clamp(clicked_col, 0, static_cast<int>(lines[cy].size()));
                    }
                }
            }
        } else if (k == KEY_WHEEL_UP) {
            row_offset = std::max(0, row_offset - 3);
            cy = std::clamp(cy, row_offset, std::min(static_cast<int>(lines.size()) - 1, row_offset + view_rows - 1));
        } else if (k == KEY_WHEEL_DN) {
            int max_off = std::max(0, static_cast<int>(lines.size()) - view_rows);
            row_offset = std::min(max_off, row_offset + 3);
            cy = std::clamp(cy, row_offset, std::min(static_cast<int>(lines.size()) - 1, row_offset + view_rows - 1));
        } else if (k == 19) { // Ctrl+S
            std::ofstream out_file(filepath, std::ios::trunc);
            if (out_file.is_open()) {
                for (size_t i = 0; i < lines.size(); ++i) {
                    out_file << lines[i];
                    if (i + 1 < lines.size()) out_file << "\n";
                }
                dirty = false;
                status = "Saved " + filepath.filename().string();
            } else {
                status = "Error saving file!";
            }
        } else if (k == KEY_UP) {
            if (cy > 0) { --cy; cx = std::min(cx, static_cast<int>(lines[cy].size())); }
        } else if (k == KEY_DOWN) {
            if (cy + 1 < static_cast<int>(lines.size())) { ++cy; cx = std::min(cx, static_cast<int>(lines[cy].size())); }
        } else if (k == KEY_LEFT) {
            if (cx > 0) --cx;
            else if (cy > 0) { --cy; cx = static_cast<int>(lines[cy].size()); }
        } else if (k == KEY_RIGHT) {
            if (cx < static_cast<int>(lines[cy].size())) ++cx;
            else if (cy + 1 < static_cast<int>(lines.size())) { ++cy; cx = 0; }
        } else if (k == '\r' || k == '\n') {
            std::string rest = lines[cy].substr(cx);
            lines[cy] = lines[cy].substr(0, cx);
            lines.insert(lines.begin() + cy + 1, rest);
            ++cy;
            cx = 0;
            dirty = true;
        } else if (k == 127 || k == 8) {
            if (cx > 0) {
                lines[cy].erase(cx - 1, 1);
                --cx;
                dirty = true;
            } else if (cy > 0) {
                int prev_len = static_cast<int>(lines[cy - 1].size());
                lines[cy - 1] += lines[cy];
                lines.erase(lines.begin() + cy);
                --cy;
                cx = prev_len;
                dirty = true;
            }
        } else if (k == '\t') {
            lines[cy].insert(cx, "    ");
            cx += 4;
            dirty = true;
        } else if (k >= 32 && k < 127) {
            lines[cy].insert(cx, 1, static_cast<char>(k));
            ++cx;
            dirty = true;
        }
    }
}

int main() {
    TermGuard guard;
    if (!guard.active) {
        std::cerr << "Requires a TTY terminal.\n";
        return 1;
    }

    fs::path cwd = fs::current_path();
    std::string status = "Click row to select/open | Wheel: Scroll | Enter: Open/Exec | n: New | q: Quit";
    std::vector<Entry> items = load_dir(cwd, status);
    int cursor = 0;
    int scroll = 0;

    while (true) {
        TermSize ts = get_term_size();
        int list_rows = std::max(1, ts.rows - 3);
        if (items.empty()) cursor = 0;
        else cursor = std::clamp(cursor, 0, static_cast<int>(items.size()) - 1);

        if (cursor < scroll) scroll = cursor;
        if (cursor >= scroll + list_rows) scroll = cursor - list_rows + 1;

        std::ostringstream out;
        out << "\x1b[H" << theme::TITLE;
        std::string top = " FM  ::  " + cwd.string();
        out << pad_line(top, ts.cols) << theme::BG << "\n";

        for (int r = 0; r < list_rows; ++r) {
            int idx = scroll + r;
            if (idx < static_cast<int>(items.size())) {
                const auto& it = items[idx];
                bool selected = (idx == cursor);
                std::string bg = selected ? theme::SEL_BG : theme::BG;
                std::string prefix = selected ? (theme::AMBER + " > ") : (bg + "   ");
                std::string tag, name_clr, meta;

                if (it.is_dir) {
                    tag = "[DIR] ";
                    name_clr = theme::DIR_CLR;
                    meta = "";
                } else if (it.is_exe) {
                    tag = "[EXE] ";
                    name_clr = theme::EXE_CLR;
                    meta = format_size(it.size);
                } else {
                    tag = "      ";
                    name_clr = theme::FG;
                    meta = format_size(it.size);
                }

                std::string left = tag + it.name + (it.is_dir ? "/" : "");
                int avail = std::max(0, ts.cols - 3 - static_cast<int>(meta.size()) - 1);
                left = pad_line(left, avail);

                out << bg << prefix << bg << name_clr << left
                    << bg << theme::DIM << meta << " ";
            } else {
                out << theme::BG << std::string(ts.cols, ' ');
            }
            out << "\n";
        }

        out << theme::BG << theme::HLINE << std::string(ts.cols, '-') << "\n";
        out << theme::STATUS << pad_line(" " + status, ts.cols) << theme::RESET << std::flush;
        std::cout << out.str();

        bool trigger_open = false;
        int k = read_key();
        if (k == 'q' || k == 'Q') break;

        if (k == KEY_MOUSE) {
            if (g_last_mouse.press && g_last_mouse.button == 0) {
                int clicked_row = g_last_mouse.row - 2;
                if (clicked_row >= 0 && clicked_row < list_rows) {
                    int idx = scroll + clicked_row;
                    if (idx >= 0 && idx < static_cast<int>(items.size())) {
                        if (idx == cursor) trigger_open = true;
                        else cursor = idx;
                    }
                }
            }
        } else if (k == KEY_WHEEL_UP) {
            scroll = std::max(0, scroll - 3);
            cursor = std::clamp(cursor - 3, 0, std::max(0, static_cast<int>(items.size()) - 1));
        } else if (k == KEY_WHEEL_DN) {
            int max_scroll = std::max(0, static_cast<int>(items.size()) - list_rows);
            scroll = std::min(max_scroll, scroll + 3);
            cursor = std::clamp(cursor + 3, 0, std::max(0, static_cast<int>(items.size()) - 1));
        } else if (k == KEY_UP || k == 'k') {
            if (cursor > 0) --cursor;
        } else if (k == KEY_DOWN || k == 'j') {
            if (cursor + 1 < static_cast<int>(items.size())) ++cursor;
        } else if (k == 127 || k == 8 || k == 'h') {
            if (cwd.has_parent_path() && cwd != cwd.root_path()) {
                cwd = cwd.parent_path();
                items = load_dir(cwd, status);
                cursor = 0;
                scroll = 0;
            }
        } else if (k == 'n') {
            std::string fname = prompt_filename(ts, "New file: ");
            if (!fname.empty()) {
                std::ofstream touch(cwd / fname, std::ios::app);
                items = load_dir(cwd, status);
                status = "Created " + fname;
            }
        } else if ((k == '\r' || k == '\n' || k == KEY_RIGHT || k == 'l') && !items.empty()) {
            trigger_open = true;
        }

        if (trigger_open && !items.empty()) {
            Entry chosen = items[cursor];
            std::error_code ec;
            if (chosen.is_dir) {
                fs::path canonical = fs::canonical(chosen.path, ec);
                cwd = ec ? chosen.path : canonical;
                items = load_dir(cwd, status);
                cursor = 0;
                scroll = 0;
            } else if (is_executable_file(chosen.path, ec)) {
                run_binary(chosen.path, guard, status);
                items = load_dir(cwd, status);
            } else {
                run_editor(chosen.path, status);
                items = load_dir(cwd, status);
            }
        }
    }
    return 0;
}

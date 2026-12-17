#include "syntax_color.hpp"
#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace {

std::string to_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool is_ident_start(char c) {
    unsigned char uc = static_cast<unsigned char>(c);
    return std::isalpha(uc) || c == '_';
}

bool is_ident_char(char c) {
    unsigned char uc = static_cast<unsigned char>(c);
    return std::isalnum(uc) || c == '_';
}

const std::unordered_set<std::string>& cpp_keywords() {
    static const std::unordered_set<std::string> kw = {
        "if", "else", "for", "while", "do", "switch", "case", "default",
        "break", "continue", "return", "struct", "class", "enum", "namespace",
        "using", "template", "typename", "public", "private", "protected",
        "const", "constexpr", "static", "inline", "virtual", "override",
        "new", "delete", "sizeof", "true", "false", "nullptr", "include"
    };
    return kw;
}

const std::unordered_set<std::string>& cpp_types() {
    static const std::unordered_set<std::string> tp = {
        "void", "bool", "char", "short", "int", "long", "float", "double",
        "unsigned", "signed", "size_t", "uint8_t", "uint16_t", "uint32_t",
        "uint64_t", "int8_t", "int16_t", "int32_t", "int64_t", "string",
        "vector", "array", "optional", "fs", "path", "Entry"
    };
    return tp;
}

const std::unordered_set<std::string>& py_keywords() {
    static const std::unordered_set<std::string> kw = {
        "def", "class", "return", "if", "elif", "else", "for", "while",
        "break", "continue", "import", "from", "as", "try", "except",
        "finally", "with", "lambda", "pass", "True", "False", "None", "and", "or", "not", "in"
    };
    return kw;
}

const std::unordered_set<std::string>& sh_keywords() {
    static const std::unordered_set<std::string> kw = {
        "if", "then", "elif", "else", "fi", "for", "do", "done", "while",
        "case", "esac", "function", "in", "local", "export", "return", "echo"
    };
    return kw;
}

void push_span(std::vector<ColoredSpan>& out, const std::string& s, TokenKind k) {
    if (s.empty()) return;
    if (!out.empty() && out.back().kind == k) {
        out.back().text += s;
    } else {
        out.push_back({s, k});
    }
}

} // namespace

std::string detect_lang(const std::string& filename) {
    auto dot = filename.find_last_of('.');
    if (dot == std::string::npos) return "plain";
    std::string ext = to_lower(filename.substr(dot + 1));
    if (ext == "cpp" || ext == "cc" || ext == "cxx" || ext == "hpp" || ext == "hh" || ext == "h" || ext == "c") {
        return "cpp";
    }
    if (ext == "py") return "py";
    if (ext == "sh" || ext == "bash") return "sh";
    return "plain";
}

std::vector<ColoredSpan> colorize_line(const std::string& line, const std::string& lang) {
    std::vector<ColoredSpan> spans;
    if (lang == "plain") {
        if (!line.empty()) spans.push_back({line, TokenKind::Normal});
        return spans;
    }

    const bool c_comments = (lang == "cpp");
    const bool hash_comments = (lang == "py" || lang == "sh");

    size_t i = 0;
    const size_t n = line.size();

    while (i < n) {
        // Comments
        if (c_comments && i + 1 < n && line[i] == '/' && line[i + 1] == '/') {
            push_span(spans, line.substr(i), TokenKind::Comment);
            break;
        }
        if (hash_comments && line[i] == '#') {
            push_span(spans, line.substr(i), TokenKind::Comment);
            break;
        }

        // Strings ('...' or "...")
        if (line[i] == '"' || line[i] == '\'') {
            char quote = line[i];
            size_t start = i++;
            while (i < n) {
                if (line[i] == '\\' && i + 1 < n) {
                    i += 2;
                } else if (line[i] == quote) {
                    ++i;
                    break;
                } else {
                    ++i;
                }
            }
            push_span(spans, line.substr(start, i - start), TokenKind::StringLit);
            continue;
        }

        // Numbers
        if (std::isdigit(static_cast<unsigned char>(line[i]))) {
            size_t start = i++;
            while (i < n && (std::isalnum(static_cast<unsigned char>(line[i])) || line[i] == '.' || line[i] == '_')) {
                ++i;
            }
            push_span(spans, line.substr(start, i - start), TokenKind::Number);
            continue;
        }

        // Identifiers / keywords / types
        if (is_ident_start(line[i])) {
            size_t start = i++;
            while (i < n && is_ident_char(line[i])) ++i;
            std::string word = line.substr(start, i - start);
            TokenKind kind = TokenKind::Normal;

            if (lang == "cpp") {
                if (cpp_keywords().count(word)) kind = TokenKind::Keyword;
                else if (cpp_types().count(word)) kind = TokenKind::Type;
            } else if (lang == "py") {
                if (py_keywords().count(word)) kind = TokenKind::Keyword;
            } else if (lang == "sh") {
                if (sh_keywords().count(word)) kind = TokenKind::Keyword;
            }

            push_span(spans, word, kind);
            continue;
        }

        // Any other character
        push_span(spans, std::string(1, line[i]), TokenKind::Normal);
        ++i;
    }

    return spans;
}

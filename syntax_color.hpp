#pragma once
#include <string>
#include <vector>

enum class TokenKind {
    Normal,
    Keyword,
    Type,
    StringLit,
    Comment,
    Number
};

struct ColoredSpan {
    std::string text;
    TokenKind kind;
};

// Detects language from file extension ("cpp", "py", "sh", "txt", etc.)
std::string detect_lang(const std::string& filename);

// Tokenizes a single line for syntax coloring
std::vector<ColoredSpan> colorize_line(const std::string& line, const std::string& lang);

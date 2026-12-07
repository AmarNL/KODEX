#pragma once
// lexer.hpp — KODEX v1.0 Lexer (supports annotations @isa, byte units 256KB/4MB, hex, comments)

#include <cctype>
#include <string>
#include <vector>

namespace kodex {

struct Token {
    std::string text;
    int line = 1;
    int col = 1;
};

inline std::vector<Token> lex(const std::string& src) {
    std::vector<Token> out;
    int line = 1, col = 1;
    for (size_t i = 0; i < src.size(); ) {
        char c = src[i];
        if (c == '\n') { ++line; col = 1; ++i; continue; }
        if (std::isspace(static_cast<unsigned char>(c))) { ++col; ++i; continue; }
        if (c == '/' && i + 1 < src.size() && src[i + 1] == '/') {
            while (i < src.size() && src[i] != '\n') ++i;
            continue;
        }
        if (c == '/' && i + 1 < src.size() && src[i + 1] == '*') {
            i += 2; col += 2;
            while (i + 1 < src.size() && !(src[i] == '*' && src[i + 1] == '/')) {
                if (src[i] == '\n') { ++line; col = 1; } else ++col;
                ++i;
            }
            if (i + 1 < src.size()) { i += 2; col += 2; }
            continue;
        }
        if (c == '"') {
            int scol = col;
            std::string s = "\"";
            ++i; ++col;
            while (i < src.size() && src[i] != '"') {
                s.push_back(src[i]);
                ++i; ++col;
            }
            if (i < src.size()) { s.push_back('"'); ++i; ++col; }
            out.push_back({s, line, scol});
            continue;
        }
        if (std::string("{};:=(),[]%").find(c) != std::string::npos) {
            out.push_back({std::string(1, c), line, col});
            ++i; ++col;
            continue;
        }
        int scol = col;
        size_t start = i;
        while (i < src.size() && !std::isspace(static_cast<unsigned char>(src[i])) &&
               std::string("{};:=(),[]%\"").find(src[i]) == std::string::npos) {
            ++i; ++col;
        }
        out.push_back({src.substr(start, i - start), line, scol});
    }
    return out;
}

} // namespace kodex

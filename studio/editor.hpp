// Syntax highlighting and the line-number gutter for the RichEdit editor.
#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "profiles.hpp"

namespace studio {

enum class TokenKind { Normal, Keyword, Type, String, Comment, Number, Preprocessor };

struct Token {
    int start;
    int length;
    TokenKind kind;
};

// Splits text into highlightable tokens using the profile's rules.
std::vector<Token> tokenize(const std::wstring& text, const Profile* profile);

// The editor's text, with '\r' line breaks so indices match character positions.
std::wstring editorText(HWND edit);

// Colors the visible part of the editor (plus a margin) with the current
// theme, without disturbing the selection, scroll position, modified flag or
// undo history.
void highlightVisible(HWND edit, const Profile* profile);

// Registers the gutter window class. The gutter paints line numbers for the
// editor stored in its GWLP_USERDATA.
void registerGutterClass(HINSTANCE inst);
constexpr const wchar_t* kGutterClass = L"EmberStudioGutter";

}  // namespace studio

// Colors, Windows dark-mode integration, and anti-aliased drawing helpers.
#pragma once

#include <windows.h>

#include <string>

namespace studio {

struct Theme {
    bool dark;
    // window chrome
    COLORREF chrome, chromeText, chromeDim, border, hover, pressed, accent, accentText;
    COLORREF menuBg, menuText, menuDim, menuHover, menuBorder;
    // editor
    COLORREF editorBg, editorText, gutterBg, gutterText, gutterActive, currentLine, selection;
    // syntax
    COLORREF keyword, type, string, comment, number, preprocessor;
    // panels
    COLORREF sidebarBg, tabBar, tabActive, tabInactive, tabText, tabTextDim;
    COLORREF outputBg, outputText, inputBg, inputBorder;
    // messages
    COLORREF ok, error, warning, note, info, dim;
    // status bar states
    COLORREF statusIdle, statusBusy, statusOk, statusError, statusText;
    // buttons
    COLORREF runBg, runText, stopBg;
};

const Theme& theme();
void setTheme(bool dark);

// Asks Windows for dark title bars, menus and scroll bars where supported
// (Windows 10 1809 and later). Harmless elsewhere.
void initDarkModeSupport();
void applyWindowTheme(HWND top, bool dark);          // title bar
void applyControlTheme(HWND control, bool dark);     // scroll bars, tree views, buttons

// GDI+ lifetime.
void startGraphics();
void stopGraphics();

enum class Icon {
    NewFile, OpenFile, OpenFolder, Save, Run, Compile, Stop, ChevronDown, ChevronUp, Close,
    Sidebar, Moon, Sun, Trash, Refresh, Check, Cross, Dot, Search, Up, Down, CaseSensitive, Terminal
};

// Anti-aliased drawing on a GDI device context.
void fillRoundRect(HDC hdc, const RECT& r, int radius, COLORREF fill);
void strokeRoundRect(HDC hdc, const RECT& r, int radius, COLORREF color, float width);
void drawIcon(HDC hdc, Icon icon, const RECT& box, COLORREF color);
void fillRect(HDC hdc, const RECT& r, COLORREF color);
void drawText(HDC hdc, const std::wstring& text, RECT r, COLORREF color, HFONT font, UINT format);
int textWidth(HDC hdc, const std::wstring& text, HFONT font);

// Double-buffered painting: draw into `dc`, copied to the window on destruction.
class BufferedPaint {
public:
    explicit BufferedPaint(HWND hwnd);
    ~BufferedPaint();
    HDC dc;
    RECT rc;

private:
    HWND hwnd_;
    PAINTSTRUCT ps_;
    HDC target_;
    HBITMAP bmp_;
    HGDIOBJ old_;
};

}  // namespace studio

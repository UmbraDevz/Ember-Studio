#include "theme.hpp"

#include <dwmapi.h>
#include <uxtheme.h>

#include <algorithm>
#include <cmath>
#include <vector>
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#include <gdiplus.h>

namespace studio {

namespace {

Theme makeDark() {
    Theme t{};
    t.dark = true;
    t.chrome = RGB(31, 31, 33);
    t.chromeText = RGB(214, 214, 214);
    t.chromeDim = RGB(140, 140, 146);
    t.border = RGB(52, 52, 56);
    t.hover = RGB(54, 54, 59);
    t.pressed = RGB(70, 70, 76);
    t.accent = RGB(255, 125, 50);
    t.accentText = RGB(255, 255, 255);
    t.menuBg = RGB(40, 40, 43);
    t.menuText = RGB(225, 225, 225);
    t.menuDim = RGB(135, 135, 140);
    t.menuHover = RGB(4, 75, 128);
    t.menuBorder = RGB(66, 66, 70);
    t.editorBg = RGB(30, 30, 32);
    t.editorText = RGB(212, 212, 212);
    t.gutterBg = RGB(30, 30, 32);
    t.gutterText = RGB(100, 108, 118);
    t.gutterActive = RGB(220, 220, 220);
    t.currentLine = RGB(44, 44, 48);
    t.selection = RGB(38, 79, 120);
    t.keyword = RGB(86, 156, 214);
    t.type = RGB(78, 201, 176);
    t.string = RGB(206, 145, 120);
    t.comment = RGB(106, 153, 85);
    t.number = RGB(181, 206, 168);
    t.preprocessor = RGB(197, 134, 192);
    t.sidebarBg = RGB(37, 37, 40);
    t.tabBar = RGB(37, 37, 40);
    t.tabActive = RGB(30, 30, 32);
    t.tabInactive = RGB(37, 37, 40);
    t.tabText = RGB(240, 240, 240);
    t.tabTextDim = RGB(150, 150, 155);
    t.outputBg = RGB(24, 24, 26);
    t.outputText = RGB(204, 204, 204);
    t.inputBg = RGB(49, 49, 53);
    t.inputBorder = RGB(78, 78, 84);
    t.ok = RGB(115, 201, 145);
    t.error = RGB(244, 99, 99);
    t.warning = RGB(226, 180, 80);
    t.note = RGB(140, 175, 225);
    t.info = RGB(95, 170, 240);
    t.dim = RGB(128, 128, 134);
    t.statusIdle = RGB(0, 102, 184);
    t.statusBusy = RGB(196, 108, 18);
    t.statusOk = RGB(22, 128, 82);
    t.statusError = RGB(190, 48, 48);
    t.statusText = RGB(255, 255, 255);
    t.runBg = RGB(36, 138, 61);
    t.runText = RGB(255, 255, 255);
    t.stopBg = RGB(200, 64, 64);
    return t;
}

Theme makeLight() {
    Theme t{};
    t.dark = false;
    t.chrome = RGB(242, 242, 244);
    t.chromeText = RGB(32, 32, 32);
    t.chromeDim = RGB(105, 105, 110);
    t.border = RGB(222, 222, 226);
    t.hover = RGB(224, 224, 228);
    t.pressed = RGB(208, 208, 214);
    t.accent = RGB(226, 92, 20);
    t.accentText = RGB(255, 255, 255);
    t.menuBg = RGB(252, 252, 252);
    t.menuText = RGB(30, 30, 30);
    t.menuDim = RGB(135, 135, 140);
    t.menuHover = RGB(222, 236, 252);
    t.menuBorder = RGB(210, 210, 214);
    t.editorBg = RGB(255, 255, 255);
    t.editorText = RGB(30, 30, 30);
    t.gutterBg = RGB(255, 255, 255);
    t.gutterText = RGB(165, 165, 170);
    t.gutterActive = RGB(30, 30, 30);
    t.currentLine = RGB(241, 245, 251);
    t.selection = RGB(173, 214, 255);
    t.keyword = RGB(0, 0, 230);
    t.type = RGB(38, 127, 153);
    t.string = RGB(163, 21, 21);
    t.comment = RGB(0, 128, 0);
    t.number = RGB(9, 134, 88);
    t.preprocessor = RGB(175, 0, 219);
    t.sidebarBg = RGB(248, 248, 250);
    t.tabBar = RGB(242, 242, 244);
    t.tabActive = RGB(255, 255, 255);
    t.tabInactive = RGB(242, 242, 244);
    t.tabText = RGB(25, 25, 25);
    t.tabTextDim = RGB(105, 105, 110);
    t.outputBg = RGB(250, 250, 251);
    t.outputText = RGB(40, 40, 40);
    t.inputBg = RGB(255, 255, 255);
    t.inputBorder = RGB(196, 196, 202);
    t.ok = RGB(0, 128, 60);
    t.error = RGB(200, 30, 30);
    t.warning = RGB(165, 100, 0);
    t.note = RGB(70, 90, 160);
    t.info = RGB(0, 100, 190);
    t.dim = RGB(130, 130, 136);
    t.statusIdle = RGB(0, 102, 184);
    t.statusBusy = RGB(196, 108, 18);
    t.statusOk = RGB(22, 128, 82);
    t.statusError = RGB(190, 48, 48);
    t.statusText = RGB(255, 255, 255);
    t.runBg = RGB(36, 138, 61);
    t.runText = RGB(255, 255, 255);
    t.stopBg = RGB(200, 64, 64);
    return t;
}

Theme g_theme = makeDark();
ULONG_PTR g_gdiplusToken = 0;

// Undocumented uxtheme entry points used by Windows' own apps for dark mode.
using SetPreferredAppModeFn = int(WINAPI*)(int);
using AllowDarkModeForWindowFn = BOOL(WINAPI*)(HWND, BOOL);
using FlushMenuThemesFn = void(WINAPI*)();
SetPreferredAppModeFn g_setPreferredAppMode = nullptr;
AllowDarkModeForWindowFn g_allowDarkModeForWindow = nullptr;
FlushMenuThemesFn g_flushMenuThemes = nullptr;

DWORD windowsBuild() {
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    auto fn = reinterpret_cast<RtlGetVersionFn>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")));
    OSVERSIONINFOW v{};
    v.dwOSVersionInfoSize = sizeof v;
    if (fn && fn(&v) == 0 && v.dwMajorVersion >= 10) return v.dwBuildNumber;
    return 0;
}

Gdiplus::Color gp(COLORREF c, BYTE alpha = 255) { return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c)); }

void roundRectPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    r = std::min(r, std::min(w, h) / 2);
    if (r <= 0.5f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    float d = r * 2;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

}  // namespace

const Theme& theme() { return g_theme; }
void setTheme(bool dark) { g_theme = dark ? makeDark() : makeLight(); }

void initDarkModeSupport() {
    if (windowsBuild() < 17763) return;  // Windows 10 1809
    HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ux) return;
    auto proc = [ux](int ordinal) { return reinterpret_cast<void*>(GetProcAddress(ux, MAKEINTRESOURCEA(ordinal))); };
    g_allowDarkModeForWindow = reinterpret_cast<AllowDarkModeForWindowFn>(proc(133));
    g_setPreferredAppMode = reinterpret_cast<SetPreferredAppModeFn>(proc(135));
    g_flushMenuThemes = reinterpret_cast<FlushMenuThemesFn>(proc(136));
}

void applyWindowTheme(HWND top, bool dark) {
    if (g_setPreferredAppMode) g_setPreferredAppMode(dark ? 2 : 3);  // ForceDark / ForceLight
    if (g_flushMenuThemes) g_flushMenuThemes();
    BOOL value = dark;
    // DWMWA_USE_IMMERSIVE_DARK_MODE is 20 on Windows 10 20H1+ and 19 before that.
    if (FAILED(DwmSetWindowAttribute(top, 20, &value, sizeof value))) DwmSetWindowAttribute(top, 19, &value, sizeof value);
    // Windows 11: match the caption color to the menu bar.
    COLORREF caption = theme().chrome;
    DwmSetWindowAttribute(top, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof caption);
}

void applyControlTheme(HWND control, bool dark) {
    if (g_allowDarkModeForWindow) g_allowDarkModeForWindow(control, dark);
    SetWindowTheme(control, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    SendMessageW(control, WM_THEMECHANGED, 0, 0);
}

void startGraphics() {
    Gdiplus::GdiplusStartupInput input;
    Gdiplus::GdiplusStartup(&g_gdiplusToken, &input, nullptr);
}

void stopGraphics() {
    if (g_gdiplusToken) Gdiplus::GdiplusShutdown(g_gdiplusToken);
    g_gdiplusToken = 0;
}

void fillRect(HDC hdc, const RECT& r, COLORREF color) {
    SetDCBrushColor(hdc, color);
    FillRect(hdc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void fillRoundRect(HDC hdc, const RECT& r, int radius, COLORREF fill) {
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    Gdiplus::GraphicsPath path;
    roundRectPath(path, static_cast<float>(r.left), static_cast<float>(r.top), static_cast<float>(r.right - r.left),
                  static_cast<float>(r.bottom - r.top), static_cast<float>(radius));
    Gdiplus::SolidBrush brush(gp(fill));
    g.FillPath(&brush, &path);
}

void strokeRoundRect(HDC hdc, const RECT& r, int radius, COLORREF color, float width) {
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::GraphicsPath path;
    float inset = width / 2;
    roundRectPath(path, r.left + inset, r.top + inset, r.right - r.left - width, r.bottom - r.top - width,
                  static_cast<float>(radius));
    Gdiplus::Pen pen(gp(color), width);
    g.DrawPath(&pen, &path);
}

void drawText(HDC hdc, const std::wstring& text, RECT r, COLORREF color, HFONT font, UINT format) {
    HGDIOBJ old = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, color);
    DrawTextW(hdc, text.c_str(), static_cast<int>(text.size()), &r, format | DT_NOPREFIX);
    SelectObject(hdc, old);
}

int textWidth(HDC hdc, const std::wstring& text, HFONT font) {
    HGDIOBJ old = SelectObject(hdc, font);
    SIZE sz{};
    GetTextExtentPoint32W(hdc, text.c_str(), static_cast<int>(text.size()), &sz);
    SelectObject(hdc, old);
    return sz.cx;
}

void drawIcon(HDC hdc, Icon icon, const RECT& box, COLORREF color) {
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    float size = static_cast<float>(std::min(box.right - box.left, box.bottom - box.top));
    float ox = box.left + (box.right - box.left - size) / 2.0f;
    float oy = box.top + (box.bottom - box.top - size) / 2.0f;
    float k = size / 16.0f;  // icons are designed on a 16x16 grid
    auto P = [&](float x, float y) { return Gdiplus::PointF(ox + x * k, oy + y * k); };
    Gdiplus::Pen pen(gp(color), std::max(1.0f, 1.35f * k));
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::SolidBrush brush(gp(color));
    auto line = [&](float x1, float y1, float x2, float y2) { g.DrawLine(&pen, P(x1, y1), P(x2, y2)); };
    auto poly = [&](std::initializer_list<Gdiplus::PointF> pts, bool closed, bool fill) {
        std::vector<Gdiplus::PointF> v(pts);
        if (fill) g.FillPolygon(&brush, v.data(), static_cast<INT>(v.size()));
        else if (closed) g.DrawPolygon(&pen, v.data(), static_cast<INT>(v.size()));
        else g.DrawLines(&pen, v.data(), static_cast<INT>(v.size()));
    };
    auto circle = [&](float cx, float cy, float r, bool fill) {
        if (fill) g.FillEllipse(&brush, ox + (cx - r) * k, oy + (cy - r) * k, 2 * r * k, 2 * r * k);
        else g.DrawEllipse(&pen, ox + (cx - r) * k, oy + (cy - r) * k, 2 * r * k, 2 * r * k);
    };
    auto rrect = [&](float x, float y, float w, float h, float r, bool fill) {
        Gdiplus::GraphicsPath path;
        roundRectPath(path, ox + x * k, oy + y * k, w * k, h * k, r * k);
        if (fill) g.FillPath(&brush, &path);
        else g.DrawPath(&pen, &path);
    };

    switch (icon) {
        case Icon::NewFile:
            poly({P(3.5f, 1.5f), P(9.5f, 1.5f), P(12.5f, 4.5f), P(12.5f, 14.5f), P(3.5f, 14.5f)}, true, false);
            poly({P(9.5f, 1.5f), P(9.5f, 4.5f), P(12.5f, 4.5f)}, false, false);
            line(8, 7.5f, 8, 12);
            line(5.75f, 9.75f, 10.25f, 9.75f);
            break;
        case Icon::OpenFile:
        case Icon::OpenFolder:
            poly({P(1.5f, 13.5f), P(1.5f, 3), P(6, 3), P(7.5f, 4.5f), P(13, 4.5f), P(13, 6.5f)}, false, false);
            poly({P(1.5f, 13.5f), P(3.8f, 7), P(15, 7), P(12.8f, 13.5f)}, true, false);
            break;
        case Icon::Save:
            rrect(2, 2, 12, 12, 1.5f, false);
            poly({P(5, 2), P(5, 5.5f), P(10.5f, 5.5f), P(10.5f, 2)}, false, false);
            rrect(4.5f, 8.5f, 7, 5.5f, 0.5f, false);
            break;
        case Icon::Run:
            poly({P(4.5f, 2.5f), P(13.5f, 8), P(4.5f, 13.5f)}, true, true);
            break;
        case Icon::Compile: {
            // A gear.
            Gdiplus::Pen tooth(gp(color), 2.3f * k);
            tooth.SetLineCap(Gdiplus::LineCapFlat, Gdiplus::LineCapFlat, Gdiplus::DashCapFlat);
            for (int i = 0; i < 8; ++i) {
                double a = i * 3.14159265 / 4;
                float c = static_cast<float>(std::cos(a)), s = static_cast<float>(std::sin(a));
                g.DrawLine(&tooth, P(8 + 4.6f * c, 8 + 4.6f * s), P(8 + 6.9f * c, 8 + 6.9f * s));
            }
            circle(8, 8, 4.4f, false);
            circle(8, 8, 1.8f, false);
            break;
        }
        case Icon::Stop:
            rrect(3.5f, 3.5f, 9, 9, 1.5f, true);
            break;
        case Icon::ChevronDown:
            poly({P(4, 6), P(8, 10), P(12, 6)}, false, false);
            break;
        case Icon::ChevronUp:
            poly({P(4, 10), P(8, 6), P(12, 10)}, false, false);
            break;
        case Icon::Close:
        case Icon::Cross:
            line(4.5f, 4.5f, 11.5f, 11.5f);
            line(11.5f, 4.5f, 4.5f, 11.5f);
            break;
        case Icon::Sidebar:
            rrect(1.5f, 2.5f, 13, 11, 1.5f, false);
            line(6, 2.5f, 6, 13.5f);
            break;
        case Icon::Moon: {
            Gdiplus::GraphicsPath outer, inner;
            outer.AddEllipse(ox + 2 * k, oy + 2 * k, 12 * k, 12 * k);
            inner.AddEllipse(ox + 6 * k, oy - 0.5f * k, 11 * k, 11 * k);
            Gdiplus::Region region(&outer);
            region.Exclude(&inner);
            g.FillRegion(&brush, &region);
            break;
        }
        case Icon::Sun:
            circle(8, 8, 2.8f, true);
            for (int i = 0; i < 8; ++i) {
                double a = i * 3.14159265 / 4;
                float c = static_cast<float>(std::cos(a)), s = static_cast<float>(std::sin(a));
                line(8 + 4.8f * c, 8 + 4.8f * s, 8 + 6.6f * c, 8 + 6.6f * s);
            }
            break;
        case Icon::Trash:
            line(2.5f, 4, 13.5f, 4);
            poly({P(6, 4), P(6, 2), P(10, 2), P(10, 4)}, false, false);
            poly({P(4, 4), P(5, 14), P(11, 14), P(12, 4)}, false, false);
            line(7, 7, 7, 11);
            line(9, 7, 9, 11);
            break;
        case Icon::Refresh:
            g.DrawArc(&pen, ox + 2.5f * k, oy + 2.5f * k, 11 * k, 11 * k, -60, 300);
            poly({P(13.2f, 1.5f), P(13.2f, 5.2f), P(9.5f, 5.2f)}, false, false);
            break;
        case Icon::Check:
            poly({P(3, 8.5f), P(6.5f, 12), P(13, 4.5f)}, false, false);
            break;
        case Icon::Dot:
            circle(8, 8, 3.2f, true);
            break;
        case Icon::Search:
            circle(6.8f, 6.8f, 4.3f, false);
            line(10, 10, 14, 14);
            break;
        case Icon::Up:
            line(8, 13, 8, 3);
            poly({P(4, 7), P(8, 3), P(12, 7)}, false, false);
            break;
        case Icon::Down:
            line(8, 3, 8, 13);
            poly({P(4, 9), P(8, 13), P(12, 9)}, false, false);
            break;
        case Icon::CaseSensitive: {
            Gdiplus::FontFamily family(L"Segoe UI");
            Gdiplus::Font font(&family, 8.5f * k, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::StringFormat fmt;
            fmt.SetAlignment(Gdiplus::StringAlignmentCenter);
            fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
            g.DrawString(L"Aa", -1, &font, Gdiplus::RectF(ox, oy, size, size), &fmt, &brush);
            break;
        }
        case Icon::Terminal:
            rrect(1.5f, 2.5f, 13, 11, 1.5f, false);
            poly({P(4.5f, 6), P(6.5f, 8), P(4.5f, 10)}, false, false);
            line(8, 10.5f, 11.5f, 10.5f);
            break;
    }
}

BufferedPaint::BufferedPaint(HWND hwnd) : hwnd_(hwnd) {
    target_ = BeginPaint(hwnd, &ps_);
    GetClientRect(hwnd, &rc);
    dc = CreateCompatibleDC(target_);
    bmp_ = CreateCompatibleBitmap(target_, std::max(1L, rc.right), std::max(1L, rc.bottom));
    old_ = SelectObject(dc, bmp_);
}

BufferedPaint::~BufferedPaint() {
    BitBlt(target_, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old_);
    DeleteObject(bmp_);
    DeleteDC(dc);
    EndPaint(hwnd_, &ps_);
}

}  // namespace studio

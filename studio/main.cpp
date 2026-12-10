// Ember Studio: a Windows IDE that compiles and runs code in any language.
//
// Layout (top to bottom): a custom-drawn menu bar and toolbar; then the
// explorer sidebar on the left and, on the right, the tab strip, the editor
// (or the welcome page when nothing is open), and the output panel; and a
// status bar that changes color with the build state.
//
// Which compiler to use for which file comes from compilers.ini (Tools >
// Compiler Settings), so any language with a command-line compiler or
// interpreter can be added. Builds run in the background with their output
// streamed into the output panel; programs run in their own console window.

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <ole2.h>
#include <richedit.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <map>
#include <memory>
#include <regex>
#include <string>
#include <vector>

#include "editor.hpp"
#include "profiles.hpp"
#include "resource.h"
#include "runner.hpp"
#include "theme.hpp"

#ifdef EMBER_EMBEDDED
int emberc_main(int argc, char** argv);  // the Ember compiler (src/main.cpp)
#endif

using namespace studio;

namespace {

constexpr const wchar_t* kAppName = L"Ember Studio";
constexpr const wchar_t* kVersion = L"2.0";
constexpr UINT_PTR kHighlightTimer = 1;
constexpr UINT_PTR kSpinnerTimer = 2;

// Ids for clickable areas that are not menu commands.
constexpr int kActRefresh = 20001;
constexpr int kActEol = 20002;
constexpr int kActCase = 20010;
constexpr int kActFindClose = 20011;
constexpr int kActOpenFolderBig = 20012;
constexpr int kTabBase = 30000;     // + index * 2 (+1 = its close button)
constexpr int kRecentBase = 40000;  // + index
constexpr int kMenuBase = 50000;    // + top-level menu index

enum class Panel { MenuBar, ToolBar, Tabs, Sidebar, Splitter, OutputHeader, Status, Welcome, FindBar };

struct Hit {
    RECT rc;
    int id;
};

struct PanelState {
    std::vector<Hit> hits;
    int hover = 0;
    int pressed = 0;
    bool tracking = false;
};

enum class Out { Normal, Dim, Info, Ok, Error, Warning, Note, Command };
enum class BuildState { Idle, Building, Succeeded, Failed, Stopped };

struct Doc {
    HWND edit = nullptr;
    std::wstring path;  // empty while untitled
    int untitled = 0;
    bool bom = false;
    bool crlf = true;
    int langOverride = -1;
    LONG lastHighlightLine = -1;
};

struct MenuItemData {
    std::wstring label, shortcut;
    bool separator = false;
};

struct App {
    HINSTANCE inst = nullptr;
    HWND main = nullptr;
    HWND menubar = nullptr, toolbar = nullptr, tabs = nullptr, sidebar = nullptr, tree = nullptr, splitter = nullptr;
    HWND gutter = nullptr, welcome = nullptr, outHeader = nullptr, output = nullptr, status = nullptr;
    HWND findBar = nullptr, findEdit = nullptr;
    HMENU menu = nullptr;
    std::vector<std::wstring> menuTitles;
    std::map<Panel, PanelState> panels;

    HFONT uiFont = nullptr, uiBold = nullptr, uiSmall = nullptr, uiSmallBold = nullptr;
    HFONT titleFont = nullptr, subtitleFont = nullptr, codeFont = nullptr, outputFont = nullptr;
    HBRUSH menuBrush = nullptr, dialogBrush = nullptr, inputBrush = nullptr;
    HICON appIconLarge = nullptr, appIconSmall = nullptr;
    int dpi = 96;
    int fontPt = 11;
    std::wstring codeFace = L"Consolas";

    bool dark = true;
    bool showSidebar = true;
    bool showOutput = true;
    int sidebarWidth = 0;
    int outputHeight = 0;

    std::vector<std::unique_ptr<Doc>> docs;
    int active = -1;
    int untitledCounter = 0;

    std::vector<Profile> profiles;
    std::vector<std::wstring> readyLanguages;
    int missingLanguages = 0;
    std::wstring settingsPath, statePath, studioPath;

    Runner runner;
    bool runAfterCompile = false;
    bool stopped = false;
    std::wstring buildPath, buildProfile;
    DWORD buildStart = 0;
    BuildState buildState = BuildState::Idle;
    std::wstring buildSummary;
    int spinner = 0;

    std::wstring outputPending;
    std::vector<std::pair<std::wstring, Out>> outputLog;
    std::wstring statusMessage;

    std::wstring folder;
    std::vector<std::wstring> treePaths;
    std::vector<bool> treeIsDir, treeLoaded;
    std::map<std::wstring, int> iconCache;

    std::vector<std::wstring> recent;

    int openMenu = -1;
    int pendingMenu = -1;
    HHOOK menuHook = nullptr;

    bool findGoto = false;
    bool matchCase = false;
    std::wstring findResult;
    std::wstring lastCustomCommand;

    bool draggingSidebar = false;
    bool draggingOutput = false;
    WINDOWPLACEMENT placement{};
    bool havePlacement = false;
};

App g;

int scale(int px) { return MulDiv(px, g.dpi, 96); }

int menuBarH() { return scale(30); }
int toolBarH() { return scale(44); }
int tabsH() { return scale(36); }
int sidebarHeaderH() { return scale(36); }
int outHeaderH() { return scale(32); }
int statusH() { return scale(24); }
int splitterW() { return scale(4); }

COLORREF mix(COLORREF a, COLORREF b, double t) {
    auto m = [t](int x, int y) { return static_cast<int>(x + (y - x) * t + 0.5); };
    return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
}

// ---------------------------------------------------------------------------
// Text and file helpers
// ---------------------------------------------------------------------------

std::wstring fromUtf8(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
    UINT cp = CP_UTF8;
    DWORD flags = MB_ERR_INVALID_CHARS;
    if (n <= 0) {  // not UTF-8: assume Windows-1252
        cp = 1252;
        flags = 0;
        n = MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    }
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(cp, flags, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string toUtf8(const std::wstring& s) {
    if (s.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

bool readBytes(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    GetFileSizeEx(f, &size);
    if (size.QuadPart > 64LL * 1024 * 1024) {
        CloseHandle(f);
        SetLastError(ERROR_FILE_TOO_LARGE);
        return false;
    }
    out.resize(static_cast<size_t>(size.QuadPart));
    DWORD got = 0;
    BOOL ok = out.empty() || ReadFile(f, out.data(), static_cast<DWORD>(out.size()), &got, nullptr);
    CloseHandle(f);
    out.resize(got);
    return ok;
}

bool writeBytes(const std::wstring& path, const std::string& data) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    BOOL ok = data.empty() || WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &wrote, nullptr);
    CloseHandle(f);
    return ok && wrote == data.size();
}

bool fileExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool dirExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring lastErrorText() {
    wchar_t* buf = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                   GetLastError(), 0, reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    std::wstring msg = buf ? buf : L"unknown error";
    if (buf) LocalFree(buf);
    return trim(msg);
}

std::wstring fullPath(const std::wstring& path) {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetFullPathNameW(path.c_str(), MAX_PATH * 4, buf, nullptr);
    return n > 0 && n < MAX_PATH * 4 ? std::wstring(buf) : path;
}

bool samePath(const std::wstring& a, const std::wstring& b) { return lower(fullPath(a)) == lower(fullPath(b)); }

std::wstring defaultIni() {
    HRSRC res = FindResourceW(g.inst, MAKEINTRESOURCEW(IDR_DEFAULT_INI), RT_RCDATA);
    if (!res) return L"";
    HGLOBAL data = LoadResource(g.inst, res);
    const char* bytes = static_cast<const char*>(LockResource(data));
    return fromUtf8(std::string(bytes, SizeofResource(g.inst, res)));
}

std::wstring seconds(DWORD ms) {
    wchar_t t[32];
    swprintf(t, 32, L"%.2f s", ms / 1000.0);
    return t;
}

// ---------------------------------------------------------------------------
// Documents
// ---------------------------------------------------------------------------

Doc* cur() { return g.active >= 0 && g.active < static_cast<int>(g.docs.size()) ? g.docs[g.active].get() : nullptr; }
HWND ed() { return cur() ? cur()->edit : nullptr; }

std::wstring docName(const Doc& d) {
    return d.path.empty() ? L"Untitled-" + std::to_wstring(d.untitled) : fileName(d.path);
}

bool docModified(const Doc& d) { return SendMessageW(d.edit, EM_GETMODIFY, 0, 0) != 0; }

const Profile* docProfile(const Doc& d) {
    if (d.langOverride >= 0 && d.langOverride < static_cast<int>(g.profiles.size())) return &g.profiles[d.langOverride];
    if (d.path.empty()) return nullptr;
    return findProfile(g.profiles, d.path);
}

const Profile* activeProfile() { return cur() ? docProfile(*cur()) : nullptr; }

int findDoc(const std::wstring& path) {
    for (size_t i = 0; i < g.docs.size(); ++i) {
        if (!g.docs[i]->path.empty() && samePath(g.docs[i]->path, path)) return static_cast<int>(i);
    }
    return -1;
}

void invalidate(HWND h) {
    if (h) InvalidateRect(h, nullptr, FALSE);
}

void invalidateChrome() {
    for (HWND h : {g.menubar, g.toolbar, g.tabs, g.sidebar, g.splitter, g.outHeader, g.status, g.welcome, g.findBar, g.gutter}) {
        invalidate(h);
    }
}

void setStatusMessage(const std::wstring& text) {
    g.statusMessage = text;
    invalidate(g.status);
}

void updateTitle() {
    std::wstring title = kAppName;
    if (Doc* d = cur()) title = docName(*d) + (docModified(*d) ? L" \x25CF" : L"") + L" \x2014 " + kAppName;
    SetWindowTextW(g.main, title.c_str());
}

// ---------------------------------------------------------------------------
// Persistent state (window, theme, folder, recent files)
// ---------------------------------------------------------------------------

void saveState() {
    std::wstring s;
    s += L"theme=" + std::wstring(g.dark ? L"dark" : L"light") + L"\n";
    s += L"fontsize=" + std::to_wstring(g.fontPt) + L"\n";
    s += L"sidebar=" + std::to_wstring(g.showSidebar) + L"\n";
    s += L"sidebarwidth=" + std::to_wstring(MulDiv(g.sidebarWidth, 96, g.dpi)) + L"\n";
    s += L"output=" + std::to_wstring(g.showOutput) + L"\n";
    s += L"outputheight=" + std::to_wstring(MulDiv(g.outputHeight, 96, g.dpi)) + L"\n";
    s += L"folder=" + g.folder + L"\n";
    for (const auto& r : g.recent) s += L"recent=" + r + L"\n";
    WINDOWPLACEMENT wp{};
    wp.length = sizeof wp;
    if (g.main && GetWindowPlacement(g.main, &wp)) {
        const RECT& r = wp.rcNormalPosition;
        s += L"window=" + std::to_wstring(r.left) + L"," + std::to_wstring(r.top) + L"," + std::to_wstring(r.right) + L"," +
             std::to_wstring(r.bottom) + L"," + std::to_wstring(wp.showCmd == SW_SHOWMAXIMIZED) + L"\n";
    }
    writeBytes(g.statePath, toUtf8(s));
}

void loadState() {
    std::string bytes;
    if (!readBytes(g.statePath, bytes)) return;
    std::wstring text = fromUtf8(bytes);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find(L'\n', pos);
        if (nl == std::wstring::npos) nl = text.size();
        std::wstring line = trim(text.substr(pos, nl - pos));
        pos = nl + 1;
        size_t eq = line.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring key = line.substr(0, eq), value = line.substr(eq + 1);
        try {
            if (key == L"theme") g.dark = value != L"light";
            else if (key == L"fontsize") g.fontPt = std::clamp(std::stoi(value), 7, 32);
            else if (key == L"sidebar") g.showSidebar = value == L"1";
            else if (key == L"sidebarwidth") g.sidebarWidth = scale(std::clamp(std::stoi(value), 140, 800));
            else if (key == L"output") g.showOutput = value == L"1";
            else if (key == L"outputheight") g.outputHeight = scale(std::clamp(std::stoi(value), 60, 1200));
            else if (key == L"folder") g.folder = dirExists(value) ? value : L"";
            else if (key == L"recent" && fileExists(value) && g.recent.size() < 10) g.recent.push_back(value);
            else if (key == L"window") {
                int v[5];
                if (swscanf(value.c_str(), L"%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4]) == 5) {
                    g.placement.length = sizeof g.placement;
                    g.placement.rcNormalPosition = RECT{v[0], v[1], v[2], v[3]};
                    g.placement.showCmd = v[4] ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
                    g.havePlacement = v[2] - v[0] > 300 && v[3] - v[1] > 200;
                }
            }
        } catch (...) {
        }
    }
}

void addRecent(const std::wstring& path) {
    g.recent.erase(std::remove_if(g.recent.begin(), g.recent.end(), [&](const std::wstring& r) { return samePath(r, path); }),
                   g.recent.end());
    g.recent.insert(g.recent.begin(), path);
    if (g.recent.size() > 10) g.recent.resize(10);
    saveState();
    invalidate(g.welcome);
}

// ---------------------------------------------------------------------------
// Output panel
// ---------------------------------------------------------------------------

COLORREF outColor(Out kind) {
    const Theme& t = theme();
    switch (kind) {
        case Out::Dim: return t.dim;
        case Out::Info: return t.info;
        case Out::Ok: return t.ok;
        case Out::Error: return t.error;
        case Out::Warning: return t.warning;
        case Out::Note: return t.note;
        case Out::Command: return t.dim;
        case Out::Normal: break;
    }
    return t.outputText;
}

void writeOutput(const std::wstring& text, Out kind) {
    SendMessageW(g.output, EM_SETREADONLY, FALSE, 0);
    CHARRANGE end{-1, -1};
    SendMessageW(g.output, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&end));
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_COLOR | CFM_BOLD;
    cf.crTextColor = outColor(kind);
    cf.dwEffects = (kind == Out::Info || kind == Out::Ok) ? CFE_BOLD : 0;
    SendMessageW(g.output, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
    SendMessageW(g.output, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
    SendMessageW(g.output, EM_SETREADONLY, TRUE, 0);
}

void appendOutput(const std::wstring& text, Out kind) {
    g.outputLog.emplace_back(text, kind);
    if (g.outputLog.size() > 20000) g.outputLog.erase(g.outputLog.begin(), g.outputLog.begin() + 5000);
    writeOutput(text, kind);
    SendMessageW(g.output, WM_VSCROLL, SB_BOTTOM, 0);
}

void line(const std::wstring& text, Out kind = Out::Normal) { appendOutput(text + L"\n", kind); }

void replayOutput() {
    SendMessageW(g.output, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(g.output, L"");
    for (const auto& [text, kind] : g.outputLog) writeOutput(text, kind);
    SendMessageW(g.output, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g.output, nullptr, TRUE);
    SendMessageW(g.output, WM_VSCROLL, SB_BOTTOM, 0);
}

Out classifyLine(const std::wstring& text) {
    std::wstring l = lower(text);
    if (l.find(L"error") != std::wstring::npos || l.find(L"fatal") != std::wstring::npos ||
        l.find(L"undefined reference") != std::wstring::npos || l.find(L"traceback") != std::wstring::npos) {
        return Out::Error;
    }
    if (l.find(L"warning") != std::wstring::npos) return Out::Warning;
    if (l.find(L"note:") != std::wstring::npos || l.find(L"help:") != std::wstring::npos) return Out::Note;
    return Out::Normal;
}

// Compiler output arrives in arbitrary chunks; color it a whole line at a time.
void streamOutput(std::wstring text, bool flush) {
    for (size_t p; (p = text.find(L"\r\n")) != std::wstring::npos;) text.erase(p, 1);
    g.outputPending += text;
    size_t nl;
    while ((nl = g.outputPending.find(L'\n')) != std::wstring::npos) {
        std::wstring l = g.outputPending.substr(0, nl + 1);
        g.outputPending.erase(0, nl + 1);
        appendOutput(l, classifyLine(l));
    }
    if (flush && !g.outputPending.empty()) {
        appendOutput(g.outputPending + L"\n", classifyLine(g.outputPending));
        g.outputPending.clear();
    }
}

void clearOutput() {
    g.outputLog.clear();
    g.outputPending.clear();
    SetWindowTextW(g.output, L"");
}

// ---------------------------------------------------------------------------
// Profiles
// ---------------------------------------------------------------------------

void loadProfiles(bool report) {
    std::wstring text;
    std::string bytes;
    text = readBytes(g.settingsPath, bytes) ? fromUtf8(bytes) : defaultIni();
    std::wstring warnings;
    g.profiles = parseProfiles(text, &warnings);
    for (auto& d : g.docs) d->langOverride = -1;
    g.readyLanguages.clear();
    g.missingLanguages = 0;
    for (const auto& p : g.profiles) {
        if (p.compile.empty() && p.run.empty()) continue;
        if (toolInstalled(p, nullptr)) g.readyLanguages.push_back(p.name);
        else ++g.missingLanguages;
    }
    if (report) {
        if (!warnings.empty()) appendOutput(warnings, Out::Warning);
        line(L"Loaded " + std::to_wstring(g.profiles.size()) + L" language profiles from " + g.settingsPath, Out::Info);
    }
    invalidateChrome();
}

void ensureSettingsFiles() {
    wchar_t appdata[MAX_PATH];
    std::wstring dir;
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA | CSIDL_FLAG_CREATE, nullptr, 0, appdata))) {
        dir = std::wstring(appdata) + L"\\Ember Studio";
        CreateDirectoryW(dir.c_str(), nullptr);
    } else {
        dir = directoryOf(g.studioPath);
    }
    g.settingsPath = dir + L"\\compilers.ini";
    g.statePath = dir + L"\\studio.ini";
    if (!fileExists(g.settingsPath)) writeBytes(g.settingsPath, toUtf8(defaultIni()));
}

// ---------------------------------------------------------------------------
// Editors
// ---------------------------------------------------------------------------

void scheduleHighlight(UINT delay) { SetTimer(g.main, kHighlightTimer, delay, nullptr); }

void rehighlight() {
    KillTimer(g.main, kHighlightTimer);
    Doc* d = cur();
    if (!d) return;
    highlightVisible(d->edit, docProfile(*d));
    d->lastHighlightLine = static_cast<LONG>(SendMessageW(d->edit, EM_GETFIRSTVISIBLELINE, 0, 0));
}

int gutterWidth() {
    if (!ed()) return 0;
    LONG lines = static_cast<LONG>(SendMessageW(ed(), EM_GETLINECOUNT, 0, 0));
    int digits = std::max(3, static_cast<int>(std::to_wstring(lines).size()));
    HDC hdc = GetDC(g.main);
    HGDIOBJ old = SelectObject(hdc, g.codeFont);
    TEXTMETRICW tm;
    GetTextMetricsW(hdc, &tm);
    SelectObject(hdc, old);
    ReleaseDC(g.main, hdc);
    return (digits + 3) * tm.tmAveCharWidth;
}

// Applies the theme's colors and the code font to an editor, without marking
// it modified.
void styleEditor(HWND h) {
    const Theme& t = theme();
    BOOL modified = static_cast<BOOL>(SendMessageW(h, EM_GETMODIFY, 0, 0));
    LRESULT mask = SendMessageW(h, EM_SETEVENTMASK, 0, 0);
    SendMessageW(h, EM_SETBKGNDCOLOR, 0, t.editorBg);
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_BOLD | CFM_ITALIC | CFM_CHARSET;
    cf.yHeight = g.fontPt * 20;
    cf.crTextColor = t.editorText;
    cf.bCharSet = DEFAULT_CHARSET;
    lstrcpynW(cf.szFaceName, g.codeFace.c_str(), LF_FACESIZE);
    SendMessageW(h, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&cf));
    SendMessageW(h, EM_SETCHARFORMAT, SCF_DEFAULT, reinterpret_cast<LPARAM>(&cf));

    HDC hdc = GetDC(g.main);
    HGDIOBJ old = SelectObject(hdc, g.codeFont);
    SIZE sz;
    GetTextExtentPoint32W(hdc, L"0000", 4, &sz);
    SelectObject(hdc, old);
    ReleaseDC(g.main, hdc);
    PARAFORMAT2 pf{};
    pf.cbSize = sizeof pf;
    pf.dwMask = PFM_TABSTOPS;
    pf.cTabCount = MAX_TAB_STOPS;
    for (int i = 0; i < MAX_TAB_STOPS; ++i) pf.rgxTabs[i] = MulDiv(sz.cx, 1440, g.dpi) * (i + 1);
    CHARRANGE all{0, -1}, sel;
    SendMessageW(h, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    SendMessageW(h, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&all));
    SendMessageW(h, EM_SETPARAFORMAT, 0, reinterpret_cast<LPARAM>(&pf));
    SendMessageW(h, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN, MAKELPARAM(scale(6), 0));
    applyControlTheme(h, t.dark);
    SendMessageW(h, EM_SETMODIFY, modified, 0);
    SendMessageW(h, EM_SETEVENTMASK, 0, mask);
}

LRESULT CALLBACK editorSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR);

HWND createEditor() {
    HWND h = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
                             WS_CHILD | WS_CLIPSIBLINGS | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL |
                                 ES_AUTOHSCROLL | ES_NOHIDESEL | ES_WANTRETURN,
                             0, 0, 0, 0, g.main, nullptr, g.inst, nullptr);
    SendMessageW(h, EM_SETTARGETDEVICE, 0, 1);  // no word wrap
    SendMessageW(h, EM_EXLIMITTEXT, 0, 0x7FFFFFFF);
    SendMessageW(h, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);
    SendMessageW(h, EM_SETUNDOLIMIT, 1000, 0);
    RevokeDragDrop(h);  // dropped files open instead of being embedded
    DragAcceptFiles(h, TRUE);
    SetWindowSubclass(h, editorSubclass, 1, 0);
    styleEditor(h);
    SendMessageW(h, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE | ENM_UPDATE | ENM_SCROLL);
    return h;
}

void setDocText(Doc& d, const std::wstring& text) {
    LRESULT mask = SendMessageW(d.edit, EM_SETEVENTMASK, 0, 0);
    SETTEXTEX st{ST_DEFAULT, 1200};
    SendMessageW(d.edit, EM_SETTEXTEX, reinterpret_cast<WPARAM>(&st), reinterpret_cast<LPARAM>(text.c_str()));
    styleEditor(d.edit);
    CHARRANGE start{0, 0};
    SendMessageW(d.edit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&start));
    SendMessageW(d.edit, EM_SETMODIFY, FALSE, 0);
    SendMessageW(d.edit, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(d.edit, EM_SETEVENTMASK, 0, mask);
}

void layout();
void hideFindBar();

void activate(int index) {
    if (index < 0 || index >= static_cast<int>(g.docs.size())) return;
    // Exactly one editor is visible: the active one.
    for (size_t i = 0; i < g.docs.size(); ++i) {
        if (static_cast<int>(i) != index) ShowWindow(g.docs[i]->edit, SW_HIDE);
    }
    ShowWindow(g.welcome, SW_HIDE);
    g.active = index;
    Doc* d = cur();
    SetWindowLongPtrW(g.gutter, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(d->edit));
    layout();
    ShowWindow(d->edit, SW_SHOW);
    SetFocus(d->edit);
    rehighlight();
    updateTitle();
    invalidateChrome();
}

int newDoc() {
    auto d = std::make_unique<Doc>();
    d->edit = createEditor();
    d->untitled = ++g.untitledCounter;
    g.docs.push_back(std::move(d));
    return static_cast<int>(g.docs.size()) - 1;
}

bool saveDoc(Doc& d, bool forceDialog);

// Returns false if the user cancelled.
bool confirmClose(Doc& d) {
    if (!docModified(d)) return true;
    int r = MessageBoxW(g.main, (L"Save changes to " + docName(d) + L"?").c_str(), kAppName,
                        MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL) return false;
    if (r == IDYES) return saveDoc(d, false);
    return true;
}

bool closeDoc(int index) {
    if (index < 0 || index >= static_cast<int>(g.docs.size())) return false;
    activate(index);
    if (!confirmClose(*g.docs[index])) return false;
    DestroyWindow(g.docs[index]->edit);
    g.docs.erase(g.docs.begin() + index);
    if (g.docs.empty()) {
        g.active = -1;
        hideFindBar();
        SetWindowLongPtrW(g.gutter, GWLP_USERDATA, 0);
        layout();
        updateTitle();
        invalidateChrome();
        SetFocus(g.welcome);
    } else {
        g.active = -1;
        activate(std::min(index, static_cast<int>(g.docs.size()) - 1));
    }
    return true;
}

// ---------------------------------------------------------------------------
// Explorer sidebar
// ---------------------------------------------------------------------------

int shellIcon(const std::wstring& path, bool isDir) {
    std::wstring key = isDir ? L"<dir>" : extensionOf(path);
    if (key.empty()) key = L"<none>";
    auto it = g.iconCache.find(key);
    if (it != g.iconCache.end()) return it->second;
    SHFILEINFOW sfi{};
    SHGetFileInfoW(isDir ? L"folder" : (L"x" + extensionOf(path)).c_str(),
                   isDir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL, &sfi, sizeof sfi,
                   SHGFI_SYSICONINDEX | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES);
    g.iconCache[key] = sfi.iIcon;
    return sfi.iIcon;
}

HTREEITEM insertTreeItem(HTREEITEM parent, const std::wstring& text, const std::wstring& path, bool isDir) {
    g.treePaths.push_back(path);
    g.treeIsDir.push_back(isDir);
    g.treeLoaded.push_back(false);
    TVINSERTSTRUCTW ins{};
    ins.hParent = parent;
    ins.hInsertAfter = TVI_LAST;
    ins.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE | TVIF_SELECTEDIMAGE | TVIF_CHILDREN;
    ins.item.pszText = const_cast<wchar_t*>(text.c_str());
    ins.item.lParam = static_cast<LPARAM>(g.treePaths.size() - 1);
    ins.item.iImage = ins.item.iSelectedImage = shellIcon(path, isDir);
    ins.item.cChildren = isDir ? 1 : 0;
    return reinterpret_cast<HTREEITEM>(SendMessageW(g.tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&ins)));
}

void populateTree(HTREEITEM item, size_t index) {
    if (index >= g.treeLoaded.size() || g.treeLoaded[index]) return;
    g.treeLoaded[index] = true;
    std::wstring dir = g.treePaths[index];
    struct Entry {
        std::wstring name;
        bool isDir;
    };
    std::vector<Entry> entries;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            std::wstring name = fd.cFileName;
            if (name == L"." || name == L".." || name[0] == L'.' || name == L"__pycache__") continue;
            if (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;
            entries.push_back({name, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0});
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.isDir != b.isDir) return a.isDir;
        return lower(a.name) < lower(b.name);
    });
    for (const auto& e : entries) insertTreeItem(item, e.name, dir + L"\\" + e.name, e.isDir);
    if (entries.empty()) {
        TVITEMW tv{};
        tv.mask = TVIF_CHILDREN;
        tv.hItem = item;
        tv.cChildren = 0;
        SendMessageW(g.tree, TVM_SETITEMW, 0, reinterpret_cast<LPARAM>(&tv));
    }
}

void rebuildTree() {
    SendMessageW(g.tree, WM_SETREDRAW, FALSE, 0);
    TreeView_DeleteAllItems(g.tree);
    g.treePaths.clear();
    g.treeIsDir.clear();
    g.treeLoaded.clear();
    if (!g.folder.empty()) {
        HTREEITEM root = insertTreeItem(TVI_ROOT, fileName(g.folder), g.folder, true);
        TreeView_SetItemState(g.tree, root, TVIS_BOLD, TVIS_BOLD);
        TreeView_Expand(g.tree, root, TVE_EXPAND);
    }
    SendMessageW(g.tree, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g.tree, nullptr, TRUE);
}

void setFolder(const std::wstring& folder) {
    g.folder = folder;
    rebuildTree();
    if (!g.showSidebar) g.showSidebar = true;
    layout();
    saveState();
    invalidate(g.sidebar);
}

void styleTree() {
    const Theme& t = theme();
    TreeView_SetBkColor(g.tree, t.sidebarBg);
    TreeView_SetTextColor(g.tree, t.chromeText);
    applyControlTheme(g.tree, t.dark);
}

// ---------------------------------------------------------------------------
// Opening and saving files
// ---------------------------------------------------------------------------

std::wstring dialogFilter() {
    std::wstring all, filter;
    for (const auto& p : g.profiles) {
        std::wstring pats;
        for (const auto& e : p.extensions) pats += (pats.empty() ? L"*" : L";*") + e;
        for (const auto& f : p.files) pats += (pats.empty() ? L"" : L";") + f;
        if (pats.empty()) continue;
        all += (all.empty() ? L"" : L";") + pats;
        filter += p.name + L" (" + pats + L")" + L'\0' + pats + L'\0';
    }
    return std::wstring(L"All supported files") + L'\0' + all + L'\0' + L"All files (*.*)" + L'\0' + L"*.*" + L'\0' +
           filter + L'\0';
}

bool openFile(const std::wstring& pathIn) {
    std::wstring path = fullPath(pathIn);
    int existing = findDoc(path);
    if (existing >= 0) {
        activate(existing);
        return true;
    }
    std::string bytes;
    if (!readBytes(path, bytes)) {
        MessageBoxW(g.main, (L"Could not open " + path + L"\n\n" + lastErrorText()).c_str(), kAppName, MB_ICONERROR);
        return false;
    }
    bool bom = bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0;
    if (bom) bytes.erase(0, 3);

    // Reuse an empty, untouched untitled tab.
    int index = -1;
    if (Doc* d = cur(); d && d->path.empty() && !docModified(*d) && GetWindowTextLengthW(d->edit) == 0) index = g.active;
    if (index < 0) index = newDoc();
    Doc& d = *g.docs[index];
    d.path = path;
    d.bom = bom;
    d.crlf = bytes.find("\r\n") != std::string::npos || bytes.find('\n') == std::string::npos;
    d.langOverride = -1;
    setDocText(d, fromUtf8(bytes));
    g.active = -1;
    activate(index);
    addRecent(path);
    if (g.folder.empty()) setFolder(directoryOf(path));
    setStatusMessage(L"Opened " + path);
    return true;
}

bool saveDocTo(Doc& d, const std::wstring& path) {
    std::wstring text = editorText(d.edit);
    std::wstring out;
    out.reserve(text.size() + text.size() / 20);
    for (wchar_t c : text) {
        if (c == L'\r') out += d.crlf ? L"\r\n" : L"\n";
        else out += c;
    }
    std::string bytes = (d.bom ? "\xEF\xBB\xBF" : "") + toUtf8(out);
    if (!writeBytes(path, bytes)) {
        MessageBoxW(g.main, (L"Could not save " + path + L"\n\n" + lastErrorText()).c_str(), kAppName, MB_ICONERROR);
        return false;
    }
    bool renamed = d.path.empty() || !samePath(d.path, path);
    d.path = fullPath(path);
    if (renamed) d.langOverride = -1;
    SendMessageW(d.edit, EM_SETMODIFY, FALSE, 0);
    updateTitle();
    setStatusMessage(L"Saved " + d.path);
    addRecent(d.path);
    if (samePath(d.path, g.settingsPath)) loadProfiles(true);
    if (renamed && !g.folder.empty() && lower(d.path).rfind(lower(g.folder), 0) == 0) rebuildTree();
    rehighlight();
    invalidateChrome();
    return true;
}

bool saveDoc(Doc& d, bool forceDialog) {
    if (!d.path.empty() && !forceDialog) return saveDocTo(d, d.path);
    wchar_t buf[MAX_PATH * 4] = L"";
    if (!d.path.empty()) lstrcpynW(buf, d.path.c_str(), MAX_PATH * 4);
    std::wstring filter = dialogFilter();
    std::wstring defExt;
    if (const Profile* p = docProfile(d); p && !p->extensions.empty()) defExt = p->extensions[0].substr(1);
    std::wstring initialDir = d.path.empty() ? g.folder : directoryOf(d.path);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g.main;
    ofn.lpstrFilter = filter.c_str();
    ofn.nFilterIndex = 2;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH * 4;
    ofn.lpstrInitialDir = initialDir.empty() ? nullptr : initialDir.c_str();
    ofn.lpstrDefExt = defExt.empty() ? nullptr : defExt.c_str();
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return false;
    return saveDocTo(d, buf);
}

void openFileDialog() {
    std::vector<wchar_t> buf(32768, 0);
    std::wstring filter = dialogFilter();
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g.main;
    ofn.lpstrFilter = filter.c_str();
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = static_cast<DWORD>(buf.size());
    ofn.lpstrInitialDir = g.folder.empty() ? nullptr : g.folder.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return;
    std::wstring first = buf.data();
    const wchar_t* p = buf.data() + first.size() + 1;
    if (!*p) {
        openFile(first);
        return;
    }
    for (; *p; p += wcslen(p) + 1) openFile(first + L"\\" + p);  // several files: folder, then names
}

void openFolderDialog() {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(L"Open Folder");
    if (SUCCEEDED(dlg->Show(g.main))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            wchar_t* path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                setFolder(path);
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    dlg->Release();
}

void newFile() {
    int i = newDoc();
    g.active = -1;
    activate(i);
    setStatusMessage(L"New file. Pick a language in the toolbar, or save it with an extension such as .cpp");
}

// ---------------------------------------------------------------------------
// Building and running
// ---------------------------------------------------------------------------

void reportMissingTool(const Profile& p) {
    line(L"Cannot build: the " + p.name + L" compiler '" + p.tool + L"' was not found on this PC.", Out::Error);
    if (!p.install.empty()) line(L"Get it from " + p.install + L"  (Tools > Compilers has a link).");
    line(L"After installing, make sure its folder is on your PATH and restart Ember Studio,", Out::Dim);
    line(L"or change the 'tool' and 'compile' lines for [" + p.name + L"] in Tools > Compiler Settings.", Out::Dim);
    g.buildState = BuildState::Failed;
    g.buildSummary = p.tool + L" not found";
    invalidateChrome();
}

void showOutputPanel() {
    if (!g.showOutput) {
        g.showOutput = true;
        layout();
    }
}

// Opens the program in its own console window (via --console-run) so that it
// can read input and the window stays open afterwards.
void launchRun(const std::wstring& command, const std::wstring& dir) {
    std::wstring cmdline = quoteArg(g.studioPath) + L" --console-run " + quoteArg(dir) + L" " + quoteArg(command);
    std::vector<wchar_t> buf(cmdline.begin(), cmdline.end());
    buf.push_back(0);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
        line(L"Could not start the program: " + lastErrorText(), Out::Error);
        return;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    line(L"Running in a new window:  " + command, Out::Info);
}

void startCommand(const std::wstring& title, const std::wstring& command, const std::wstring& dir) {
    clearOutput();
    showOutputPanel();
    line(title, Out::Info);
    line(L"> " + command, Out::Command);
    line(L"");
    std::wstring error;
    g.stopped = false;
    g.buildStart = GetTickCount();
    if (!g.runner.start(g.main, command, dir, &error)) {
        line(L"Could not start the build: " + error, Out::Error);
        g.runAfterCompile = false;
        g.buildState = BuildState::Failed;
        g.buildSummary = L"could not start";
        invalidateChrome();
        return;
    }
    g.buildState = BuildState::Building;
    g.buildSummary = title;
    SetTimer(g.main, kSpinnerTimer, 120, nullptr);
    invalidateChrome();
}

bool prepareToBuild() {
    Doc* d = cur();
    if (!d) {
        setStatusMessage(L"Open a file first (Ctrl+O)");
        return false;
    }
    if (g.runner.running()) return false;
    if (d->path.empty() || docModified(*d)) return saveDoc(*d, false);
    return true;
}

void compile(bool thenRun) {
    if (!prepareToBuild()) return;
    Doc& d = *cur();
    const Profile* p = docProfile(d);
    if (!p) {
        clearOutput();
        showOutputPanel();
        line(L"Ember Studio doesn't know how to build '" + fileName(d.path) + L"'.", Out::Error);
        line(L"Choose a language in the toolbar, or add a section for '" + extensionOf(d.path) +
             L"' files in Tools > Compiler Settings.");
        g.buildState = BuildState::Failed;
        g.buildSummary = L"unknown file type";
        invalidateChrome();
        return;
    }
    std::wstring dir = directoryOf(d.path);
    if (p->compile.empty()) {
        clearOutput();
        showOutputPanel();
        if (p->run.empty() || !thenRun) {
            line(p->name + L" files don't need compiling." + (p->run.empty() ? L"" : L" Press F5 to run it."), Out::Info);
            return;
        }
        if (!toolInstalled(*p, nullptr)) return reportMissingTool(*p);
        launchRun(expandCommand(p->run, d.path, g.studioPath), dir);
        return;
    }
    if (!toolInstalled(*p, nullptr)) {
        clearOutput();
        showOutputPanel();
        return reportMissingTool(*p);
    }
    g.runAfterCompile = thenRun && !p->run.empty();
    g.buildProfile = p->name;
    g.buildPath = d.path;
    startCommand(L"Compiling " + fileName(d.path) + L" (" + p->name + L")",
                 expandCommand(p->compile, d.path, g.studioPath), dir);
}

void runWithoutCompiling() {
    Doc* d = cur();
    if (!d || g.runner.running()) return;
    if (d->path.empty() && !saveDoc(*d, false)) return;
    const Profile* p = docProfile(*d);
    clearOutput();
    showOutputPanel();
    if (!p || p->run.empty()) {
        line(L"There is no run command for this file. Set 'run' for its language in Tools > Compiler Settings.",
             Out::Error);
        return;
    }
    launchRun(expandCommand(p->run, d->path, g.studioPath), directoryOf(d->path));
}

void onBuildFinished(DWORD code) {
    g.runner.finished();
    KillTimer(g.main, kSpinnerTimer);
    streamOutput(L"", true);
    DWORD ms = GetTickCount() - g.buildStart;
    line(L"");
    const Profile* built = nullptr;
    for (const auto& p : g.profiles) {
        if (!g.buildProfile.empty() && p.name == g.buildProfile) built = &p;
    }
    if (g.stopped) {
        line(L"Stopped after " + seconds(ms) + L".", Out::Error);
        g.buildState = BuildState::Stopped;
        g.buildSummary = L"Stopped";
    } else if (code == 0) {
        line(L"Build succeeded in " + seconds(ms) + L".", Out::Ok);
        g.buildState = BuildState::Succeeded;
        g.buildSummary = L"Succeeded in " + seconds(ms);
        if (built && lower(built->compile).find(L"{exe}") != std::wstring::npos) {
            std::wstring exe = expandCommand(L"{exe}", g.buildPath, g.studioPath);
            if (fileExists(exe)) line(L"  Created " + exe, Out::Dim);
        }
    } else {
        line(L"Build failed with exit code " + std::to_wstring(static_cast<long>(code)) + L" after " + seconds(ms) +
                 L".  Double-click an error to jump to it.",
             Out::Error);
        g.buildState = BuildState::Failed;
        g.buildSummary = L"Failed (exit code " + std::to_wstring(static_cast<long>(code)) + L")";
    }
    if (code == 0 && !g.stopped && g.runAfterCompile && built && !built->run.empty()) {
        launchRun(expandCommand(built->run, g.buildPath, g.studioPath), directoryOf(g.buildPath));
    }
    g.runAfterCompile = false;
    g.stopped = false;
    g.buildProfile.clear();
    invalidateChrome();
}

// ---------------------------------------------------------------------------
// Editing commands
// ---------------------------------------------------------------------------

void goToLine(LONG lineNo, LONG col) {
    HWND e = ed();
    if (!e) return;
    LONG lines = static_cast<LONG>(SendMessageW(e, EM_GETLINECOUNT, 0, 0));
    lineNo = std::clamp<LONG>(lineNo, 1, lines);
    LONG start = static_cast<LONG>(SendMessageW(e, EM_LINEINDEX, lineNo - 1, 0));
    LONG len = static_cast<LONG>(SendMessageW(e, EM_LINELENGTH, start, 0));
    LONG pos = start + std::clamp<LONG>(col - 1, 0, len);
    CHARRANGE cr{pos, pos};
    SendMessageW(e, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    LONG first = static_cast<LONG>(SendMessageW(e, EM_GETFIRSTVISIBLELINE, 0, 0));
    SendMessageW(e, EM_LINESCROLL, 0, (lineNo - 1) - first - 8);
    SendMessageW(e, EM_SCROLLCARET, 0, 0);
    SetFocus(e);
    rehighlight();
}

// Lines [first, last] touched by the selection.
void selectedLines(HWND e, LONG& first, LONG& last, CHARRANGE& sel) {
    SendMessageW(e, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    first = static_cast<LONG>(SendMessageW(e, EM_EXLINEFROMCHAR, 0, sel.cpMin));
    LONG endChar = sel.cpMax > sel.cpMin ? sel.cpMax - 1 : sel.cpMax;
    last = static_cast<LONG>(SendMessageW(e, EM_EXLINEFROMCHAR, 0, std::max(endChar, sel.cpMin)));
}

// Replaces whole lines [first, last] with `lines`, as one undoable step, and
// selects them.
void replaceLines(HWND e, LONG first, LONG last, const std::vector<std::wstring>& lines) {
    LONG a = static_cast<LONG>(SendMessageW(e, EM_LINEINDEX, first, 0));
    LONG b = static_cast<LONG>(SendMessageW(e, EM_LINEINDEX, last, 0));
    b += static_cast<LONG>(SendMessageW(e, EM_LINELENGTH, b, 0));
    std::wstring joined;
    for (size_t i = 0; i < lines.size(); ++i) joined += (i ? L"\r" : L"") + lines[i];
    CHARRANGE cr{a, b};
    SendMessageW(e, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    SendMessageW(e, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(joined.c_str()));
    CHARRANGE after{a, a + static_cast<LONG>(joined.size())};
    SendMessageW(e, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&after));
    scheduleHighlight(10);
}

std::vector<std::wstring> getLines(HWND e, LONG first, LONG last) {
    std::wstring text = editorText(e);
    std::vector<std::wstring> out;
    for (LONG l = first; l <= last; ++l) {
        LONG a = static_cast<LONG>(SendMessageW(e, EM_LINEINDEX, l, 0));
        LONG n = static_cast<LONG>(SendMessageW(e, EM_LINELENGTH, a, 0));
        out.push_back(text.substr(static_cast<size_t>(a), static_cast<size_t>(n)));
    }
    return out;
}

void indentLines(bool outdent) {
    HWND e = ed();
    if (!e) return;
    LONG first, last;
    CHARRANGE sel;
    selectedLines(e, first, last, sel);
    auto lines = getLines(e, first, last);
    for (auto& l : lines) {
        if (outdent) {
            size_t n = 0;
            while (n < 4 && n < l.size() && l[n] == L' ') ++n;
            if (n == 0 && !l.empty() && l[0] == L'\t') n = 1;
            l.erase(0, n);
        } else if (!trim(l).empty()) {
            l = L"    " + l;
        }
    }
    replaceLines(e, first, last, lines);
}

void toggleComment() {
    HWND e = ed();
    const Profile* p = activeProfile();
    if (!e) return;
    std::wstring marker = p && !p->lineComment.empty() ? p->lineComment : L"//";
    LONG first, last;
    CHARRANGE sel;
    selectedLines(e, first, last, sel);
    auto lines = getLines(e, first, last);
    bool allCommented = true;
    size_t indent = std::wstring::npos;
    for (const auto& l : lines) {
        std::wstring t = trim(l);
        if (t.empty()) continue;
        indent = std::min(indent, l.find_first_not_of(L" \t"));
        if (t.rfind(marker, 0) != 0) allCommented = false;
    }
    if (indent == std::wstring::npos) return;
    for (auto& l : lines) {
        if (trim(l).empty()) continue;
        if (allCommented) {
            size_t at = l.find(marker);
            size_t n = marker.size() + (at + marker.size() < l.size() && l[at + marker.size()] == L' ' ? 1 : 0);
            l.erase(at, n);
        } else {
            l.insert(indent, marker + L" ");
        }
    }
    replaceLines(e, first, last, lines);
}

void setZoom(int pt) {
    g.fontPt = std::clamp(pt, 7, 32);
    if (g.codeFont) DeleteObject(g.codeFont);
    LOGFONTW lf{};
    lf.lfHeight = -MulDiv(g.fontPt, g.dpi, 72);
    lf.lfQuality = CLEARTYPE_QUALITY;
    lstrcpynW(lf.lfFaceName, g.codeFace.c_str(), LF_FACESIZE);
    g.codeFont = CreateFontIndirectW(&lf);
    SendMessageW(g.gutter, WM_SETFONT, reinterpret_cast<WPARAM>(g.codeFont), FALSE);
    for (auto& d : g.docs) styleEditor(d->edit);
    layout();
    rehighlight();
    setStatusMessage(L"Zoom: " + std::to_wstring(g.fontPt) + L" pt");
    saveState();
}

// ---------------------------------------------------------------------------
// Find / go-to bar
// ---------------------------------------------------------------------------

std::wstring findBarText() {
    int n = GetWindowTextLengthW(g.findEdit);
    std::wstring s(static_cast<size_t>(n) + 1, L'\0');
    GetWindowTextW(g.findEdit, s.data(), n + 1);
    s.resize(static_cast<size_t>(n));
    return s;
}

void updateFindCount() {
    g.findResult.clear();
    HWND e = ed();
    std::wstring needle = findBarText();
    if (g.findGoto || !e || needle.empty()) {
        invalidate(g.findBar);
        return;
    }
    std::wstring hay = editorText(e);
    if (!g.matchCase) {
        hay = lower(hay);
        needle = lower(needle);
    }
    CHARRANGE sel;
    SendMessageW(e, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    int count = 0, current = 0;
    for (size_t p = hay.find(needle); p != std::wstring::npos; p = hay.find(needle, p + needle.size())) {
        ++count;
        if (static_cast<LONG>(p) == sel.cpMin) current = count;
    }
    g.findResult = count == 0 ? L"No results" : current ? std::to_wstring(current) + L" of " + std::to_wstring(count)
                                                         : std::to_wstring(count) + (count == 1 ? L" match" : L" matches");
    invalidate(g.findBar);
}

bool findFrom(LONG from, bool forward) {
    HWND e = ed();
    std::wstring needle = findBarText();
    if (!e || needle.empty()) return false;
    FINDTEXTEXW ft{};
    ft.lpstrText = needle.c_str();
    DWORD flags = (forward ? FR_DOWN : 0) | (g.matchCase ? FR_MATCHCASE : 0);
    ft.chrg = forward ? CHARRANGE{from, -1} : CHARRANGE{from, 0};
    LRESULT pos = SendMessageW(e, EM_FINDTEXTEXW, flags, reinterpret_cast<LPARAM>(&ft));
    if (pos < 0) {  // wrap around
        ft.chrg = forward ? CHARRANGE{0, -1} : CHARRANGE{-1, 0};
        pos = SendMessageW(e, EM_FINDTEXTEXW, flags, reinterpret_cast<LPARAM>(&ft));
    }
    if (pos < 0) return false;
    SendMessageW(e, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&ft.chrgText));
    SendMessageW(e, EM_SCROLLCARET, 0, 0);
    scheduleHighlight(10);
    return true;
}

void findStep(bool forward) {
    HWND e = ed();
    if (!e) return;
    CHARRANGE sel;
    SendMessageW(e, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    if (!findFrom(forward ? sel.cpMax : sel.cpMin, forward)) MessageBeep(MB_ICONWARNING);
    updateFindCount();
}

void showFindBar(bool gotoMode) {
    if (!ed()) return;
    g.findGoto = gotoMode;
    if (gotoMode) {
        LONG lines = static_cast<LONG>(SendMessageW(ed(), EM_GETLINECOUNT, 0, 0));
        std::wstring cue = L"Go to line (1 - " + std::to_wstring(lines) + L")";
        SendMessageW(g.findEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(cue.c_str()));
        SetWindowTextW(g.findEdit, L"");
    } else {
        SendMessageW(g.findEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Find"));
        CHARRANGE sel;
        SendMessageW(ed(), EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
        if (sel.cpMax > sel.cpMin && sel.cpMax - sel.cpMin < 200) {
            std::wstring text = editorText(ed()).substr(static_cast<size_t>(sel.cpMin), static_cast<size_t>(sel.cpMax - sel.cpMin));
            if (text.find(L'\r') == std::wstring::npos) SetWindowTextW(g.findEdit, text.c_str());
        }
    }
    ShowWindow(g.findBar, SW_SHOW);
    layout();
    SetFocus(g.findEdit);
    SendMessageW(g.findEdit, EM_SETSEL, 0, -1);
    updateFindCount();
}

void hideFindBar() {
    if (!IsWindowVisible(g.findBar)) return;
    ShowWindow(g.findBar, SW_HIDE);
    if (ed()) SetFocus(ed());
}

LRESULT CALLBACK findEditSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN) {
        if (wp == VK_ESCAPE) {
            hideFindBar();
            return 0;
        }
        if (wp == VK_RETURN) {
            if (g.findGoto) {
                LONG n = static_cast<LONG>(_wtol(findBarText().c_str()));
                hideFindBar();
                if (n > 0) goToLine(n, 1);
            } else {
                findStep(!(GetKeyState(VK_SHIFT) & 0x8000));
            }
            return 0;
        }
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    return DefSubclassProc(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Jump from an error message to the source line
// ---------------------------------------------------------------------------

bool jumpToMessage(const std::wstring& text) {
    static const std::wregex patterns[] = {
        std::wregex(LR"re(File "(.+?)", line (\d+))re"),                  // Python
        std::wregex(LR"re(^\s*(?:-->\s*)?(.+?):(\d+):(?:(\d+):)?)re"),    // GCC, Clang, Ember, Rust, Go, javac
        std::wregex(LR"re(^\s*(.+?)\((\d+)(?:,(\d+))?\))re"),             // MSVC, C#, Free Pascal
        std::wregex(LR"re(line (\d+) in (.+?):)re", std::regex::icase),    // Inno Setup
    };
    for (int i = 0; i < 4; ++i) {
        std::wsmatch m;
        if (!std::regex_search(text, m, patterns[i])) continue;
        std::wstring file = trim(i == 3 ? m[2].str() : m[1].str());
        LONG lineNo = std::stol(i == 3 ? m[1].str() : m[2].str());
        LONG col = (i == 1 || i == 2) && m[3].matched ? std::stol(m[3].str()) : 1;
        // Find the file: an open tab with that name, or the path itself.
        int target = -1;
        for (size_t k = 0; k < g.docs.size(); ++k) {
            if (!g.docs[k]->path.empty() && lower(fileName(g.docs[k]->path)) == lower(fileName(file))) target = static_cast<int>(k);
        }
        if (target < 0) {
            std::wstring candidate = file;
            if (!fileExists(candidate) && !g.buildPath.empty()) candidate = directoryOf(g.buildPath) + L"\\" + file;
            if (!fileExists(candidate)) continue;
            if (!openFile(candidate)) return true;
        } else {
            activate(target);
        }
        goToLine(lineNo, col);
        return true;
    }
    return false;
}

LRESULT CALLBACK outputSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_LBUTTONDBLCLK) {
        POINTL pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        LONG ch = static_cast<LONG>(SendMessageW(hwnd, EM_CHARFROMPOS, 0, reinterpret_cast<LPARAM>(&pt)));
        LONG lineNo = static_cast<LONG>(SendMessageW(hwnd, EM_EXLINEFROMCHAR, 0, ch));
        wchar_t buf[2048];
        *reinterpret_cast<WORD*>(buf) = 2047;
        LRESULT n = SendMessageW(hwnd, EM_GETLINE, lineNo, reinterpret_cast<LPARAM>(buf));
        if (jumpToMessage(std::wstring(buf, static_cast<size_t>(n)))) return 0;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Menus (owner-drawn so they follow the theme)
// ---------------------------------------------------------------------------

void ownerDrawMenu(HMENU menu) {
    int count = GetMenuItemCount(menu);
    for (int i = 0; i < count; ++i) {
        wchar_t text[256] = L"";
        MENUITEMINFOW mii{};
        mii.cbSize = sizeof mii;
        mii.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_DATA | MIIM_SUBMENU;
        mii.dwTypeData = text;
        mii.cch = 255;
        GetMenuItemInfoW(menu, i, TRUE, &mii);
        if (mii.dwItemData) continue;  // already converted
        auto* data = new MenuItemData;
        data->separator = (mii.fType & MFT_SEPARATOR) != 0;
        std::wstring s = text;
        size_t tab = s.find(L'\t');
        data->label = tab == std::wstring::npos ? s : s.substr(0, tab);
        if (tab != std::wstring::npos) data->shortcut = s.substr(tab + 1);
        data->label.erase(std::remove(data->label.begin(), data->label.end(), L'&'), data->label.end());
        MENUITEMINFOW set{};
        set.cbSize = sizeof set;
        set.fMask = MIIM_FTYPE | MIIM_DATA;
        set.fType = mii.fType | MFT_OWNERDRAW;
        set.dwItemData = reinterpret_cast<ULONG_PTR>(data);
        SetMenuItemInfoW(menu, i, TRUE, &set);
        if (mii.hSubMenu) ownerDrawMenu(mii.hSubMenu);
    }
    MENUINFO mi{};
    mi.cbSize = sizeof mi;
    mi.fMask = MIM_BACKGROUND;
    mi.hbrBack = g.menuBrush;
    SetMenuInfo(menu, &mi);
}

void updateMenuStates() {
    bool busy = g.runner.running();
    bool haveDoc = cur() != nullptr;
    auto enable = [](int id, bool on) { EnableMenuItem(g.menu, id, MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED)); };
    auto check = [](int id, bool on) { CheckMenuItem(g.menu, id, MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED)); };
    for (int id : {ID_BUILD_COMPILE, ID_BUILD_RUN, ID_BUILD_RUNONLY}) enable(id, !busy && haveDoc);
    enable(ID_BUILD_CUSTOM, !busy);
    enable(ID_BUILD_STOP, busy);
    for (int id : {ID_FILE_SAVE, ID_FILE_SAVEAS, ID_FILE_CLOSETAB, ID_EDIT_UNDO, ID_EDIT_REDO, ID_EDIT_CUT, ID_EDIT_PASTE,
                   ID_EDIT_FIND, ID_EDIT_FINDNEXT, ID_EDIT_FINDPREV, ID_EDIT_GOTO, ID_EDIT_COMMENT, ID_VIEW_LANGUAGE,
                   ID_FILE_OPENFOLDER}) {
        enable(id, haveDoc);
    }
    if (haveDoc) {
        enable(ID_EDIT_UNDO, SendMessageW(ed(), EM_CANUNDO, 0, 0) != 0);
        enable(ID_EDIT_REDO, SendMessageW(ed(), EM_CANREDO, 0, 0) != 0);
        enable(ID_FILE_OPENFOLDER, !cur()->path.empty());
    }
    check(ID_VIEW_EXPLORER, g.showSidebar);
    check(ID_VIEW_OUTPUT, g.showOutput);
    check(ID_VIEW_THEME, g.dark);
}

void onMeasureMenu(MEASUREITEMSTRUCT* mis) {
    auto* data = reinterpret_cast<MenuItemData*>(mis->itemData);
    if (!data) return;
    if (data->separator) {
        mis->itemHeight = static_cast<UINT>(scale(9));
        mis->itemWidth = static_cast<UINT>(scale(40));
        return;
    }
    HDC hdc = GetDC(g.main);
    int w = textWidth(hdc, data->label, g.uiFont) +
            (data->shortcut.empty() ? 0 : textWidth(hdc, data->shortcut, g.uiFont) + scale(40));
    ReleaseDC(g.main, hdc);
    mis->itemWidth = static_cast<UINT>(w + scale(56));
    mis->itemHeight = static_cast<UINT>(scale(28));
}

void onDrawMenu(DRAWITEMSTRUCT* dis) {
    auto* data = reinterpret_cast<MenuItemData*>(dis->itemData);
    if (!data) return;
    const Theme& t = theme();
    RECT rc = dis->rcItem;
    fillRect(dis->hDC, rc, t.menuBg);
    if (data->separator) {
        RECT l{rc.left + scale(10), (rc.top + rc.bottom) / 2, rc.right - scale(10), (rc.top + rc.bottom) / 2 + 1};
        fillRect(dis->hDC, l, t.menuBorder);
        return;
    }
    bool disabled = dis->itemState & (ODS_DISABLED | ODS_GRAYED);
    if ((dis->itemState & ODS_SELECTED) && !disabled) {
        RECT h{rc.left + scale(4), rc.top + scale(1), rc.right - scale(4), rc.bottom - scale(1)};
        fillRoundRect(dis->hDC, h, scale(4), t.menuHover);
    }
    COLORREF text = disabled ? t.menuDim : t.menuText;
    if (dis->itemState & ODS_CHECKED) {
        RECT box{rc.left + scale(10), rc.top + scale(6), rc.left + scale(26), rc.bottom - scale(6)};
        drawIcon(dis->hDC, Icon::Check, box, text);
    }
    RECT tr{rc.left + scale(34), rc.top, rc.right - scale(14), rc.bottom};
    drawText(dis->hDC, data->label, tr, text, g.uiFont, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    if (!data->shortcut.empty()) drawText(dis->hDC, data->shortcut, tr, t.menuDim, g.uiFont, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
}

RECT menuTitleRect(int index) {
    for (const Hit& h : g.panels[Panel::MenuBar].hits) {
        if (h.id == kMenuBase + index) return h.rc;
    }
    return RECT{};
}

int menuTitleAt(POINT screen) {
    POINT pt = screen;
    ScreenToClient(g.menubar, &pt);
    for (const Hit& h : g.panels[Panel::MenuBar].hits) {
        if (PtInRect(&h.rc, pt)) return h.id - kMenuBase;
    }
    return -1;
}

// While a menu is open, moving to another title (or pressing Left/Right)
// switches menus, as in a normal menu bar.
LRESULT CALLBACK menuFilterHook(int code, WPARAM wp, LPARAM lp) {
    if (code == MSGF_MENU) {
        auto* msg = reinterpret_cast<MSG*>(lp);
        int count = static_cast<int>(g.menuTitles.size());
        if (msg->message == WM_MOUSEMOVE) {
            int idx = menuTitleAt(msg->pt);
            if (idx >= 0 && idx != g.openMenu) {
                g.pendingMenu = idx;
                EndMenu();
                return TRUE;
            }
        } else if (msg->message == WM_KEYDOWN && (msg->wParam == VK_LEFT || msg->wParam == VK_RIGHT)) {
            g.pendingMenu = (g.openMenu + (msg->wParam == VK_RIGHT ? 1 : count - 1)) % count;
            EndMenu();
            return TRUE;
        }
    }
    return CallNextHookEx(g.menuHook, code, wp, lp);
}

void openMenuBar(int index) {
    while (index >= 0) {
        g.openMenu = index;
        g.pendingMenu = -1;
        invalidate(g.menubar);
        UpdateWindow(g.menubar);
        updateMenuStates();
        RECT r = menuTitleRect(index);
        POINT pt{r.left, r.bottom};
        ClientToScreen(g.menubar, &pt);
        g.menuHook = SetWindowsHookExW(WH_MSGFILTER, menuFilterHook, nullptr, GetCurrentThreadId());
        TrackPopupMenuEx(GetSubMenu(g.menu, index), TPM_LEFTALIGN | TPM_TOPALIGN | TPM_LEFTBUTTON, pt.x, pt.y, g.main, nullptr);
        UnhookWindowsHookEx(g.menuHook);
        g.menuHook = nullptr;
        index = g.pendingMenu;
    }
    g.openMenu = -1;
    g.panels[Panel::MenuBar].hover = 0;
    invalidate(g.menubar);
}

// A one-off owner-drawn popup; returns the chosen id or 0.
int popup(HMENU menu, POINT screen) {
    ownerDrawMenu(menu);
    return TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON, screen.x, screen.y, g.main,
                            nullptr);
}

void freeMenuData(HMENU menu) {
    int count = GetMenuItemCount(menu);
    for (int i = 0; i < count; ++i) {
        MENUITEMINFOW mii{};
        mii.cbSize = sizeof mii;
        mii.fMask = MIIM_DATA;
        GetMenuItemInfoW(menu, i, TRUE, &mii);
        delete reinterpret_cast<MenuItemData*>(mii.dwItemData);
    }
}

void chooseLanguage(POINT screen) {
    Doc* d = cur();
    if (!d) return;
    HMENU m = CreatePopupMenu();
    std::wstring detected;
    if (!d->path.empty()) {
        if (const Profile* p = findProfile(g.profiles, d->path)) detected = L"  (" + p->name + L")";
    }
    AppendMenuW(m, MF_STRING | (d->langOverride < 0 ? MF_CHECKED : 0), 1, (L"Detect from file name" + detected).c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    for (size_t i = 0; i < g.profiles.size(); ++i) {
        UINT flags = MF_STRING | (d->langOverride == static_cast<int>(i) ? MF_CHECKED : 0);
        if (i > 0 && i % 25 == 0) flags |= MF_MENUBARBREAK;  // keep long lists on screen
        AppendMenuW(m, flags, 100 + i, g.profiles[i].name.c_str());
    }
    int id = popup(m, screen);
    freeMenuData(m);
    DestroyMenu(m);
    if (id == 1) d->langOverride = -1;
    else if (id >= 100) d->langOverride = id - 100;
    else return;
    rehighlight();
    invalidateChrome();
}

// ---------------------------------------------------------------------------
// Custom-drawn panels
// ---------------------------------------------------------------------------

struct Painter {
    HDC dc;
    PanelState& st;
    void hit(const RECT& r, int id) { st.hits.push_back({r, id}); }
    bool hover(int id) const { return st.hover == id; }
};

// A flat button: icon (and optional label); returns its width.
int toolButton(Painter& p, int x, int y, int h, Icon icon, const std::wstring& label, int id, bool enabled,
               COLORREF fill = CLR_INVALID, COLORREF fg = CLR_INVALID) {
    const Theme& t = theme();
    int iconSize = scale(16);
    int w = label.empty() ? h : scale(14) + iconSize + scale(6) + textWidth(p.dc, label, g.uiBold) + scale(14);
    RECT r{x, y, x + w, y + h};
    bool hot = enabled && p.hover(id);
    if (fill != CLR_INVALID && enabled) {
        fillRoundRect(p.dc, r, scale(5), hot ? mix(fill, RGB(255, 255, 255), 0.12) : fill);
    } else if (hot) {
        fillRoundRect(p.dc, r, scale(5), p.st.pressed == id ? t.pressed : t.hover);
    }
    COLORREF color = !enabled ? mix(t.chromeDim, t.chrome, 0.45) : fg != CLR_INVALID ? fg : t.chromeText;
    int ix = label.empty() ? x + (w - iconSize) / 2 : x + scale(12);
    RECT ir{ix, y + (h - iconSize) / 2, ix + iconSize, y + (h - iconSize) / 2 + iconSize};
    drawIcon(p.dc, icon, ir, color);
    if (!label.empty()) {
        RECT tr{ir.right + scale(6), y, x + w, y + h};
        drawText(p.dc, label, tr, color, g.uiBold, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    }
    if (enabled) p.hit(r, id);
    return w;
}

void separator(Painter& p, int x, int y, int h) {
    RECT r{x, y + h / 4, x + 1, y + h - h / 4};
    fillRect(p.dc, r, theme().border);
}

void paintMenuBar(HDC dc, const RECT& rc, PanelState& st) {
    const Theme& t = theme();
    Painter p{dc, st};
    fillRect(dc, rc, t.chrome);
    int s = scale(16);
    DrawIconEx(dc, scale(10), (rc.bottom - s) / 2, g.appIconSmall, s, s, 0, nullptr, DI_NORMAL);
    int x = scale(32);
    for (size_t i = 0; i < g.menuTitles.size(); ++i) {
        int w = textWidth(dc, g.menuTitles[i], g.uiFont) + scale(18);
        RECT r{x, scale(3), x + w, rc.bottom - scale(3)};
        int id = kMenuBase + static_cast<int>(i);
        if (g.openMenu == static_cast<int>(i)) fillRoundRect(dc, r, scale(4), t.pressed);
        else if (p.hover(id)) fillRoundRect(dc, r, scale(4), t.hover);
        drawText(dc, g.menuTitles[i], r, t.chromeText, g.uiFont, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        p.hit(r, id);
        x += w + scale(2);
    }
}

void paintToolBar(HDC dc, const RECT& rc, PanelState& st) {
    const Theme& t = theme();
    Painter p{dc, st};
    fillRect(dc, rc, t.chrome);
    RECT bottom{0, rc.bottom - 1, rc.right, rc.bottom};
    fillRect(dc, bottom, t.border);
    int h = scale(32), y = (rc.bottom - h) / 2, x = scale(8);
    bool busy = g.runner.running();
    bool haveDoc = cur() != nullptr;
    x += toolButton(p, x, y, h, Icon::Sidebar, L"", ID_VIEW_EXPLORER, true) + scale(4);
    separator(p, x, y, h);
    x += scale(8);
    x += toolButton(p, x, y, h, Icon::NewFile, L"", ID_FILE_NEW, true) + scale(2);
    x += toolButton(p, x, y, h, Icon::OpenFile, L"", ID_FILE_OPEN, true) + scale(2);
    x += toolButton(p, x, y, h, Icon::Save, L"", ID_FILE_SAVE, haveDoc) + scale(8);
    separator(p, x, y, h);
    x += scale(10);
    x += toolButton(p, x, y, h, Icon::Run, L"Run", ID_BUILD_RUN, haveDoc && !busy, t.runBg, t.runText) + scale(6);
    x += toolButton(p, x, y, h, Icon::Compile, L"Compile", ID_BUILD_COMPILE, haveDoc && !busy) + scale(2);
    x += toolButton(p, x, y, h, Icon::Stop, L"Stop", ID_BUILD_STOP, busy, busy ? t.stopBg : CLR_INVALID,
                    busy ? RGB(255, 255, 255) : CLR_INVALID) + scale(10);
    separator(p, x, y, h);
    x += scale(10);

    // Language selector.
    std::wstring lang = L"Plain text";
    if (const Profile* pr = activeProfile()) lang = pr->name;
    if (!haveDoc) lang = L"No file open";
    int w = std::max(scale(150), textWidth(dc, lang, g.uiFont) + scale(64));
    RECT r{x, y + scale(2), x + w, y + h - scale(2)};
    fillRoundRect(dc, r, scale(5), p.hover(ID_VIEW_LANGUAGE) ? mix(t.inputBg, t.chromeText, 0.08) : t.inputBg);
    strokeRoundRect(dc, r, scale(5), t.inputBorder, 1.0f);
    RECT ir{r.left + scale(10), r.top + (r.bottom - r.top - scale(14)) / 2, r.left + scale(24),
            r.top + (r.bottom - r.top - scale(14)) / 2 + scale(14)};
    drawIcon(dc, Icon::Terminal, ir, t.chromeDim);
    RECT tr{ir.right + scale(8), r.top, r.right - scale(28), r.bottom};
    drawText(dc, lang, tr, haveDoc ? t.chromeText : t.chromeDim, g.uiFont, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    RECT cr{r.right - scale(24), r.top + (r.bottom - r.top - scale(12)) / 2, r.right - scale(12),
            r.top + (r.bottom - r.top - scale(12)) / 2 + scale(12)};
    drawIcon(dc, Icon::ChevronDown, cr, t.chromeDim);
    if (haveDoc) p.hit(r, ID_VIEW_LANGUAGE);

    // Right side: theme switch.
    int rx = rc.right - scale(8) - h;
    toolButton(p, rx, y, h, g.dark ? Icon::Sun : Icon::Moon, L"", ID_VIEW_THEME, true);
}

void paintTabs(HDC dc, const RECT& rc, PanelState& st) {
    const Theme& t = theme();
    Painter p{dc, st};
    fillRect(dc, rc, t.tabBar);
    RECT bottom{0, rc.bottom - 1, rc.right, rc.bottom};
    fillRect(dc, bottom, t.border);
    int n = static_cast<int>(g.docs.size());
    if (n == 0) return;
    std::vector<int> widths;
    int total = 0;
    for (const auto& d : g.docs) {
        int w = std::clamp(textWidth(dc, docName(*d), g.uiBold) + scale(62), scale(100), scale(280));
        widths.push_back(w);
        total += w;
    }
    if (total > rc.right) {  // shrink to fit
        int each = std::max(scale(70), static_cast<int>(rc.right / n));
        for (auto& w : widths) w = std::min(w, each);
    }
    int x = 0;
    for (int i = 0; i < n; ++i) {
        const Doc& d = *g.docs[i];
        bool activeTab = i == g.active;
        int tabId = kTabBase + i * 2, closeId = tabId + 1;
        RECT r{x, 0, x + widths[i], rc.bottom};
        bool hot = p.hover(tabId) || p.hover(closeId);
        fillRect(dc, r, activeTab ? t.tabActive : hot ? mix(t.tabInactive, t.chromeText, 0.05) : t.tabInactive);
        if (activeTab) {
            RECT accent{r.left, 0, r.right, scale(2)};
            fillRect(dc, accent, t.accent);
        } else {
            RECT b{r.left, rc.bottom - 1, r.right, rc.bottom};
            fillRect(dc, b, t.border);
        }
        RECT sep{r.right - 1, 0, r.right, rc.bottom};
        fillRect(dc, sep, t.border);
        RECT dot{r.left + scale(12), (rc.bottom - scale(8)) / 2, r.left + scale(20), (rc.bottom - scale(8)) / 2 + scale(8)};
        drawIcon(dc, Icon::Dot, dot, docProfile(d) ? t.accent : t.chromeDim);
        RECT tr{dot.right + scale(8), 0, r.right - scale(30), rc.bottom};
        drawText(dc, docName(d), tr, activeTab ? t.tabText : t.tabTextDim, activeTab ? g.uiBold : g.uiFont,
                 DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        RECT cb{r.right - scale(26), (rc.bottom - scale(20)) / 2, r.right - scale(6), (rc.bottom - scale(20)) / 2 + scale(20)};
        bool modified = docModified(d);
        if (p.hover(closeId)) fillRoundRect(dc, cb, scale(4), t.hover);
        RECT ib{cb.left + scale(3), cb.top + scale(3), cb.right - scale(3), cb.bottom - scale(3)};
        if (modified && !p.hover(closeId)) {
            RECT md{cb.left + scale(6), cb.top + scale(6), cb.right - scale(6), cb.bottom - scale(6)};
            drawIcon(dc, Icon::Dot, md, activeTab ? t.tabText : t.tabTextDim);
        } else if (activeTab || hot) {
            drawIcon(dc, Icon::Close, ib, activeTab ? t.tabText : t.tabTextDim);
        }
        p.hit(cb, closeId);
        p.hit(r, tabId);
        x += widths[i];
    }
}

void paintSidebar(HDC dc, const RECT& rc, PanelState& st) {
    const Theme& t = theme();
    Painter p{dc, st};
    fillRect(dc, rc, t.sidebarBg);
    RECT title{scale(14), 0, rc.right, sidebarHeaderH()};
    drawText(dc, L"EXPLORER", title, t.chromeDim, g.uiSmallBold, DT_SINGLELINE | DT_VCENTER);
    int h = scale(26), y = (sidebarHeaderH() - h) / 2;
    int x = rc.right - scale(8) - h;
    toolButton(p, x, y, h, Icon::Refresh, L"", kActRefresh, !g.folder.empty());
    x -= h + scale(2);
    toolButton(p, x, y, h, Icon::OpenFolder, L"", ID_FILE_OPENDIR, true);
    if (g.folder.empty()) {
        RECT msg{scale(16), sidebarHeaderH() + scale(16), rc.right - scale(16), sidebarHeaderH() + scale(70)};
        drawText(dc, L"No folder is open. Open one to browse its files here.", msg, t.chromeDim, g.uiFont,
                 DT_WORDBREAK | DT_LEFT);
        RECT b{scale(16), msg.bottom + scale(6), rc.right - scale(16), msg.bottom + scale(6) + scale(32)};
        fillRoundRect(dc, b, scale(5), p.hover(kActOpenFolderBig) ? mix(t.statusIdle, RGB(255, 255, 255), 0.12) : t.statusIdle);
        drawText(dc, L"Open Folder", b, RGB(255, 255, 255), g.uiBold, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        p.hit(b, kActOpenFolderBig);
    }
}

void paintSplitter(HDC dc, const RECT& rc, PanelState&) {
    const Theme& t = theme();
    fillRect(dc, rc, t.sidebarBg);
    RECT l{rc.right - 1, 0, rc.right, rc.bottom};
    fillRect(dc, l, t.border);
}

void paintOutputHeader(HDC dc, const RECT& rc, PanelState& st) {
    const Theme& t = theme();
    Painter p{dc, st};
    fillRect(dc, rc, t.chrome);
    RECT top{0, 0, rc.right, 1};
    fillRect(dc, top, t.border);
    RECT title{scale(14), 0, rc.right, rc.bottom};
    drawText(dc, L"OUTPUT", title, t.chromeText, g.uiSmallBold, DT_SINGLELINE | DT_VCENTER);
    int x = scale(14) + textWidth(dc, L"OUTPUT", g.uiSmallBold) + scale(16);

    // Build status chip.
    COLORREF chip = CLR_INVALID;
    Icon icon = Icon::Dot;
    std::wstring text;
    switch (g.buildState) {
        case BuildState::Building:
            chip = t.statusBusy;
            text = L"Building" + std::wstring(static_cast<size_t>(g.spinner % 4), L'.');
            break;
        case BuildState::Succeeded:
            chip = t.ok;
            icon = Icon::Check;
            text = g.buildSummary;
            break;
        case BuildState::Failed:
            chip = t.error;
            icon = Icon::Cross;
            text = g.buildSummary;
            break;
        case BuildState::Stopped:
            chip = t.error;
            icon = Icon::Stop;
            text = L"Stopped";
            break;
        case BuildState::Idle: break;
    }
    if (chip != CLR_INVALID) {
        int w = textWidth(dc, text, g.uiSmall) + scale(34);
        RECT c{x, (rc.bottom - scale(20)) / 2, x + w, (rc.bottom - scale(20)) / 2 + scale(20)};
        fillRoundRect(dc, c, scale(10), mix(t.chrome, chip, 0.22));
        RECT ic{c.left + scale(8), c.top + scale(4), c.left + scale(20), c.bottom - scale(4)};
        drawIcon(dc, icon, ic, chip);
        RECT tc{ic.right + scale(6), c.top, c.right, c.bottom};
        drawText(dc, text, tc, mix(chip, t.chromeText, 0.35), g.uiSmall, DT_SINGLELINE | DT_VCENTER);
    }

    int h = scale(24), y = (rc.bottom - h) / 2, bx = rc.right - scale(8) - h;
    toolButton(p, bx, y, h, g.showOutput ? Icon::ChevronDown : Icon::ChevronUp, L"", ID_VIEW_OUTPUT, true);
    bx -= h + scale(2);
    toolButton(p, bx, y, h, Icon::Trash, L"", ID_BUILD_CLEAROUT, true);
}

void paintStatus(HDC dc, const RECT& rc, PanelState& st) {
    const Theme& t = theme();
    Painter p{dc, st};
    COLORREF bg = t.statusIdle;
    std::wstring state = L"Ready";
    Icon icon = Icon::Check;
    switch (g.buildState) {
        case BuildState::Building: bg = t.statusBusy; state = L"Building"; icon = Icon::Compile; break;
        case BuildState::Succeeded: bg = t.statusOk; state = L"Build succeeded"; icon = Icon::Check; break;
        case BuildState::Failed: bg = t.statusError; state = L"Build failed"; icon = Icon::Cross; break;
        case BuildState::Stopped: bg = t.statusError; state = L"Stopped"; icon = Icon::Stop; break;
        case BuildState::Idle: break;
    }
    fillRect(dc, rc, bg);
    COLORREF fg = t.statusText;
    int x = scale(10);
    RECT ir{x, (rc.bottom - scale(12)) / 2, x + scale(12), (rc.bottom - scale(12)) / 2 + scale(12)};
    drawIcon(dc, icon, ir, fg);
    x = ir.right + scale(6);
    RECT sr{x, 0, x + textWidth(dc, state, g.uiSmallBold) + scale(4), rc.bottom};
    drawText(dc, state, sr, fg, g.uiSmallBold, DT_SINGLELINE | DT_VCENTER);
    x = sr.right + scale(14);

    // Right-aligned items, from the right edge.
    struct Item {
        std::wstring text;
        int id;
    };
    std::vector<Item> items;
    if (Doc* d = cur()) {
        CHARRANGE sel;
        SendMessageW(d->edit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
        LONG lineNo = static_cast<LONG>(SendMessageW(d->edit, EM_EXLINEFROMCHAR, 0, sel.cpMax));
        LONG col = sel.cpMax - static_cast<LONG>(SendMessageW(d->edit, EM_LINEINDEX, lineNo, 0));
        std::wstring pos = L"Ln " + std::to_wstring(lineNo + 1) + L", Col " + std::to_wstring(col + 1);
        if (sel.cpMax != sel.cpMin) pos += L"  (" + std::to_wstring(std::abs(sel.cpMax - sel.cpMin)) + L" selected)";
        const Profile* pr = docProfile(*d);
        std::wstring lang = pr ? pr->name : L"Plain text";
        if (pr && !pr->tool.empty() && !toolInstalled(*pr, nullptr)) lang += L" (" + fileName(pr->tool) + L" missing)";
        items = {{lang, ID_VIEW_LANGUAGE}, {d->crlf ? L"CRLF" : L"LF", kActEol}, {d->bom ? L"UTF-8 BOM" : L"UTF-8", 0},
                 {L"Spaces: 4", 0}, {pos, ID_EDIT_GOTO}};
    }
    int right = rc.right - scale(8);
    int minX = x;
    for (const Item& it : items) {
        int w = textWidth(dc, it.text, g.uiSmall) + scale(20);
        RECT r{right - w, 0, right, rc.bottom};
        if (r.left < minX) break;
        if (it.id && p.hover(it.id)) fillRect(dc, r, mix(bg, RGB(255, 255, 255), 0.15));
        drawText(dc, it.text, r, fg, g.uiSmall, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        if (it.id) p.hit(r, it.id);
        right -= w;
    }
    RECT mr{x, 0, right - scale(10), rc.bottom};
    drawText(dc, g.statusMessage, mr, mix(fg, bg, 0.2), g.uiSmall, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
}

void paintWelcome(HDC dc, const RECT& rc, PanelState& st) {
    const Theme& t = theme();
    Painter p{dc, st};
    fillRect(dc, rc, t.editorBg);
    int colW = std::min(static_cast<int>(rc.right) - scale(80), scale(920));
    int left = (rc.right - colW) / 2;
    int y = std::max(scale(40), static_cast<int>(rc.bottom) / 10);

    int icon = scale(56);
    DrawIconEx(dc, left, y, g.appIconLarge, icon, icon, 0, nullptr, DI_NORMAL);
    RECT title{left + icon + scale(18), y - scale(6), left + colW, y + scale(40)};
    drawText(dc, L"Ember Studio", title, t.chromeText, g.titleFont, DT_SINGLELINE | DT_TOP);
    RECT sub{left + icon + scale(20), y + scale(36), left + colW, y + scale(62)};
    drawText(dc, L"Edit, compile and run code in any language", sub, t.chromeDim, g.subtitleFont, DT_SINGLELINE | DT_TOP);
    y += icon + scale(40);

    int half = colW / 2 - scale(20);
    COLORREF link = t.dark ? RGB(76, 166, 255) : RGB(0, 95, 184);
    auto heading = [&](int x, int yy, const std::wstring& text) {
        RECT r{x, yy, x + half, yy + scale(28)};
        drawText(dc, text, r, t.chromeText, g.subtitleFont, DT_SINGLELINE | DT_VCENTER);
        return yy + scale(36);
    };
    auto action = [&](int x, int yy, Icon ic, const std::wstring& text, const std::wstring& hint, int id) {
        RECT row{x - scale(8), yy, x + half, yy + scale(30)};
        if (p.hover(id)) fillRoundRect(dc, row, scale(5), t.hover);
        RECT ir{x, yy + scale(7), x + scale(16), yy + scale(23)};
        drawIcon(dc, ic, ir, link);
        RECT tr{x + scale(26), yy, x + half, yy + scale(30)};
        drawText(dc, text, tr, link, g.uiFont, DT_SINGLELINE | DT_VCENTER);
        if (!hint.empty()) {
            RECT hr{x + scale(26), yy, x + half - scale(8), yy + scale(30)};
            drawText(dc, hint, hr, t.chromeDim, g.uiSmall, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
        }
        p.hit(row, id);
        return yy + scale(32);
    };

    // Left column: start actions and recent files.
    int ly = heading(left, y, L"Start");
    ly = action(left, ly, Icon::NewFile, L"New File", L"Ctrl+N", ID_FILE_NEW);
    ly = action(left, ly, Icon::OpenFile, L"Open File...", L"Ctrl+O", ID_FILE_OPEN);
    ly = action(left, ly, Icon::OpenFolder, L"Open Folder...", L"Ctrl+Shift+O", ID_FILE_OPENDIR);
    ly = action(left, ly, Icon::Compile, L"Compiler Settings", L"", ID_TOOLS_SETTINGS);
    ly += scale(20);
    ly = heading(left, ly, L"Recent");
    if (g.recent.empty()) {
        RECT r{left, ly, left + half, ly + scale(24)};
        drawText(dc, L"Files you open will appear here.", r, t.chromeDim, g.uiFont, DT_SINGLELINE | DT_VCENTER);
    }
    for (size_t i = 0; i < g.recent.size() && i < 8; ++i) {
        int id = kRecentBase + static_cast<int>(i);
        RECT row{left - scale(8), ly, left + half, ly + scale(28)};
        if (p.hover(id)) fillRoundRect(dc, row, scale(5), t.hover);
        RECT nr{left, ly, left + half, ly + scale(28)};
        std::wstring name = fileName(g.recent[i]);
        drawText(dc, name, nr, link, g.uiFont, DT_SINGLELINE | DT_VCENTER);
        int nw = textWidth(dc, name, g.uiFont);
        RECT dr{left + nw + scale(10), ly, left + half - scale(8), ly + scale(28)};
        drawText(dc, directoryOf(g.recent[i]), dr, t.chromeDim, g.uiSmall, DT_SINGLELINE | DT_VCENTER | DT_PATH_ELLIPSIS);
        p.hit(row, id);
        ly += scale(28);
    }

    // Right column: compilers found on this PC, and shortcuts.
    int rx = left + colW / 2 + scale(20);
    int ry = heading(rx, y, L"Ready to compile on this PC");
    int cx = rx;
    for (const auto& name : g.readyLanguages) {
        int w = textWidth(dc, name, g.uiSmall) + scale(30);
        if (cx + w > rx + half) {
            cx = rx;
            ry += scale(32);
        }
        RECT chip{cx, ry, cx + w, ry + scale(26)};
        fillRoundRect(dc, chip, scale(13), mix(t.editorBg, t.ok, t.dark ? 0.16 : 0.12));
        RECT dot{chip.left + scale(10), chip.top + scale(9), chip.left + scale(18), chip.top + scale(17)};
        drawIcon(dc, Icon::Dot, dot, t.ok);
        RECT tr{dot.right + scale(5), chip.top, chip.right, chip.bottom};
        drawText(dc, name, tr, t.chromeText, g.uiSmall, DT_SINGLELINE | DT_VCENTER);
        cx += w + scale(6);
    }
    ry += scale(40);
    if (g.missingLanguages > 0) {
        std::wstring more = std::to_wstring(g.missingLanguages) + L" more languages can be added \x2192 see all compilers";
        RECT r{rx - scale(8), ry, rx + half, ry + scale(28)};
        if (p.hover(ID_TOOLS_COMPILERS)) fillRoundRect(dc, r, scale(5), t.hover);
        RECT tr{rx, ry, rx + half, ry + scale(28)};
        drawText(dc, more, tr, link, g.uiFont, DT_SINGLELINE | DT_VCENTER);
        p.hit(r, ID_TOOLS_COMPILERS);
        ry += scale(44);
    }
    ry = heading(rx, ry, L"Shortcuts");
    const std::pair<const wchar_t*, const wchar_t*> keys[] = {
        {L"Compile and run", L"F5"}, {L"Compile", L"F7"},           {L"Stop", L"Ctrl+F2"},
        {L"Find", L"Ctrl+F"},        {L"Go to line", L"Ctrl+G"},    {L"Toggle comment", L"Ctrl+/"},
        {L"Explorer", L"Ctrl+B"},    {L"Output panel", L"Ctrl+J"}, {L"Zoom", L"Ctrl+Wheel"},
    };
    for (const auto& [what, key] : keys) {
        RECT a{rx, ry, rx + scale(150), ry + scale(24)};
        drawText(dc, what, a, t.chromeDim, g.uiFont, DT_SINGLELINE | DT_VCENTER);
        int kw = textWidth(dc, key, g.uiSmall) + scale(14);
        RECT k{rx + scale(160), ry + scale(2), rx + scale(160) + kw, ry + scale(22)};
        fillRoundRect(dc, k, scale(4), t.dark ? RGB(50, 50, 55) : RGB(232, 232, 236));
        drawText(dc, key, k, t.chromeText, g.uiSmall, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        ry += scale(26);
    }
}

void paintFindBar(HDC dc, const RECT& rc, PanelState& st) {
    const Theme& t = theme();
    Painter p{dc, st};
    fillRect(dc, rc, t.editorBg);
    fillRoundRect(dc, rc, scale(6), t.menuBg);
    strokeRoundRect(dc, rc, scale(6), t.menuBorder, 1.0f);
    // Input field outline (the edit control sits inside it).
    RECT field{scale(8), scale(6), rc.right - (g.findGoto ? scale(40) : scale(196)), rc.bottom - scale(6)};
    fillRoundRect(dc, field, scale(4), t.inputBg);
    strokeRoundRect(dc, field, scale(4), GetFocus() == g.findEdit ? t.accent : t.inputBorder, 1.0f);
    int h = scale(24), y = (rc.bottom - h) / 2, x = rc.right - scale(8) - h;
    toolButton(p, x, y, h, Icon::Close, L"", kActFindClose, true);
    if (g.findGoto) return;
    x -= h + scale(2);
    toolButton(p, x, y, h, Icon::Down, L"", ID_EDIT_FINDNEXT, true);
    x -= h + scale(2);
    toolButton(p, x, y, h, Icon::Up, L"", ID_EDIT_FINDPREV, true);
    x -= h + scale(4);
    if (g.matchCase) {
        RECT on{x, y, x + h, y + h};
        fillRoundRect(dc, on, scale(4), mix(t.menuBg, t.accent, 0.35));
    }
    toolButton(p, x, y, h, Icon::CaseSensitive, L"", kActCase, true, CLR_INVALID, g.matchCase ? t.accent : CLR_INVALID);
    RECT cr{field.right + scale(4), 0, x - scale(4), rc.bottom};
    drawText(dc, g.findResult, cr, g.findResult == L"No results" ? t.error : t.chromeDim, g.uiSmall,
             DT_SINGLELINE | DT_VCENTER | DT_CENTER);
}

void paintPanel(Panel kind, HWND hwnd) {
    BufferedPaint bp(hwnd);
    PanelState& st = g.panels[kind];
    st.hits.clear();
    switch (kind) {
        case Panel::MenuBar: paintMenuBar(bp.dc, bp.rc, st); break;
        case Panel::ToolBar: paintToolBar(bp.dc, bp.rc, st); break;
        case Panel::Tabs: paintTabs(bp.dc, bp.rc, st); break;
        case Panel::Sidebar: paintSidebar(bp.dc, bp.rc, st); break;
        case Panel::Splitter: paintSplitter(bp.dc, bp.rc, st); break;
        case Panel::OutputHeader: paintOutputHeader(bp.dc, bp.rc, st); break;
        case Panel::Status: paintStatus(bp.dc, bp.rc, st); break;
        case Panel::Welcome: paintWelcome(bp.dc, bp.rc, st); break;
        case Panel::FindBar: paintFindBar(bp.dc, bp.rc, st); break;
    }
}

int hitAt(Panel kind, POINT pt) {
    for (const Hit& h : g.panels[kind].hits) {
        if (PtInRect(&h.rc, pt)) return h.id;
    }
    return 0;
}

void onCommand(int id);

void onPanelClick(Panel kind, int id, HWND hwnd, bool middle) {
    if (id >= kMenuBase && id < kMenuBase + 20) {
        openMenuBar(id - kMenuBase);
        return;
    }
    if (id >= kTabBase && id < kTabBase + 20000) {
        int index = (id - kTabBase) / 2;
        bool close = middle || (id - kTabBase) % 2 == 1;
        if (close) closeDoc(index);
        else activate(index);
        return;
    }
    if (id >= kRecentBase && id < kRecentBase + 100) {
        size_t i = static_cast<size_t>(id - kRecentBase);
        if (i < g.recent.size()) openFile(g.recent[i]);
        return;
    }
    if (middle) return;
    switch (id) {
        case kActRefresh: rebuildTree(); return;
        case kActOpenFolderBig: openFolderDialog(); return;
        case kActEol:
            if (Doc* d = cur()) {
                d->crlf = !d->crlf;
                SendMessageW(d->edit, EM_SETMODIFY, TRUE, 0);
                updateTitle();
                invalidateChrome();
            }
            return;
        case kActCase:
            g.matchCase = !g.matchCase;
            updateFindCount();
            SetFocus(g.findEdit);
            return;
        case kActFindClose: hideFindBar(); return;
        case ID_VIEW_LANGUAGE: {
            RECT r{};
            for (const Hit& h : g.panels[kind].hits) {
                if (h.id == id) r = h.rc;
            }
            POINT pt{r.left, kind == Panel::Status ? r.top : r.bottom + scale(2)};
            ClientToScreen(hwnd, &pt);
            chooseLanguage(pt);
            return;
        }
    }
    onCommand(id);
    if (kind == Panel::FindBar && IsWindowVisible(g.findBar)) SetFocus(g.findEdit);
}

LRESULT CALLBACK panelProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto kind = static_cast<Panel>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    PanelState& st = g.panels[kind];
    switch (msg) {
        case WM_PAINT:
            paintPanel(kind, hwnd);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE: {
            if (!st.tracking) {
                TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
                st.tracking = true;
            }
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (g.draggingSidebar && kind == Panel::Splitter) {
                POINT sp = pt;
                MapWindowPoints(hwnd, g.main, &sp, 1);
                g.sidebarWidth = sp.x;
                layout();
                return 0;
            }
            if (g.draggingOutput && kind == Panel::OutputHeader) {
                POINT sp = pt;
                MapWindowPoints(hwnd, g.main, &sp, 1);
                RECT sr;
                GetWindowRect(g.status, &sr);
                RECT cr;
                GetClientRect(g.main, &cr);
                g.outputHeight = cr.bottom - (sr.bottom - sr.top) - sp.y - outHeaderH() / 2;
                layout();
                return 0;
            }
            int h = hitAt(kind, pt);
            if (h != st.hover) {
                st.hover = h;
                invalidate(hwnd);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            st.tracking = false;
            if (st.hover) {
                st.hover = 0;
                invalidate(hwnd);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            st.pressed = hitAt(kind, pt);
            if (kind == Panel::MenuBar && st.pressed) {
                int id = st.pressed;
                st.pressed = 0;
                onPanelClick(kind, id, hwnd, false);
                return 0;
            }
            if (kind == Panel::Splitter) {
                g.draggingSidebar = true;
                SetCapture(hwnd);
            } else if (kind == Panel::OutputHeader && !st.pressed && g.showOutput) {
                g.draggingOutput = true;
                SetCapture(hwnd);
            }
            invalidate(hwnd);
            return 0;
        }
        case WM_LBUTTONUP: {
            if (g.draggingSidebar || g.draggingOutput) {
                g.draggingSidebar = g.draggingOutput = false;
                ReleaseCapture();
                saveState();
                return 0;
            }
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int id = hitAt(kind, pt);
            int pressed = st.pressed;
            st.pressed = 0;
            invalidate(hwnd);
            if (id && id == pressed) onPanelClick(kind, id, hwnd, false);
            return 0;
        }
        case WM_MBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (int id = hitAt(kind, pt)) onPanelClick(kind, id, hwnd, true);
            return 0;
        }
        case WM_LBUTTONDBLCLK: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int id = hitAt(kind, pt);
            if (kind == Panel::Tabs && !id) newFile();
            else if (kind == Panel::OutputHeader && !id) onCommand(ID_VIEW_OUTPUT);
            else if (id) onPanelClick(kind, id, hwnd, false);
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT pt;
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                if (kind == Panel::Splitter) {
                    SetCursor(LoadCursor(nullptr, IDC_SIZEWE));
                    return TRUE;
                }
                if (kind == Panel::OutputHeader && g.showOutput && !hitAt(kind, pt)) {
                    SetCursor(LoadCursor(nullptr, IDC_SIZENS));
                    return TRUE;
                }
                if ((kind == Panel::Welcome || kind == Panel::Status) && hitAt(kind, pt)) {
                    SetCursor(LoadCursor(nullptr, IDC_HAND));
                    return TRUE;
                }
            }
            break;
        case WM_COMMAND:
            if (kind == Panel::FindBar && reinterpret_cast<HWND>(lp) == g.findEdit) {
                if (HIWORD(wp) == EN_CHANGE && !g.findGoto) {
                    // Incremental search from the start of the current match.
                    if (HWND e = ed()) {
                        CHARRANGE sel;
                        SendMessageW(e, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
                        if (!findBarText().empty()) findFrom(sel.cpMin, true);
                    }
                    updateFindCount();
                } else if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) {
                    invalidate(hwnd);
                }
            }
            return 0;
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, theme().chromeText);
            SetBkColor(hdc, theme().inputBg);
            return reinterpret_cast<LRESULT>(g.inputBrush);
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HWND createPanel(Panel kind) {
    HWND h = CreateWindowExW(0, L"EmberStudioPanel", nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0,
                             0, 0, 0, g.main, nullptr, g.inst, nullptr);
    SetWindowLongPtrW(h, GWLP_USERDATA, static_cast<LONG_PTR>(kind));
    return h;
}

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------

void place(HWND h, int x, int y, int w, int hgt, bool show) {
    if (!h) return;
    if (show) {
        SetWindowPos(h, nullptr, x, y, std::max(0, w), std::max(0, hgt), SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        ShowWindow(h, SW_HIDE);
    }
}

void layout() {
    if (!g.status) return;
    RECT rc;
    GetClientRect(g.main, &rc);
    int w = rc.right, h = rc.bottom;
    int y = 0;
    place(g.menubar, 0, y, w, menuBarH(), true);
    y += menuBarH();
    place(g.toolbar, 0, y, w, toolBarH(), true);
    y += toolBarH();
    int statusTop = h - statusH();
    place(g.status, 0, statusTop, w, statusH(), true);
    int bodyTop = y, bodyH = std::max(0, statusTop - bodyTop);

    int x0 = 0;
    if (g.showSidebar) {
        if (g.sidebarWidth <= 0) g.sidebarWidth = scale(250);
        g.sidebarWidth = std::clamp(g.sidebarWidth, scale(150), std::max(scale(150), w / 2));
        int sw = g.sidebarWidth;
        bool haveTree = !g.folder.empty();
        place(g.sidebar, 0, bodyTop, sw, haveTree ? sidebarHeaderH() : bodyH, true);
        place(g.tree, 0, bodyTop + sidebarHeaderH(), sw, bodyH - sidebarHeaderH(), haveTree);
        place(g.splitter, sw, bodyTop, splitterW(), bodyH, true);
        x0 = sw + splitterW();
    } else {
        place(g.sidebar, 0, 0, 0, 0, false);
        place(g.tree, 0, 0, 0, 0, false);
        place(g.splitter, 0, 0, 0, 0, false);
    }
    int mw = w - x0;

    int outTop;
    if (g.showOutput) {
        if (g.outputHeight <= 0) g.outputHeight = scale(200);
        int maxOut = std::max(scale(60), bodyH - tabsH() - outHeaderH() - scale(100));
        g.outputHeight = std::clamp(g.outputHeight, scale(60), maxOut);
        outTop = statusTop - g.outputHeight;
        place(g.output, x0, outTop, mw, g.outputHeight, true);
    } else {
        outTop = statusTop;
        place(g.output, 0, 0, 0, 0, false);
    }
    int headerTop = outTop - outHeaderH();
    place(g.outHeader, x0, headerTop, mw, outHeaderH(), true);

    bool haveDocs = !g.docs.empty();
    if (haveDocs) {
        place(g.welcome, 0, 0, 0, 0, false);
        place(g.tabs, x0, bodyTop, mw, tabsH(), true);
        int edTop = bodyTop + tabsH(), edH = std::max(0, headerTop - edTop);
        int gw = gutterWidth();
        place(g.gutter, x0, edTop, gw, edH, true);
        if (Doc* d = cur()) {
            SetWindowPos(d->edit, nullptr, x0 + gw, edTop, std::max(0, mw - gw), edH, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        if (IsWindowVisible(g.findBar)) {
            int fw = std::min(scale(440), mw - scale(40)), fh = scale(40);
            SetWindowPos(g.findBar, HWND_TOP, x0 + mw - fw - scale(24), edTop + scale(8), fw, fh, SWP_NOACTIVATE);
            RECT field{scale(8), scale(6), fw - (g.findGoto ? scale(40) : scale(196)), fh - scale(6)};
            int eh = scale(18);
            SetWindowPos(g.findEdit, nullptr, field.left + scale(8), (fh - eh) / 2, field.right - field.left - scale(14), eh,
                         SWP_NOZORDER);
        }
    } else {
        place(g.tabs, 0, 0, 0, 0, false);
        place(g.gutter, 0, 0, 0, 0, false);
        ShowWindow(g.findBar, SW_HIDE);
        place(g.welcome, x0, bodyTop, mw, std::max(0, headerTop - bodyTop), true);
    }
    invalidateChrome();
}

// ---------------------------------------------------------------------------
// Theme
// ---------------------------------------------------------------------------

void recreateBrushes() {
    for (HBRUSH* b : {&g.menuBrush, &g.dialogBrush, &g.inputBrush}) {
        if (*b) DeleteObject(*b);
    }
    g.menuBrush = CreateSolidBrush(theme().menuBg);
    g.dialogBrush = CreateSolidBrush(theme().menuBg);
    g.inputBrush = CreateSolidBrush(theme().inputBg);
}

void applyTheme() {
    setTheme(g.dark);
    recreateBrushes();
    for (int i = 0; i < GetMenuItemCount(g.menu); ++i) {
        MENUINFO mi{};
        mi.cbSize = sizeof mi;
        mi.fMask = MIM_BACKGROUND;
        mi.hbrBack = g.menuBrush;
        SetMenuInfo(GetSubMenu(g.menu, i), &mi);
    }
    applyWindowTheme(g.main, g.dark);
    for (auto& d : g.docs) styleEditor(d->edit);
    SendMessageW(g.output, EM_SETBKGNDCOLOR, 0, theme().outputBg);
    applyControlTheme(g.output, g.dark);
    replayOutput();
    styleTree();
    rehighlight();
    invalidateChrome();
    RedrawWindow(g.main, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME);
}

// Colors for the remaining classic dialogs.
INT_PTR dialogColor(UINT msg, WPARAM wp) {
    HDC hdc = reinterpret_cast<HDC>(wp);
    switch (msg) {
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            SetTextColor(hdc, theme().menuText);
            SetBkColor(hdc, theme().menuBg);
            return reinterpret_cast<INT_PTR>(g.dialogBrush);
        case WM_CTLCOLOREDIT:
            SetTextColor(hdc, theme().chromeText);
            SetBkColor(hdc, theme().inputBg);
            return reinterpret_cast<INT_PTR>(g.inputBrush);
    }
    return 0;
}

void themeDialog(HWND dlg) {
    applyWindowTheme(dlg, g.dark);
    for (HWND c = GetWindow(dlg, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        wchar_t cls[64];
        GetClassNameW(c, cls, 64);
        if (lstrcmpiW(cls, L"Button") == 0 || lstrcmpiW(cls, WC_LISTVIEWW) == 0) applyControlTheme(c, g.dark);
    }
}

// ---------------------------------------------------------------------------
// Dialogs
// ---------------------------------------------------------------------------

INT_PTR CALLBACK customProc(HWND dlg, UINT msg, WPARAM wp, LPARAM) {
    if (INT_PTR brush = dialogColor(msg, wp)) return brush;
    switch (msg) {
        case WM_INITDIALOG:
            themeDialog(dlg);
            SetDlgItemTextW(dlg, IDC_CUSTOM_CMD, g.lastCustomCommand.c_str());
            SendDlgItemMessageW(dlg, IDC_CUSTOM_CMD, EM_SETSEL, 0, -1);
            return TRUE;
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                wchar_t buf[4096];
                GetDlgItemTextW(dlg, IDC_CUSTOM_CMD, buf, 4096);
                g.lastCustomCommand = trim(buf);
                EndDialog(dlg, IDOK);
                return TRUE;
            }
            if (LOWORD(wp) == IDCANCEL) {
                EndDialog(dlg, IDCANCEL);
                return TRUE;
            }
            break;
    }
    return FALSE;
}

INT_PTR CALLBACK compilersProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    if (INT_PTR brush = dialogColor(msg, wp)) return brush;
    HWND list = GetDlgItem(dlg, IDC_COMPILER_LIST);
    auto selectedInstall = [&]() -> std::wstring {
        int i = ListView_GetNextItem(list, -1, LVNI_SELECTED);
        return i >= 0 && i < static_cast<int>(g.profiles.size()) ? g.profiles[i].install : L"";
    };
    switch (msg) {
        case WM_INITDIALOG: {
            themeDialog(dlg);
            ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
            ListView_SetBkColor(list, theme().menuBg);
            ListView_SetTextBkColor(list, theme().menuBg);
            ListView_SetTextColor(list, theme().menuText);
            if (HWND header = ListView_GetHeader(list)) applyControlTheme(header, g.dark);
            const wchar_t* cols[] = {L"Language", L"File types", L"Compiler", L"Status"};
            int widths[] = {150, 170, 150, 230};
            for (int c = 0; c < 4; ++c) {
                LVCOLUMNW col{};
                col.mask = LVCF_TEXT | LVCF_WIDTH;
                col.pszText = const_cast<wchar_t*>(cols[c]);
                col.cx = scale(widths[c]);
                ListView_InsertColumn(list, c, &col);
            }
            int found = 0;
            for (size_t i = 0; i < g.profiles.size(); ++i) {
                const Profile& p = g.profiles[i];
                std::wstring types;
                for (const auto& e : p.extensions) types += (types.empty() ? L"" : L" ") + e;
                for (const auto& f : p.files) types += (types.empty() ? L"" : L" ") + f;
                std::wstring where;
                bool ok = toolInstalled(p, &where);
                found += ok;
                std::wstring compiler = p.tool.empty() ? L"(none needed)" : fileName(p.tool);
                std::wstring statusText = p.tool.empty() ? L"Ready" : ok ? L"Installed: " + where : L"Not found";
                LVITEMW item{};
                item.mask = LVIF_TEXT;
                item.iItem = static_cast<int>(i);
                item.pszText = const_cast<wchar_t*>(p.name.c_str());
                ListView_InsertItem(list, &item);
                ListView_SetItemText(list, static_cast<int>(i), 1, const_cast<wchar_t*>(types.c_str()));
                ListView_SetItemText(list, static_cast<int>(i), 2, const_cast<wchar_t*>(compiler.c_str()));
                ListView_SetItemText(list, static_cast<int>(i), 3, const_cast<wchar_t*>(statusText.c_str()));
            }
            std::wstring title = L"Compilers \x2014 " + std::to_wstring(found) + L" of " + std::to_wstring(g.profiles.size()) +
                                 L" languages ready on this PC";
            SetWindowTextW(dlg, title.c_str());
            return TRUE;
        }
        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == IDC_COMPILER_LIST && nm->code == NM_DBLCLK) {
                std::wstring url = selectedInstall();
                if (!url.empty()) ShellExecuteW(dlg, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            break;
        }
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDC_GET_COMPILER: {
                    std::wstring url = selectedInstall();
                    if (url.empty()) MessageBoxW(dlg, L"Select a language first.", kAppName, MB_ICONINFORMATION);
                    else ShellExecuteW(dlg, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return TRUE;
                }
                case IDC_EDIT_SETTINGS:
                case IDOK:
                case IDCANCEL:
                    EndDialog(dlg, LOWORD(wp));
                    return TRUE;
            }
            break;
    }
    return FALSE;
}

INT_PTR CALLBACK aboutProc(HWND dlg, UINT msg, WPARAM wp, LPARAM) {
    if (INT_PTR brush = dialogColor(msg, wp)) return brush;
    if (msg == WM_INITDIALOG) {
        themeDialog(dlg);
        std::wstring text = std::wstring(kAppName) + L" " + kVersion +
                            L"\r\n\r\nEdit, compile and run code in any language.\r\n\r\n"
                            L"Ember Studio runs the compilers installed on your PC, as configured in "
                            L"Tools > Compiler Settings. Ember programs (.em) are compiled by the "
                            L"built-in Ember compiler.\r\n\r\n"
                            L"F5 compile and run   \x2022   F7 compile   \x2022   Ctrl+F2 stop";
        SetDlgItemTextW(dlg, IDC_ABOUT_TEXT, text.c_str());
        return TRUE;
    }
    if (msg == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
        EndDialog(dlg, 0);
        return TRUE;
    }
    return FALSE;
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

// The edit control that clipboard commands apply to.
HWND editTarget() {
    HWND f = GetFocus();
    if (f && (f == g.findEdit || f == g.output)) return f;
    return ed();
}

void showWelcomeOverEditor() {
    if (g.docs.empty()) return;
    if (Doc* d = cur()) ShowWindow(d->edit, SW_HIDE);
    ShowWindow(g.gutter, SW_HIDE);
    RECT r, o;
    GetWindowRect(g.tabs, &r);
    MapWindowPoints(nullptr, g.main, reinterpret_cast<POINT*>(&r), 2);
    GetWindowRect(g.outHeader, &o);
    MapWindowPoints(nullptr, g.main, reinterpret_cast<POINT*>(&o), 2);
    SetWindowPos(g.welcome, HWND_TOP, r.left, r.bottom, r.right - r.left, o.top - r.bottom, SWP_SHOWWINDOW);
}

void onCommand(int id) {
    switch (id) {
        case ID_FILE_NEW: newFile(); break;
        case ID_FILE_OPEN: openFileDialog(); break;
        case ID_FILE_OPENDIR: openFolderDialog(); break;
        case ID_FILE_SAVE:
            if (Doc* d = cur()) saveDoc(*d, false);
            break;
        case ID_FILE_SAVEAS:
            if (Doc* d = cur()) saveDoc(*d, true);
            break;
        case ID_FILE_CLOSETAB:
            if (cur()) closeDoc(g.active);
            break;
        case ID_FILE_NEXTTAB:
        case ID_FILE_PREVTAB:
            if (g.docs.size() > 1) {
                int n = static_cast<int>(g.docs.size());
                activate((g.active + (id == ID_FILE_NEXTTAB ? 1 : n - 1)) % n);
            }
            break;
        case ID_FILE_OPENFOLDER:
            if (Doc* d = cur(); d && !d->path.empty()) {
                std::wstring args = L"/select," + quoteArg(d->path);
                ShellExecuteW(g.main, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
            }
            break;
        case ID_FILE_EXIT: PostMessageW(g.main, WM_CLOSE, 0, 0); break;

        case ID_EDIT_UNDO:
            if (HWND t = editTarget()) SendMessageW(t, EM_UNDO, 0, 0);
            break;
        case ID_EDIT_REDO:
            if (ed()) SendMessageW(ed(), EM_REDO, 0, 0);
            break;
        case ID_EDIT_CUT:
            if (HWND t = editTarget()) SendMessageW(t, WM_CUT, 0, 0);
            break;
        case ID_EDIT_COPY:
            if (HWND t = editTarget()) SendMessageW(t, WM_COPY, 0, 0);
            break;
        case ID_EDIT_PASTE:
            if (HWND t = editTarget()) {
                if (t == g.findEdit) SendMessageW(t, WM_PASTE, 0, 0);
                else if (t != g.output) SendMessageW(t, EM_PASTESPECIAL, CF_UNICODETEXT, 0);  // plain text only
                scheduleHighlight(50);
            }
            break;
        case ID_EDIT_SELECTALL:
            if (HWND t = editTarget()) {
                if (t == g.findEdit) {
                    SendMessageW(t, EM_SETSEL, 0, -1);
                } else {
                    CHARRANGE all{0, -1};
                    SendMessageW(t, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&all));
                }
            }
            break;
        case ID_EDIT_FIND: showFindBar(false); break;
        case ID_EDIT_FINDNEXT:
        case ID_EDIT_FINDPREV:
            if (!IsWindowVisible(g.findBar) || g.findGoto || findBarText().empty()) showFindBar(false);
            else findStep(id == ID_EDIT_FINDNEXT);
            break;
        case ID_EDIT_GOTO: showFindBar(true); break;
        case ID_EDIT_COMMENT: toggleComment(); break;

        case ID_VIEW_EXPLORER:
            g.showSidebar = !g.showSidebar;
            layout();
            saveState();
            break;
        case ID_VIEW_OUTPUT:
            g.showOutput = !g.showOutput;
            layout();
            saveState();
            break;
        case ID_VIEW_THEME:
            g.dark = !g.dark;
            applyTheme();
            saveState();
            break;
        case ID_VIEW_ZOOMIN: setZoom(g.fontPt + 1); break;
        case ID_VIEW_ZOOMOUT: setZoom(g.fontPt - 1); break;
        case ID_VIEW_ZOOMRESET: setZoom(11); break;
        case ID_VIEW_WELCOME: showWelcomeOverEditor(); break;
        case ID_VIEW_LANGUAGE: {
            POINT pt;
            GetCursorPos(&pt);
            chooseLanguage(pt);
            break;
        }

        case ID_BUILD_COMPILE: compile(false); break;
        case ID_BUILD_RUN: compile(true); break;
        case ID_BUILD_RUNONLY: runWithoutCompiling(); break;
        case ID_BUILD_STOP:
            if (g.runner.running()) {
                g.runAfterCompile = false;
                g.stopped = true;
                g.runner.stop();
            }
            break;
        case ID_BUILD_CUSTOM: {
            if (g.runner.running()) break;
            Doc* d = cur();
            if (g.lastCustomCommand.empty()) g.lastCustomCommand = d && !d->path.empty() ? L"dir \"{dir}\"" : L"echo Hello";
            if (DialogBoxW(g.inst, MAKEINTRESOURCEW(IDD_CUSTOM), g.main, customProc) != IDOK) break;
            if (g.lastCustomCommand.empty()) break;
            if (d && docModified(*d) && !d->path.empty()) saveDoc(*d, false);
            std::wstring file = d ? d->path : L"";
            std::wstring dir = !file.empty() ? directoryOf(file) : !g.folder.empty() ? g.folder : directoryOf(g.studioPath);
            g.runAfterCompile = false;
            g.buildProfile.clear();
            g.buildPath = file;
            startCommand(L"Custom command", expandCommand(g.lastCustomCommand, file, g.studioPath), dir);
            break;
        }
        case ID_BUILD_CLEAROUT:
            clearOutput();
            if (!g.runner.running()) g.buildState = BuildState::Idle;
            invalidateChrome();
            break;

        case ID_TOOLS_COMPILERS:
            if (DialogBoxW(g.inst, MAKEINTRESOURCEW(IDD_COMPILERS), g.main, compilersProc) == IDC_EDIT_SETTINGS) {
                openFile(g.settingsPath);
            }
            break;
        case ID_TOOLS_SETTINGS: openFile(g.settingsPath); break;
        case ID_TOOLS_RELOAD:
            loadProfiles(true);
            showOutputPanel();
            rehighlight();
            break;
        case ID_TOOLS_RESET:
            if (MessageBoxW(g.main,
                            L"Replace your compiler settings with the defaults?\n\nAny languages you added or "
                            L"commands you changed will be lost.",
                            kAppName, MB_OKCANCEL | MB_ICONWARNING) == IDOK) {
                writeBytes(g.settingsPath, toUtf8(defaultIni()));
                int open = findDoc(g.settingsPath);
                if (open >= 0) {
                    std::string bytes;
                    readBytes(g.settingsPath, bytes);
                    setDocText(*g.docs[open], fromUtf8(bytes));
                }
                loadProfiles(true);
                rehighlight();
            }
            break;
        case ID_HELP_ABOUT: DialogBoxW(g.inst, MAKEINTRESOURCEW(IDD_ABOUT), g.main, aboutProc); break;
    }
}

// ---------------------------------------------------------------------------
// Editor behaviour
// ---------------------------------------------------------------------------

LRESULT CALLBACK editorSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    bool ctrl = GetKeyState(VK_CONTROL) & 0x8000;
    bool shift = GetKeyState(VK_SHIFT) & 0x8000;
    if (msg == WM_KEYDOWN && wp == VK_RETURN && !ctrl) {
        // Keep the indentation of the current line; indent after an opener.
        CHARRANGE sel;
        SendMessageW(hwnd, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
        LONG lineNo = static_cast<LONG>(SendMessageW(hwnd, EM_EXLINEFROMCHAR, 0, sel.cpMin));
        LONG start = static_cast<LONG>(SendMessageW(hwnd, EM_LINEINDEX, lineNo, 0));
        std::wstring text = editorText(hwnd);
        std::wstring indent;
        for (LONG i = start; i < sel.cpMin && i < static_cast<LONG>(text.size()) && (text[i] == L' ' || text[i] == L'\t');
             ++i) {
            indent += text[i];
        }
        LONG k = sel.cpMin - 1;
        while (k >= start && (text[k] == L' ' || text[k] == L'\t')) --k;
        if (k >= start && (text[k] == L'{' || text[k] == L':' || text[k] == L'(' || text[k] == L'[')) indent += L"    ";
        std::wstring insert = L"\r" + indent;
        SendMessageW(hwnd, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(insert.c_str()));
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_TAB && !ctrl) {
        CHARRANGE sel;
        SendMessageW(hwnd, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
        bool multiLine =
            SendMessageW(hwnd, EM_EXLINEFROMCHAR, 0, sel.cpMin) != SendMessageW(hwnd, EM_EXLINEFROMCHAR, 0, sel.cpMax);
        if (shift || multiLine) indentLines(shift);
        else SendMessageW(hwnd, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L"    "));
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE && IsWindowVisible(g.findBar)) {
        hideFindBar();
        return 0;
    }
    if (msg == WM_CHAR && (wp == L'\t' || wp == L'\r')) return 0;  // handled on WM_KEYDOWN
    if (msg == WM_MOUSEWHEEL && ctrl) {
        setZoom(g.fontPt + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1));
        return 0;
    }
    if (msg == WM_DROPFILES) return SendMessageW(g.main, msg, wp, lp);
    if (msg == WM_CONTEXTMENU) {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (pt.x == -1) GetCursorPos(&pt);
        bool busy = g.runner.running();
        HMENU m = CreatePopupMenu();
        AppendMenuW(m, MF_STRING, ID_EDIT_CUT, L"Cut\tCtrl+X");
        AppendMenuW(m, MF_STRING, ID_EDIT_COPY, L"Copy\tCtrl+C");
        AppendMenuW(m, MF_STRING, ID_EDIT_PASTE, L"Paste\tCtrl+V");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, ID_EDIT_SELECTALL, L"Select All\tCtrl+A");
        AppendMenuW(m, MF_STRING, ID_EDIT_COMMENT, L"Toggle Comment\tCtrl+/");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING | (busy ? MF_GRAYED : 0), ID_BUILD_RUN, L"Compile and Run\tF5");
        AppendMenuW(m, MF_STRING | (busy ? MF_GRAYED : 0), ID_BUILD_COMPILE, L"Compile\tF7");
        int id = popup(m, pt);
        freeMenuData(m);
        DestroyMenu(m);
        if (id) onCommand(id);
        return 0;
    }
    LRESULT r = DefSubclassProc(hwnd, msg, wp, lp);
    if (msg == WM_MOUSEWHEEL || msg == WM_VSCROLL || msg == WM_KEYDOWN || msg == WM_SIZE) {
        invalidate(g.gutter);
        if (Doc* d = cur(); d && d->edit == hwnd && SendMessageW(hwnd, EM_GETFIRSTVISIBLELINE, 0, 0) != d->lastHighlightLine) {
            scheduleHighlight(40);
        }
    }
    return r;
}

// ---------------------------------------------------------------------------
// Main window
// ---------------------------------------------------------------------------

bool confirmCloseAll() {
    for (size_t i = 0; i < g.docs.size(); ++i) {
        if (!docModified(*g.docs[i])) continue;
        activate(static_cast<int>(i));
        if (!confirmClose(*g.docs[i])) return false;
    }
    return true;
}

void welcomeOutput() {
    line(std::wstring(kAppName) + L" " + kVersion + L"  \x2014  edit, compile and run code in any language", Out::Info);
    line(L"Open a file (Ctrl+O, or drag it here), then press F5 to compile and run it, or F7 to just compile.", Out::Dim);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            layout();
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            mmi->ptMinTrackSize = POINT{scale(640), scale(420)};
            return 0;
        }
        case WM_ERASEBKGND: {
            RECT rc;
            GetClientRect(hwnd, &rc);
            fillRect(reinterpret_cast<HDC>(wp), rc, theme().chrome);
            return 1;
        }
        case WM_MEASUREITEM: {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            if (mis->CtlType == ODT_MENU) {
                onMeasureMenu(mis);
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (dis->CtlType == ODT_MENU) {
                onDrawMenu(dis);
                return TRUE;
            }
            break;
        }
        case WM_COMMAND:
            if (Doc* d = cur(); d && reinterpret_cast<HWND>(lp) == d->edit) {
                if (HIWORD(wp) == EN_CHANGE) {
                    updateTitle();
                    scheduleHighlight(150);
                    invalidate(g.tabs);
                    static int lastDigits = 0;
                    int digits = static_cast<int>(std::to_wstring(SendMessageW(d->edit, EM_GETLINECOUNT, 0, 0)).size());
                    if (digits != lastDigits) {
                        lastDigits = digits;
                        layout();
                    }
                    if (IsWindowVisible(g.findBar)) updateFindCount();
                } else if (HIWORD(wp) == EN_UPDATE || HIWORD(wp) == EN_VSCROLL) {
                    invalidate(g.gutter);
                    if (SendMessageW(d->edit, EM_GETFIRSTVISIBLELINE, 0, 0) != d->lastHighlightLine) scheduleHighlight(40);
                }
                return 0;
            }
            if (lp == 0) onCommand(LOWORD(wp));
            return 0;
        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (Doc* d = cur(); d && nm->hwndFrom == d->edit && nm->code == EN_SELCHANGE) {
                invalidate(g.status);
                invalidate(g.gutter);
            }
            if (nm->hwndFrom == g.tree) {
                if (nm->code == TVN_ITEMEXPANDINGW) {
                    auto* tv = reinterpret_cast<NMTREEVIEWW*>(lp);
                    if (tv->action == TVE_EXPAND) populateTree(tv->itemNew.hItem, static_cast<size_t>(tv->itemNew.lParam));
                } else if (nm->code == TVN_SELCHANGEDW) {
                    auto* tv = reinterpret_cast<NMTREEVIEWW*>(lp);
                    size_t i = static_cast<size_t>(tv->itemNew.lParam);
                    if (tv->action == TVC_BYMOUSE && i < g.treePaths.size() && !g.treeIsDir[i]) openFile(g.treePaths[i]);
                } else if (nm->code == TVN_KEYDOWN && reinterpret_cast<NMTVKEYDOWN*>(lp)->wVKey == VK_RETURN) {
                    HTREEITEM sel = TreeView_GetSelection(g.tree);
                    TVITEMW item{};
                    item.mask = TVIF_PARAM;
                    item.hItem = sel;
                    if (sel && TreeView_GetItem(g.tree, &item)) {
                        size_t i = static_cast<size_t>(item.lParam);
                        if (i < g.treePaths.size() && !g.treeIsDir[i]) openFile(g.treePaths[i]);
                    }
                }
            }
            return 0;
        }
        case WM_TIMER:
            if (wp == kHighlightTimer) rehighlight();
            if (wp == kSpinnerTimer) {
                ++g.spinner;
                invalidate(g.outHeader);
            }
            return 0;
        case WM_DROPFILES: {
            auto drop = reinterpret_cast<HDROP>(wp);
            UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
            for (UINT i = 0; i < n; ++i) {
                wchar_t path[MAX_PATH * 4];
                if (!DragQueryFileW(drop, i, path, MAX_PATH * 4)) continue;
                if (dirExists(path)) setFolder(path);
                else openFile(path);
            }
            DragFinish(drop);
            return 0;
        }
        case studio::WM_RUNNER_OUTPUT: {
            std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(lp));
            streamOutput(*text, false);
            return 0;
        }
        case studio::WM_RUNNER_DONE:
            onBuildFinished(static_cast<DWORD>(wp));
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) != WA_INACTIVE) {
                if (IsWindowVisible(g.findBar)) SetFocus(g.findEdit);
                else if (ed()) SetFocus(ed());
            }
            return 0;
        case WM_CLOSE:
            if (!confirmCloseAll()) return 0;
            if (g.runner.running()) g.runner.stop();
            saveState();
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HFONT makeFont(const wchar_t* face, int pt, int weight = FW_NORMAL) {
    LOGFONTW lf{};
    lf.lfHeight = -MulDiv(pt, g.dpi, 72);
    lf.lfWeight = weight;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
    return CreateFontIndirectW(&lf);
}

int CALLBACK fontFound(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM p) {
    *reinterpret_cast<bool*>(p) = true;
    return 0;
}

bool fontInstalled(const wchar_t* face) {
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
    bool found = false;
    HDC hdc = GetDC(nullptr);
    EnumFontFamiliesExW(hdc, &lf, fontFound, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, hdc);
    return found;
}

int runApp(int show, const std::vector<std::wstring>& files) {
    LoadLibraryW(L"Msftedit.dll");
    INITCOMMONCONTROLSEX icc{sizeof icc, ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES | ICC_TREEVIEW_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    startGraphics();
    initDarkModeSupport();

    HDC screen = GetDC(nullptr);
    g.dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(nullptr, screen);

    ensureSettingsFiles();
    loadState();
    setTheme(g.dark);
    recreateBrushes();

    g.uiFont = makeFont(L"Segoe UI", 9);
    g.uiBold = makeFont(L"Segoe UI", 9, FW_SEMIBOLD);
    g.uiSmall = makeFont(L"Segoe UI", 8);
    g.uiSmallBold = makeFont(L"Segoe UI", 8, FW_BOLD);
    g.titleFont = makeFont(L"Segoe UI Light", 26, FW_LIGHT);
    g.subtitleFont = makeFont(L"Segoe UI", 12);
    g.codeFace = fontInstalled(L"Cascadia Mono") ? L"Cascadia Mono" : L"Consolas";
    g.codeFont = makeFont(g.codeFace.c_str(), g.fontPt);
    g.appIconLarge = static_cast<HICON>(LoadImageW(g.inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, scale(64), scale(64), 0));
    g.appIconSmall = static_cast<HICON>(LoadImageW(g.inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, scale(16), scale(16), 0));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = g.inst;
    wc.hIcon = LoadIconW(g.inst, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = g.appIconSmall;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"EmberStudioMain";
    RegisterClassExW(&wc);
    WNDCLASSEXW pc{};
    pc.cbSize = sizeof pc;
    pc.style = CS_DBLCLKS;
    pc.lpfnWndProc = panelProc;
    pc.hInstance = g.inst;
    pc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    pc.lpszClassName = L"EmberStudioPanel";
    RegisterClassExW(&pc);
    registerGutterClass(g.inst);

    g.main = CreateWindowExW(WS_EX_ACCEPTFILES, wc.lpszClassName, kAppName, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, scale(1280), scale(820), nullptr, nullptr, g.inst, nullptr);
    applyWindowTheme(g.main, g.dark);

    g.menu = LoadMenuW(g.inst, MAKEINTRESOURCEW(IDR_MENU));
    for (int i = 0; i < GetMenuItemCount(g.menu); ++i) {
        wchar_t text[64];
        GetMenuStringW(g.menu, i, text, 64, MF_BYPOSITION);
        std::wstring t = text;
        t.erase(std::remove(t.begin(), t.end(), L'&'), t.end());
        g.menuTitles.push_back(t);
        ownerDrawMenu(GetSubMenu(g.menu, i));
    }

    g.menubar = createPanel(Panel::MenuBar);
    g.toolbar = createPanel(Panel::ToolBar);
    g.tabs = createPanel(Panel::Tabs);
    g.sidebar = createPanel(Panel::Sidebar);
    g.splitter = createPanel(Panel::Splitter);
    g.outHeader = createPanel(Panel::OutputHeader);
    g.status = createPanel(Panel::Status);
    g.welcome = createPanel(Panel::Welcome);
    g.findBar = createPanel(Panel::FindBar);
    ShowWindow(g.findBar, SW_HIDE);
    g.findEdit = CreateWindowExW(0, WC_EDITW, L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 0, 0, g.findBar, nullptr,
                                 g.inst, nullptr);
    SendMessageW(g.findEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g.uiFont), FALSE);
    SetWindowSubclass(g.findEdit, findEditSubclass, 3, 0);

    g.tree = CreateWindowExW(0, WC_TREEVIEWW, nullptr,
                             WS_CHILD | WS_CLIPSIBLINGS | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS |
                                 TVS_FULLROWSELECT | TVS_TRACKSELECT | TVS_NOHSCROLL,
                             0, 0, 0, 0, g.main, nullptr, g.inst, nullptr);
    TreeView_SetExtendedStyle(g.tree, TVS_EX_DOUBLEBUFFER | TVS_EX_FADEINOUTEXPANDOS,
                              TVS_EX_DOUBLEBUFFER | TVS_EX_FADEINOUTEXPANDOS);
    SendMessageW(g.tree, WM_SETFONT, reinterpret_cast<WPARAM>(g.uiFont), FALSE);
    TreeView_SetItemHeight(g.tree, scale(24));
    TreeView_SetIndent(g.tree, scale(14));
    SHFILEINFOW sfi{};
    auto sysImages = reinterpret_cast<HIMAGELIST>(SHGetFileInfoW(
        L"x.txt", FILE_ATTRIBUTE_NORMAL, &sfi, sizeof sfi, SHGFI_SYSICONINDEX | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES));
    if (sysImages) TreeView_SetImageList(g.tree, sysImages, TVSIL_NORMAL);
    styleTree();

    g.gutter = CreateWindowExW(0, kGutterClass, nullptr, WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0, g.main, nullptr, g.inst,
                               nullptr);
    SendMessageW(g.gutter, WM_SETFONT, reinterpret_cast<WPARAM>(g.codeFont), FALSE);

    g.output = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
                               WS_CHILD | WS_CLIPSIBLINGS | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_NOHIDESEL |
                                   ES_READONLY,
                               0, 0, 0, 0, g.main, nullptr, g.inst, nullptr);
    SendMessageW(g.output, EM_SETTARGETDEVICE, 0, 0);  // wrap long lines
    SendMessageW(g.output, EM_EXLIMITTEXT, 0, 0x7FFFFFFF);
    SendMessageW(g.output, EM_SETBKGNDCOLOR, 0, theme().outputBg);
    SendMessageW(g.output, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(scale(12), scale(8)));
    RevokeDragDrop(g.output);
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR;
    cf.yHeight = 9 * 20 + 10;
    cf.crTextColor = theme().outputText;
    lstrcpynW(cf.szFaceName, g.codeFace.c_str(), LF_FACESIZE);
    SendMessageW(g.output, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&cf));
    SendMessageW(g.output, EM_SETCHARFORMAT, SCF_DEFAULT, reinterpret_cast<LPARAM>(&cf));
    applyControlTheme(g.output, g.dark);
    SetWindowSubclass(g.output, outputSubclass, 2, 0);

    loadProfiles(false);
    if (!g.folder.empty()) rebuildTree();
    welcomeOutput();
    layout();
    updateTitle();

    if (g.havePlacement) {
        int cmd = static_cast<int>(g.placement.showCmd);
        g.placement.showCmd = SW_HIDE;
        SetWindowPlacement(g.main, &g.placement);
        ShowWindow(g.main, cmd == SW_SHOWMAXIMIZED ? SW_SHOWMAXIMIZED : show);
    } else {
        ShowWindow(g.main, show);
    }
    UpdateWindow(g.main);
    for (const auto& f : files) {
        if (dirExists(f)) setFolder(fullPath(f));
        else openFile(f);
    }

    HACCEL accel = LoadAcceleratorsW(g.inst, MAKEINTRESOURCEW(IDR_ACCEL));
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) {
        // Alt+letter and F10 open the custom menu bar.
        if (m.message == WM_SYSCHAR) {
            wchar_t c = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(m.wParam)));
            bool handled = false;
            for (size_t i = 0; i < g.menuTitles.size(); ++i) {
                if (static_cast<wchar_t>(std::towlower(g.menuTitles[i][0])) == c) {
                    openMenuBar(static_cast<int>(i));
                    handled = true;
                    break;
                }
            }
            if (handled) continue;
        }
        if (m.message == WM_SYSKEYDOWN && m.wParam == VK_F10) {
            openMenuBar(0);
            continue;
        }
        if (TranslateAcceleratorW(g.main, accel, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    stopGraphics();
    return static_cast<int>(m.wParam);
}

// ---------------------------------------------------------------------------
// --console-run <dir> <command>: run a program in its own console window,
// then wait for a key so its output stays visible.
// ---------------------------------------------------------------------------

// Exit codes of 0xC0000000 and above are Windows crash codes.
std::wstring describeExitCode(DWORD code) {
    if (code < 0xC0000000) return std::to_wstring(code);
    wchar_t hex[16];
    swprintf(hex, 16, L"0x%08X", static_cast<unsigned>(code));
    std::wstring meaning;
    switch (code) {
        case 0xC0000005: meaning = L"access violation: the program used an invalid memory address"; break;
        case 0xC00000FD: meaning = L"stack overflow, usually from unbounded recursion"; break;
        case 0xC0000094: meaning = L"integer division by zero"; break;
        case 0xC000013A: meaning = L"stopped with Ctrl+C"; break;
        case 0xC0000135: meaning = L"a DLL the program needs was not found"; break;
        case 0xC0000409: meaning = L"the program aborted (stack buffer overrun or failed check)"; break;
        default: meaning = L"the program crashed"; break;
    }
    return std::wstring(hex) + L" (" + meaning + L")";
}

int consoleRun(const std::wstring& dir, const std::wstring& command) {
    AllocConsole();
    SetConsoleTitleW((command + L" - " + kAppName).c_str());
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    auto write = [out](const std::wstring& s) {
        DWORD n;
        WriteConsoleW(out, s.c_str(), static_cast<DWORD>(s.size()), &n, nullptr);
    };

    wchar_t comspec[MAX_PATH] = L"cmd.exe";
    GetEnvironmentVariableW(L"ComSpec", comspec, MAX_PATH);
    std::wstring cmdline = quoteArg(comspec) + L" /d /s /c \"" + command + L"\"";
    std::vector<wchar_t> buf(cmdline.begin(), cmdline.end());
    buf.push_back(0);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    DWORD code = 1;
    if (CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.empty() ? nullptr : dir.c_str(), &si, &pi)) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        write(L"Could not start: " + command + L"\n");
    }
    write(L"\n----------------------------------------\nProcess exited with code " + describeExitCode(code) +
          L".\nPress any key to close this window...");
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    FlushConsoleInputBuffer(in);
    for (;;) {
        INPUT_RECORD rec;
        DWORD n = 0;
        if (!ReadConsoleInputW(in, &rec, 1, &n) || n == 0) break;
        if (rec.EventType == KEY_EVENT && rec.Event.KeyEvent.bKeyDown) break;
    }
    return static_cast<int>(code);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
    g.inst = inst;
    wchar_t self[MAX_PATH * 4];
    GetModuleFileNameW(nullptr, self, MAX_PATH * 4);
    g.studioPath = self;

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> args(argv, argv + argc);
    LocalFree(argv);

    if (args.size() >= 4 && args[1] == L"--console-run") return consoleRun(args[2], args[3]);
#ifdef EMBER_EMBEDDED
    if (args.size() >= 2 && args[1] == L"--emberc") {
        // The built-in Ember compiler, with the remaining arguments.
        std::vector<std::string> storage{"emberc"};
        for (size_t i = 2; i < args.size(); ++i) {
            int n = WideCharToMultiByte(CP_ACP, 0, args[i].c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string s(static_cast<size_t>(std::max(0, n - 1)), '\0');
            WideCharToMultiByte(CP_ACP, 0, args[i].c_str(), -1, s.data(), n, nullptr, nullptr);
            storage.push_back(s);
        }
        std::vector<char*> cargv;
        for (auto& s : storage) cargv.push_back(s.data());
        cargv.push_back(nullptr);
        int code = emberc_main(static_cast<int>(storage.size()), cargv.data());
        fflush(stdout);
        fflush(stderr);
        return code;
    }
#endif

    OleInitialize(nullptr);
    std::vector<std::wstring> files(args.begin() + static_cast<long>(std::min<size_t>(1, args.size())), args.end());
    int code = runApp(show, files);
    OleUninitialize();
    return code;
}

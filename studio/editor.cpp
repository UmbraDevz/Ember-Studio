#include "editor.hpp"

#include "theme.hpp"

#include <richedit.h>
#include <tom.h>

#include <algorithm>
#include <cwctype>
#include <unordered_set>

namespace studio {

namespace {

// {8CC497C0-A1DF-11CE-8098-00AA0047BE5D}
const GUID kIID_ITextDocument = {0x8CC497C0, 0xA1DF, 0x11CE, {0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D}};
constexpr long kTomSuspend = -9999995;
constexpr long kTomResume = -9999994;

bool isIdentStart(wchar_t c) { return std::iswalpha(c) || c == L'_'; }
bool isIdentChar(wchar_t c) { return std::iswalnum(c) || c == L'_'; }

bool matchAt(const std::wstring& text, size_t i, const std::wstring& marker, bool caseInsensitive) {
    if (marker.empty() || i + marker.size() > text.size()) return false;
    for (size_t k = 0; k < marker.size(); ++k) {
        wchar_t a = text[i + k], b = marker[k];
        if (caseInsensitive ? std::towlower(a) != std::towlower(b) : a != b) return false;
    }
    // A marker made of letters (e.g. "rem") must be a whole word.
    if (isIdentChar(marker.back()) && i + marker.size() < text.size() && isIdentChar(text[i + marker.size()])) {
        return false;
    }
    if (isIdentChar(marker.front()) && i > 0 && isIdentChar(text[i - 1])) return false;
    return true;
}

}  // namespace

std::vector<Token> tokenize(const std::wstring& text, const Profile* p) {
    std::vector<Token> tokens;
    if (!p) return tokens;
    bool ci = p->caseInsensitive;
    std::unordered_set<std::wstring> keywords, types;
    for (const auto& k : p->keywords) keywords.insert(ci ? lower(k) : k);
    for (const auto& t : p->types) types.insert(ci ? lower(t) : t);

    const size_t n = text.size();
    bool lineStart = true;  // only whitespace so far on this line
    size_t i = 0;
    while (i < n) {
        wchar_t c = text[i];
        if (c == L'\r' || c == L'\n') {
            lineStart = true;
            ++i;
            continue;
        }
        if (c == L' ' || c == L'\t') {
            ++i;
            continue;
        }
        size_t start = i;
        auto add = [&](TokenKind kind) {
            tokens.push_back({static_cast<int>(start), static_cast<int>(i - start), kind});
        };
        auto toLineEnd = [&]() {
            while (i < n && text[i] != L'\r' && text[i] != L'\n') ++i;
        };

        if (lineStart && !p->preprocessor.empty() && matchAt(text, i, p->preprocessor, ci)) {
            toLineEnd();
            add(TokenKind::Preprocessor);
        } else if (!p->blockStart.empty() && matchAt(text, i, p->blockStart, ci)) {
            size_t end = text.find(p->blockEnd, i + p->blockStart.size());
            i = end == std::wstring::npos ? n : end + p->blockEnd.size();
            add(TokenKind::Comment);
        } else if (!p->lineComment.empty() && matchAt(text, i, p->lineComment, ci)) {
            toLineEnd();
            add(TokenKind::Comment);
        } else if (p->quotes.find(c) != std::wstring::npos) {
            ++i;
            while (i < n && text[i] != c && text[i] != L'\r' && text[i] != L'\n') {
                if (text[i] == L'\\' && i + 1 < n && text[i + 1] != L'\r') ++i;
                ++i;
            }
            if (i < n && text[i] == c) ++i;
            add(TokenKind::String);
        } else if (std::iswdigit(c)) {
            while (i < n && (isIdentChar(text[i]) || text[i] == L'.')) ++i;
            add(TokenKind::Number);
        } else if (isIdentStart(c)) {
            while (i < n && isIdentChar(text[i])) ++i;
            std::wstring word = text.substr(start, i - start);
            if (ci) word = lower(word);
            if (keywords.count(word)) add(TokenKind::Keyword);
            else if (types.count(word)) add(TokenKind::Type);
        } else {
            ++i;
        }
        lineStart = false;
    }
    return tokens;
}

std::wstring editorText(HWND edit) {
    GETTEXTLENGTHEX len{GTL_NUMCHARS | GTL_PRECISE, 1200};
    LRESULT n = SendMessageW(edit, EM_GETTEXTLENGTHEX, reinterpret_cast<WPARAM>(&len), 0);
    std::wstring text(static_cast<size_t>(n) + 1, L'\0');
    GETTEXTEX get{};
    get.cb = static_cast<DWORD>(text.size() * sizeof(wchar_t));
    get.flags = GT_DEFAULT;
    get.codepage = 1200;
    LRESULT got = SendMessageW(edit, EM_GETTEXTEX, reinterpret_cast<WPARAM>(&get), reinterpret_cast<LPARAM>(text.data()));
    text.resize(static_cast<size_t>(got));
    return text;
}

static void setFormat(HWND edit, LONG a, LONG b, COLORREF color, DWORD effects) {
    CHARRANGE cr{a, b};
    SendMessageW(edit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&cr));
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_COLOR | CFM_BOLD | CFM_ITALIC;
    cf.crTextColor = color;
    cf.dwEffects = effects;
    SendMessageW(edit, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
}

void highlightVisible(HWND edit, const Profile* profile) {
    const Theme& th = theme();
    COLORREF normalColor = th.editorText;
    DWORD kwBold = th.dark ? 0 : CFE_BOLD;
    std::wstring text = editorText(edit);
    std::vector<Token> tokens = tokenize(text, profile);

    // The visible range, with a margin so short scrolls look right at once.
    RECT rc;
    GetClientRect(edit, &rc);
    LONG firstLine = static_cast<LONG>(SendMessageW(edit, EM_GETFIRSTVISIBLELINE, 0, 0));
    LONG from = static_cast<LONG>(SendMessageW(edit, EM_LINEINDEX, std::max<LONG>(0, firstLine - 20), 0));
    POINTL corner{rc.right, rc.bottom};
    LONG lastChar = static_cast<LONG>(SendMessageW(edit, EM_CHARFROMPOS, 0, reinterpret_cast<LPARAM>(&corner)));
    LONG lastLine = static_cast<LONG>(SendMessageW(edit, EM_EXLINEFROMCHAR, 0, lastChar)) + 40;
    LONG lineCount = static_cast<LONG>(SendMessageW(edit, EM_GETLINECOUNT, 0, 0));
    LONG to = lastLine >= lineCount ? static_cast<LONG>(text.size())
                                    : static_cast<LONG>(SendMessageW(edit, EM_LINEINDEX, lastLine, 0));
    if (to <= from) return;

    // Keep formatting out of the undo history (TOM, Windows 8 and later).
    ITextDocument* doc = nullptr;
    IUnknown* unk = nullptr;
    if (SendMessageW(edit, EM_GETOLEINTERFACE, 0, reinterpret_cast<LPARAM>(&unk)) && unk) {
        unk->QueryInterface(kIID_ITextDocument, reinterpret_cast<void**>(&doc));
        unk->Release();
    }
    if (doc) doc->Undo(kTomSuspend, nullptr);

    CHARRANGE sel;
    SendMessageW(edit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    POINT scroll;
    SendMessageW(edit, EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&scroll));
    BOOL modified = static_cast<BOOL>(SendMessageW(edit, EM_GETMODIFY, 0, 0));
    LRESULT mask = SendMessageW(edit, EM_SETEVENTMASK, 0, 0);
    SendMessageW(edit, WM_SETREDRAW, FALSE, 0);

    setFormat(edit, from, to, normalColor, 0);
    for (const Token& t : tokens) {
        LONG a = t.start, b = t.start + t.length;
        if (b <= from || a >= to) continue;
        a = std::max(a, from);
        b = std::min(b, to);
        switch (t.kind) {
            case TokenKind::Keyword: setFormat(edit, a, b, th.keyword, kwBold); break;
            case TokenKind::Type: setFormat(edit, a, b, th.type, 0); break;
            case TokenKind::String: setFormat(edit, a, b, th.string, 0); break;
            case TokenKind::Comment: setFormat(edit, a, b, th.comment, CFE_ITALIC); break;
            case TokenKind::Number: setFormat(edit, a, b, th.number, 0); break;
            case TokenKind::Preprocessor: setFormat(edit, a, b, th.preprocessor, 0); break;
            case TokenKind::Normal: break;
        }
    }

    SendMessageW(edit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&sel));
    SendMessageW(edit, EM_SETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&scroll));
    SendMessageW(edit, EM_SETMODIFY, modified, 0);
    SendMessageW(edit, WM_SETREDRAW, TRUE, 0);
    SendMessageW(edit, EM_SETEVENTMASK, 0, mask);
    InvalidateRect(edit, nullptr, FALSE);

    if (doc) {
        doc->Undo(kTomResume, nullptr);
        doc->Release();
    }
}

static LRESULT CALLBACK gutterProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg != WM_PAINT) return DefWindowProcW(hwnd, msg, wp, lp);

    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    const Theme& th = theme();
    fillRect(mem, rc, th.gutterBg);

    HWND edit = reinterpret_cast<HWND>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (edit) {
        HFONT font = reinterpret_cast<HFONT>(SendMessageW(hwnd, WM_GETFONT, 0, 0));
        HGDIOBJ oldFont = font ? SelectObject(mem, font) : nullptr;
        SetBkMode(mem, TRANSPARENT);
        SetTextColor(mem, RGB(140, 140, 140));
        TEXTMETRICW tm;
        GetTextMetricsW(mem, &tm);

        LONG lines = static_cast<LONG>(SendMessageW(edit, EM_GETLINECOUNT, 0, 0));
        CHARRANGE sel;
        SendMessageW(edit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
        LONG caretLine = static_cast<LONG>(SendMessageW(edit, EM_EXLINEFROMCHAR, 0, sel.cpMax));
        // Editor and gutter share the same top edge.
        POINT origin{0, 0};
        MapWindowPoints(edit, hwnd, &origin, 1);
        for (LONG line = static_cast<LONG>(SendMessageW(edit, EM_GETFIRSTVISIBLELINE, 0, 0)); line < lines; ++line) {
            LONG idx = static_cast<LONG>(SendMessageW(edit, EM_LINEINDEX, line, 0));
            POINTL pt{};
            SendMessageW(edit, EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&pt), idx);
            int y = pt.y + origin.y;
            if (y > rc.bottom) break;
            std::wstring num = std::to_wstring(line + 1);
            RECT r{0, y, rc.right - tm.tmAveCharWidth * 2, y + tm.tmHeight};
            if (line == caretLine) {
                RECT band{0, y, rc.right, y + tm.tmHeight};
                fillRect(mem, band, th.currentLine);
                RECT mark{0, y, std::max<LONG>(2, tm.tmAveCharWidth / 3), y + tm.tmHeight};
                fillRect(mem, mark, th.accent);
            }
            SetTextColor(mem, line == caretLine ? th.gutterActive : th.gutterText);
            DrawTextW(mem, num.c_str(), -1, &r, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
        }
        if (oldFont) SelectObject(mem, oldFont);
    }

    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
    return 0;
}

void registerGutterClass(HINSTANCE inst) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        if (m == WM_SETFONT) {
            SetPropW(h, L"font", reinterpret_cast<HANDLE>(w));
            if (LOWORD(l)) InvalidateRect(h, nullptr, TRUE);
            return 0;
        }
        if (m == WM_GETFONT) return reinterpret_cast<LRESULT>(GetPropW(h, L"font"));
        if (m == WM_DESTROY) RemovePropW(h, L"font");
        return gutterProc(h, m, w, l);
    };
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = kGutterClass;
    RegisterClassW(&wc);
}

}  // namespace studio

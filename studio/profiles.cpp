#include "profiles.hpp"

#include <windows.h>

#include <cwctype>
#include <sstream>

namespace studio {

std::wstring lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

std::wstring trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::iswspace(s[a])) ++a;
    while (b > a && std::iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

static size_t lastSlash(const std::wstring& path) { return path.find_last_of(L"\\/"); }

std::wstring fileName(const std::wstring& path) {
    size_t s = lastSlash(path);
    return s == std::wstring::npos ? path : path.substr(s + 1);
}

std::wstring directoryOf(const std::wstring& path) {
    size_t s = lastSlash(path);
    return s == std::wstring::npos ? L"." : path.substr(0, s);
}

std::wstring extensionOf(const std::wstring& path) {
    std::wstring name = fileName(path);
    size_t dot = name.find_last_of(L'.');
    return dot == std::wstring::npos || dot == 0 ? L"" : lower(name.substr(dot));
}

std::wstring stemOf(const std::wstring& path) {
    std::wstring name = fileName(path);
    size_t dot = name.find_last_of(L'.');
    return dot == std::wstring::npos || dot == 0 ? name : name.substr(0, dot);
}

static std::vector<std::wstring> words(const std::wstring& s) {
    std::wistringstream in(s);
    std::vector<std::wstring> out;
    std::wstring w;
    while (in >> w) out.push_back(w);
    return out;
}

std::vector<Profile> parseProfiles(const std::wstring& text, std::wstring* warnings) {
    std::vector<Profile> out;
    std::wistringstream in(text);
    std::wstring line;
    int lineNo = 0;
    auto warn = [&](const std::wstring& msg) {
        if (warnings) *warnings += L"compilers.ini line " + std::to_wstring(lineNo) + L": " + msg + L"\n";
    };
    while (std::getline(in, line)) {
        ++lineNo;
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        std::wstring t = trim(line);
        if (t.empty() || t[0] == L';' || t[0] == L'#') continue;
        if (t.front() == L'[') {
            if (t.back() != L']') {
                warn(L"missing ']' in section name");
                continue;
            }
            Profile p;
            p.name = trim(t.substr(1, t.size() - 2));
            out.push_back(std::move(p));
            continue;
        }
        size_t eq = t.find(L'=');
        if (eq == std::wstring::npos) {
            warn(L"expected 'key = value'");
            continue;
        }
        if (out.empty()) {
            warn(L"setting outside of a [section]");
            continue;
        }
        Profile& p = out.back();
        std::wstring key = lower(trim(t.substr(0, eq)));
        std::wstring value = trim(t.substr(eq + 1));
        if (key == L"extensions") {
            for (auto& w : words(value)) p.extensions.push_back(lower(w[0] == L'.' ? w : L"." + w));
        } else if (key == L"files") {
            for (auto& w : words(value)) p.files.push_back(lower(w));
        } else if (key == L"compile") {
            p.compile = value;
        } else if (key == L"run") {
            p.run = value;
        } else if (key == L"tool") {
            p.tool = value;
        } else if (key == L"install") {
            p.install = value;
        } else if (key == L"keywords") {
            for (auto& w : words(value)) p.keywords.push_back(w);
        } else if (key == L"types") {
            for (auto& w : words(value)) p.types.push_back(w);
        } else if (key == L"comment") {
            p.lineComment = value;
        } else if (key == L"block") {
            auto parts = words(value);
            if (parts.size() == 2) {
                p.blockStart = parts[0];
                p.blockEnd = parts[1];
            } else {
                warn(L"'block' needs a start and an end marker, e.g. /* */");
            }
        } else if (key == L"quotes") {
            p.quotes = value;
        } else if (key == L"preprocessor") {
            p.preprocessor = value;
        } else if (key == L"case") {
            p.caseInsensitive = lower(value) == L"insensitive";
        } else {
            warn(L"unknown setting '" + key + L"'");
        }
    }
    return out;
}

const Profile* findProfile(const std::vector<Profile>& profiles, const std::wstring& path) {
    std::wstring name = lower(fileName(path));
    for (const auto& p : profiles) {
        for (const auto& f : p.files) {
            if (f == name) return &p;
        }
    }
    std::wstring ext = extensionOf(path);
    if (ext.empty()) return nullptr;
    for (const auto& p : profiles) {
        for (const auto& e : p.extensions) {
            if (e == ext) return &p;
        }
    }
    return nullptr;
}

std::wstring expandCommand(const std::wstring& command, const std::wstring& file, const std::wstring& studio) {
    std::wstring dir = directoryOf(file);
    std::wstring name = stemOf(file);
    std::wstring ext = file.empty() ? L"" : file.substr(file.size() - extensionOf(file).size());
    std::wstring out;
    for (size_t i = 0; i < command.size();) {
        if (command[i] == L'{') {
            size_t close = command.find(L'}', i);
            if (close != std::wstring::npos) {
                std::wstring key = lower(command.substr(i + 1, close - i - 1));
                const std::wstring* repl = nullptr;
                std::wstring exe = dir + L"\\" + name + L".exe";
                if (key == L"file") repl = &file;
                else if (key == L"dir") repl = &dir;
                else if (key == L"name") repl = &name;
                else if (key == L"ext") repl = &ext;
                else if (key == L"exe") repl = &exe;
                else if (key == L"studio") repl = &studio;
                if (repl) {
                    out += *repl;
                    i = close + 1;
                    continue;
                }
            }
        }
        out += command[i++];
    }
    return out;
}

bool toolInstalled(const Profile& p, std::wstring* where) {
    if (p.tool.empty()) return true;
    wchar_t expanded[MAX_PATH * 2];
    DWORD n = ExpandEnvironmentStringsW(p.tool.c_str(), expanded, MAX_PATH * 2);
    std::wstring tool = n > 0 && n <= MAX_PATH * 2 ? expanded : p.tool;
    if (tool.find_first_of(L"\\/") != std::wstring::npos) {
        DWORD attr = GetFileAttributesW(tool.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) return false;
        if (where) *where = tool;
        return true;
    }
    for (const wchar_t* ext : {L".exe", L".cmd", L".bat", L".com"}) {
        wchar_t found[MAX_PATH];
        if (SearchPathW(nullptr, tool.c_str(), ext, MAX_PATH, found, nullptr) > 0) {
            if (where) *where = found;
            return true;
        }
    }
    return false;
}

}  // namespace studio

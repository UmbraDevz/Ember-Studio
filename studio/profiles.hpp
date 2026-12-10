// Language profiles: how to compile, run and highlight each kind of file.
#pragma once

#include <string>
#include <vector>

namespace studio {

struct Profile {
    std::wstring name;
    std::vector<std::wstring> extensions;  // lowercase, with the dot
    std::vector<std::wstring> files;       // exact file names, lowercase
    std::wstring compile;                  // command template (may be empty)
    std::wstring run;                      // command template (may be empty)
    std::wstring tool;                     // program that must be installed
    std::wstring install;                  // where to get it
    std::vector<std::wstring> keywords;
    std::vector<std::wstring> types;
    std::wstring lineComment;
    std::wstring blockStart, blockEnd;
    std::wstring quotes = L"\"'";
    std::wstring preprocessor;             // e.g. "#": whole line highlighted
    bool caseInsensitive = false;
};

// Parses compilers.ini. Problems are appended to *warnings (one per line).
std::vector<Profile> parseProfiles(const std::wstring& text, std::wstring* warnings);

// The profile responsible for `path`, or nullptr.
const Profile* findProfile(const std::vector<Profile>& profiles, const std::wstring& path);

// Fills in {file}, {dir}, {name}, {ext}, {exe} and {studio}.
std::wstring expandCommand(const std::wstring& command, const std::wstring& file, const std::wstring& studio);

// Whether the profile's tool is installed; on success *where receives its path.
// A profile without a tool counts as installed.
bool toolInstalled(const Profile& p, std::wstring* where);

// Small string helpers shared by the app.
std::wstring lower(std::wstring s);
std::wstring trim(const std::wstring& s);
std::wstring fileName(const std::wstring& path);
std::wstring directoryOf(const std::wstring& path);
std::wstring extensionOf(const std::wstring& path);  // lowercase, with the dot
std::wstring stemOf(const std::wstring& path);

}  // namespace studio

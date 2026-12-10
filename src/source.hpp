// Source files, locations and diagnostic reporting.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ember {

struct SourceLoc {
    int line = 0;  // 1-based; 0 means "no location"
    int col = 0;   // 1-based byte column
};

class SourceFile {
public:
    SourceFile(std::string path, std::string text);

    const std::string& path() const { return path_; }
    const std::string& text() const { return text_; }
    std::string_view lineText(int line) const;

private:
    std::string path_;
    std::string text_;
    std::vector<size_t> lineStarts_;
};

enum class Severity { Error, Warning, Note };

// Prints GCC/Clang-style diagnostics with the offending source line and a caret.
class Diagnostics {
public:
    explicit Diagnostics(const SourceFile& src);

    void error(SourceLoc loc, const std::string& msg) { report(Severity::Error, loc, msg); }
    void warning(SourceLoc loc, const std::string& msg) { report(Severity::Warning, loc, msg); }
    void note(SourceLoc loc, const std::string& msg) { report(Severity::Note, loc, msg); }

    int errorCount() const { return errors_; }
    int warningCount() const { return warnings_; }
    bool hasErrors() const { return errors_ > 0; }

    void setWarningsEnabled(bool on) { warningsEnabled_ = on; }
    void setWarningsAsErrors(bool on) { warningsAsErrors_ = on; }
    void setColor(bool on) { color_ = on; }

private:
    void report(Severity sev, SourceLoc loc, const std::string& msg);

    const SourceFile& src_;
    int errors_ = 0;
    int warnings_ = 0;
    bool color_ = false;
    bool warningsEnabled_ = true;
    bool warningsAsErrors_ = false;
    bool suppressNotes_ = false;  // notes attached to a suppressed warning
};

}  // namespace ember

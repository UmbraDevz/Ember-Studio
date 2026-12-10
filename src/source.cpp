#include "source.hpp"

#include <iostream>

namespace ember {

SourceFile::SourceFile(std::string path, std::string text)
    : path_(std::move(path)), text_(std::move(text)) {
    lineStarts_.push_back(0);
    for (size_t i = 0; i < text_.size(); ++i) {
        if (text_[i] == '\n') lineStarts_.push_back(i + 1);
    }
}

std::string_view SourceFile::lineText(int line) const {
    if (line < 1 || line > static_cast<int>(lineStarts_.size())) return {};
    size_t start = lineStarts_[line - 1];
    size_t end = text_.find('\n', start);
    if (end == std::string::npos) end = text_.size();
    if (end > start && text_[end - 1] == '\r') --end;
    return std::string_view(text_).substr(start, end - start);
}

Diagnostics::Diagnostics(const SourceFile& src) : src_(src) {}

void Diagnostics::report(Severity sev, SourceLoc loc, const std::string& msg) {
    if (sev == Severity::Warning && warningsAsErrors_) sev = Severity::Error;
    if (sev == Severity::Warning && !warningsEnabled_) {
        suppressNotes_ = true;
        return;
    }
    if (sev == Severity::Note && suppressNotes_) return;
    if (sev != Severity::Note) suppressNotes_ = false;

    const char* bold = color_ ? "\033[1m" : "";
    const char* reset = color_ ? "\033[0m" : "";
    const char* color = "";
    const char* label = "";
    switch (sev) {
        case Severity::Error:
            color = color_ ? "\033[1;31m" : "";
            label = "error";
            ++errors_;
            break;
        case Severity::Warning:
            color = color_ ? "\033[1;35m" : "";
            label = "warning";
            ++warnings_;
            break;
        case Severity::Note:
            color = color_ ? "\033[1;36m" : "";
            label = "note";
            break;
    }

    std::cerr << bold << src_.path();
    if (loc.line > 0) std::cerr << ":" << loc.line << ":" << loc.col;
    std::cerr << ": " << reset << color << label << ": " << reset << bold << msg << reset << "\n";

    if (loc.line <= 0) return;
    std::string_view text = src_.lineText(loc.line);
    std::string num = std::to_string(loc.line);
    std::string gutter(num.size() < 4 ? 4 - num.size() : 0, ' ');
    std::cerr << " " << gutter << num << " | " << text << "\n";
    std::cerr << " " << std::string(gutter.size() + num.size(), ' ') << " | ";
    // Reproduce tabs so the caret lines up with the source text.
    for (int i = 0; i + 1 < loc.col && i < static_cast<int>(text.size()); ++i) {
        std::cerr << (text[i] == '\t' ? '\t' : ' ');
    }
    std::cerr << color << "^" << reset << "\n";
}

}  // namespace ember

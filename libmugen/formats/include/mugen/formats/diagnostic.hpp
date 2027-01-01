// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <string>

#include <mugen/formats/text.hpp>

namespace om {

// A problem found in a character's files, where it is: for openmugen --check and for editors.
struct Diagnostic {
    enum class Severity { Warning, Error };

    std::filesystem::path file;
    Place place;  // line and column from 1; 0 when the problem is the whole file's
    Severity severity = Severity::Warning;
    std::string message;
};

// As compilers write them: file:line:column: warning: message.
inline std::string formatDiagnostic(const Diagnostic& d) {
    std::string out = d.file.generic_string();
    if (d.place.line > 0) out += ":" + std::to_string(d.place.line) + ":" + std::to_string(d.place.column);
    out += d.severity == Diagnostic::Severity::Error ? ": error: " : ": warning: ";
    return out + d.message;
}

}

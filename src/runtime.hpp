// Target selection and the assembly-language runtime library.
#pragma once

#include <string>

namespace ember {

enum class Target {
    Linux,    // x86-64 System V ABI, ELF, glibc
    Windows,  // x86-64 Microsoft ABI, PE/COFF, MinGW-w64 C runtime
};

constexpr Target hostTarget() {
#ifdef _WIN32
    return Target::Windows;
#else
    return Target::Linux;
#endif
}

// Runtime support routines for the given target, as GNU assembler source.
std::string runtimeAssembly(Target target);

}  // namespace ember

// AST-level optimizations run after semantic analysis:
//   * constant folding of integer, boolean and string expressions
//   * algebraic simplification (x + 0, x * 1, true && x, ...)
//   * dead-branch elimination for constant `if` / `while` conditions
//   * removal of statements after return / break / continue
#pragma once

#include "ast.hpp"

namespace ember {

void optimizeProgram(Program& prog);

}  // namespace ember

#pragma once

#include "basin/common.h"

#include "basin/frontend/ir.h"


Result generate_ir(Compilation* compilation, AST* ast, IRProgram* program);

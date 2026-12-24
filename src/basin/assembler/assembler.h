/*
    Input:
        Text
        Path
    
    Output:
        Sections
        Relocations
        Symbols
*/

#pragma once

#include "basin/common.h"

typedef struct Driver Driver;
typedef struct AST AST;

typedef enum {
    OPERAND_REGISTER = 0x0,
    OPERAND_LABEL    = 0x1,
} OperandForm;


typedef struct {
    OperandForm form;
    string label;
    int regnum;
    int reg_base;
    int64_t immediate;
    int reg_index;
} Operand;

typedef struct {
    cstring mnemonic;
    // u8      sub_opcode;
    u8      operands_len;
    // int     parseHead;
    Operand operands[4];
} Instruction;


Result parse_assembly_import(Compilation* compilation, Import* import);

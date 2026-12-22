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

#define ADDRESSING_MASK_PRI(X)    ((X) & 0xF)
#define ADDRESSING_MASK_SEC(X)    (((X) >> 4) & 0xF)
#define ADDRESSING_ENUM(PRI, SEC) (((SEC) << 4) | (PRI))
typedef enum {
    // You can use ABS16/32/64 if register REG1 is 0.
    // It's rare to access absolute addresses so it seems reasonable.
    // Leaves room for more addessing modes.
    ADDRESSING_ABS16          = 0x00,
    ADDRESSING_ABS32          = 0x01,
    ADDRESSING_ABS64          = 0x02,
    ADDRESSING_PC_DISP8       = 0x03,
    ADDRESSING_PC_DISP16      = 0x04,
    ADDRESSING_PC_DISP32      = 0x05,
    ADDRESSING_REG1_DISP8     = 0x06,
    ADDRESSING_REG1_DISP16    = 0x16,
    ADDRESSING_REG1_DISP32    = 0x26,
    ADDRESSING_REG1_DISP64    = 0x36,
    ADDRESSING_REG1_PC_DISP8  = 0x46,
    ADDRESSING_REG1_PC_DISP16 = 0x56,
    ADDRESSING_REG1_PC_DISP32 = 0x66,
    ADDRESSING_REG2_DISP8     = 0x07,
    ADDRESSING_REG2_DISP16    = 0x17,
    ADDRESSING_REG2_DISP32    = 0x27,
    ADDRESSING_REG2_DISP64    = 0x37,
} AddressingForm;


typedef struct {
    string label;
    int regnum;
    int reg_base;
    int64_t immediate;
    AddressingForm form;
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

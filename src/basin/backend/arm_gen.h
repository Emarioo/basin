#pragma once

#include "basin/backend/codegen.h"


typedef struct ARMBuilder {
    
    MachineFunction* function;
    int pointer_size;

    // int FRAME_SIZE = 8; // @TODO: Should be 16 bytes on aarch64
    // int REGISTER_SIZE = 4; // @TODO: 8 bytes on aarch64
} ARMBuilder;


static inline int arm_get_pc(ARMBuilder* builder) {
    return builder->function->code_len;
}

void arm_emit1(ARMBuilder* builder, u8 value);
void arm_emit2(ARMBuilder* builder, u16 value);
void arm_emit4(ARMBuilder* builder, u32 value);
void arm_emit8(ARMBuilder* builder, u64 value);

void arm_emit_add(ARMBuilder* builder, int rd, int rn, int rm);
void arm_emit_add_imm(ARMBuilder* builder, int rd, int rn, int imm, int cond);
void arm_emit_sub(ARMBuilder* builder, int rd, int rn, int rm);
void arm_emit_sub_imm(ARMBuilder* builder, int rd, int rn, int imm);
void arm_emit_mul(ARMBuilder* builder, int rd, int rn, int rm);
// void arm_emit_smull(ARMBuilder* builder, int rdlo, int rdhi, int rn, int rm);
// void arm_emit_umull(ARMBuilder* builder, int rdlo, int rdhi, int rn, int rm);
void arm_emit_sdiv(ARMBuilder* builder, int rd, int rn, int rm);
void arm_emit_udiv(ARMBuilder* builder, int rd, int rn, int rm);
void arm_emit_and(ARMBuilder* builder, int rd, int rn, int rm, int cond);
void arm_emit_and_imm(ARMBuilder* builder, int rd, int rn, int imm, int cond);
void arm_emit_orr(ARMBuilder* builder, int rd, int rn, int rm, bool set_flags);
void arm_emit_eor(ARMBuilder* builder, int rd, int rn, int rm);
void arm_emit_lsl(ARMBuilder* builder, int rd, int rn, int rm);
void arm_emit_lsr(ARMBuilder* builder, int rd, int rn, int rm);
void arm_emit_mvn(ARMBuilder* builder, int rd, int rm);

void arm_emit_cmp(ARMBuilder* builder, int rn, int rm);
void arm_emit_cmp_imm(ARMBuilder* builder, int rn, int imm);

void arm_emit_mov(ARMBuilder* builder, int rd, int rm);
void arm_emit_movw(ARMBuilder* builder, int rd, u16 imm, int cond);
void arm_emit_movt(ARMBuilder* builder, int rd, u16 imm);
void arm_emit_mov_imm(ARMBuilder* builder, int rd, u16 imm, int cond);

void arm_emit_push(ARMBuilder* builder, int r);
void arm_emit_pop(ARMBuilder* builder, int r);
void arm_emit_push_reglist(ARMBuilder* builder, const int* regs, int count);
void arm_emit_pop_reglist(ARMBuilder* builder, const int* regs, int count);
void arm_emit_push_fp_lr(ARMBuilder* builder);
void arm_emit_pop_fp_lr(ARMBuilder* builder);
// immediate is a 13-bit immediate, last bit indicating signedness
void arm_emit_ldr(ARMBuilder* builder, int rt, int rn, i16 imm16);
void arm_emit_ldr_pc(ARMBuilder* builder, int rt, u32* fixup_address);
void arm_emit_ldrb(ARMBuilder* builder, int rt, int rn, i16 imm16);
void arm_emit_ldrh(ARMBuilder* builder, int rt, int rn, i16 imm16);
void arm_emit_str(ARMBuilder* builder, int rt, int rn, i16 imm16);
void arm_emit_strb(ARMBuilder* builder, int rt, int rn, i16 imm16);
void arm_emit_strh(ARMBuilder* builder, int rt, int rn, i16 imm16);

void arm_emit_b(ARMBuilder* builder, int imm, int cond);
void arm_emit_bl(ARMBuilder* builder, int imm);
void arm_emit_bl_rel(ARMBuilder* builder, u32* fixup_address);
void arm_emit_blx(ARMBuilder* builder, int rm);
void arm_emit_bx(ARMBuilder* builder, int rm);

void arm_set_imm24(ARMBuilder* builder, int index, int imm);
void arm_set_imm12(ARMBuilder* builder, int index, int imm);

// struct RegInfo {
//     bool used = false;
//     int last_used = 0;
//     int arm_reg = ARM_REG_INVALID;
//     BCRegister bc_reg = BC_REG_INVALID;
// };
// RegInfo arm_registers[ARM_REG_MAX]{};
// RegInfo bc_registers[BC_REG_MAX]{};

// int alloc_register(BCRegister reg = BC_REG_INVALID);
// int find_register(BCRegister reg);
// void free_register(int reg);

// bool prepare_assembly(BytecodeASM& inst);
// };

// bool GenerateARM(Compiler* compiler, TinyBytecode* tinycode);

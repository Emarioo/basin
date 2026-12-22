#pragma once

#include "basin/backend/codegen.h"
#include "basin/backend/builder.h"



static inline int arm_get_pc(MachineBuilder* builder) {
    return builder->function->code_len;
}

void arm_emit1(MachineBuilder* builder, u8 value);
void arm_emit2(MachineBuilder* builder, u16 value);
void arm_emit4(MachineBuilder* builder, u32 value);
void arm_emit8(MachineBuilder* builder, u64 value);

void arm_emit_add(MachineBuilder* builder, int rd, int rn, int rm);
void arm_emit_add_imm(MachineBuilder* builder, int rd, int rn, int imm, int cond);
void arm_emit_sub(MachineBuilder* builder, int rd, int rn, int rm);
void arm_emit_sub_imm(MachineBuilder* builder, int rd, int rn, int imm);
void arm_emit_mul(MachineBuilder* builder, int rd, int rn, int rm);
// void arm_emit_smull(MachineBuilder* builder, int rdlo, int rdhi, int rn, int rm);
// void arm_emit_umull(MachineBuilder* builder, int rdlo, int rdhi, int rn, int rm);
void arm_emit_sdiv(MachineBuilder* builder, int rd, int rn, int rm);
void arm_emit_udiv(MachineBuilder* builder, int rd, int rn, int rm);
void arm_emit_and(MachineBuilder* builder, int rd, int rn, int rm, int cond);
void arm_emit_and_imm(MachineBuilder* builder, int rd, int rn, int imm, int cond);
void arm_emit_orr(MachineBuilder* builder, int rd, int rn, int rm, bool set_flags);
void arm_emit_eor(MachineBuilder* builder, int rd, int rn, int rm);
void arm_emit_lsl(MachineBuilder* builder, int rd, int rn, int rm);
void arm_emit_lsr(MachineBuilder* builder, int rd, int rn, int rm);
void arm_emit_mvn(MachineBuilder* builder, int rd, int rm);

void arm_emit_cmp(MachineBuilder* builder, int rn, int rm);
void arm_emit_cmp_imm(MachineBuilder* builder, int rn, int imm);

void arm_emit_mov(MachineBuilder* builder, int rd, int rm);
void arm_emit_movw(MachineBuilder* builder, int rd, u16 imm, int cond);
void arm_emit_movt(MachineBuilder* builder, int rd, u16 imm);
void arm_emit_mov_imm(MachineBuilder* builder, int rd, u16 imm, int cond);

void arm_emit_push(MachineBuilder* builder, int r);
void arm_emit_pop(MachineBuilder* builder, int r);
void arm_emit_push_reglist(MachineBuilder* builder, const int* regs, int count);
void arm_emit_pop_reglist(MachineBuilder* builder, const int* regs, int count);
void arm_emit_push_fp_lr(MachineBuilder* builder);
void arm_emit_pop_fp_lr(MachineBuilder* builder);
// immediate is a 13-bit immediate, last bit indicating signedness
void arm_emit_ldr(MachineBuilder* builder, int rt, int rn, i16 imm16);
void arm_emit_ldr_pc(MachineBuilder* builder, int rt, u32* fixup_address);
void arm_emit_ldrb(MachineBuilder* builder, int rt, int rn, i16 imm16);
void arm_emit_ldrh(MachineBuilder* builder, int rt, int rn, i16 imm16);
void arm_emit_str(MachineBuilder* builder, int rt, int rn, i16 imm16);
void arm_emit_strb(MachineBuilder* builder, int rt, int rn, i16 imm16);
void arm_emit_strh(MachineBuilder* builder, int rt, int rn, i16 imm16);

void arm_emit_b(MachineBuilder* builder, int imm, int cond);
void arm_emit_bl(MachineBuilder* builder, int imm);
void arm_emit_bl_rel(MachineBuilder* builder, u32* fixup_address);
void arm_emit_blx(MachineBuilder* builder, int rm);
void arm_emit_bx(MachineBuilder* builder, int rm);

void arm_set_imm24(MachineBuilder* builder, int index, int imm);
void arm_set_imm12(MachineBuilder* builder, int index, int imm);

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

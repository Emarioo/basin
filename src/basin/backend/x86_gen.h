#pragma once

#include "basin/backend/codegen.h"
#include "basin/backend/builder.h"

typedef enum {
    X86_REG_SIZE_1    = 0x1,
    X86_REG_SIZE_2    = 0x2,
    X86_REG_SIZE_4    = 0x4,
    X86_REG_SIZE_8    = 0x8,
    X86_REG_SIZE_MASK = 0xF,
} X86ModeFlags;

#define X86_REG_SIZE_TO_FLAGS(N) ((X86ModeFlags)(N))

// void x86_reserve_bytes(MachineBuilder* builder, int size);
// void x86_emit_bytes(MachineBuilder* builder, void* data, int size);

void x86_emit_push(MachineBuilder* builder, int reg);
void x86_emit_pop(MachineBuilder* builder, int reg);

void x86_emit_add(MachineBuilder* builder, int dst_reg, int input_reg);
void x86_emit_sub(MachineBuilder* builder, int dst_reg, int input_reg);

void x86_emit_imul(MachineBuilder* builder, int dst_reg, int input_reg);
void x86_emit_idiv(MachineBuilder* builder, int dst_reg, int input_reg);
void x86_emit_cdq(MachineBuilder* builder, int dst_reg, int input_reg);


void x86_emit_add_imm(MachineBuilder* builder, int reg, int immediate);
void x86_emit_sub_imm(MachineBuilder* builder, int reg, int immediate);

void x86_emit_load_rip(MachineBuilder* builder, int dst_reg, u32* out_fixup_address, X86ModeFlags flags);
void x86_emit_load(MachineBuilder* builder, int dst_reg, int mem_reg, int displacement);

void x86_emit_store_rip(MachineBuilder* builder, int src_reg, u32* out_fixup_address, X86ModeFlags flags);
void x86_emit_store(MachineBuilder* builder, int src_reg, int mem_reg, int displacement);


void x86_emit_lea(MachineBuilder* builder, int dst_reg, int mem_reg, int displacement);
void x86_emit_lea_rip(MachineBuilder* builder, int dst_reg, u32* out_fixup_address);

void x86_emit_mov(MachineBuilder* builder, int dst_reg, int src_reg, X86ModeFlags flags);

// The reason we don't use this is because it sets the lower byte of the register
// and doesn't clear the higher bytes. not useful if we want to load a fresh small immediate.
// void x86_emit_imm8(MachineBuilder* builder, int dst_reg, u8 immediate);
void x86_emit_imm32_signext(MachineBuilder* builder, int dst_reg, u32 immediate);
void x86_emit_imm32_zeroext(MachineBuilder* builder, int dst_reg, u32 immediate);
void x86_emit_imm64(MachineBuilder* builder, int dst_reg, u64 immediate);


void x86_emit_ret(MachineBuilder* builder);

void x86_emit_call_rel(MachineBuilder* builder, u32* out_fixup_address);

void x86_emit_call_rip(MachineBuilder* builder, u32* out_fixup_address);

void x86_emit_call_reg(MachineBuilder* builder, int reg);



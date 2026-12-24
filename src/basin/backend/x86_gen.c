#include "basin/backend/x86_gen.h"

#include "basin/backend/x86_defs.h"



#define EMIT_PRELUDE() builder_reserve_bytes(builder, 256);

#define IS_REG_EXTENDED(REG) (REG >= 8)

#define CLAMP_EXT_REG(REG) ((REG) & 7)

#define REXW_IF_64_BIT_ARCH (builder->pointer_size==8 ? PREFIX_REXW : 0)



static void maybe_emit_prefix(MachineBuilder* builder, u8 inherit_prefix, int reg, int rm) {
    u8 prefix = inherit_prefix;
    if (IS_REG_EXTENDED(reg)) {
        prefix |= PREFIX_REXR;
    }
    if (IS_REG_EXTENDED(rm)) {
        prefix |= PREFIX_REXB;
    }
    if (prefix != 0) {
        builder_emit1(builder, prefix);
    }
}

void emit_modrm_sib(MachineBuilder* builder, u8 mod, int reg, u8 scale, u8 index, int base_reg) {
    // u8 base = _base - 1;
    // u8 reg = _reg - 1;
    //  register to register (mod = 0b11) doesn't work with SIB byte
    ASSERT(("Use addModRM instead", mod != 0b11));

    ASSERT(("Ignored meaning in SIB byte. Look at intel x64 manual and fix it.",
                    base_reg != 0b101));

    u8 rm = 0b100;
    ASSERT((mod & ~3) == 0 && (reg & ~7) == 0 && (rm & ~7) == 0);
    ASSERT((scale & ~3) == 0 && (index & ~7) == 0 && (base_reg & ~7) == 0);

    builder_emit1(builder, (u8)(rm | (reg << (u8)3) | (mod << (u8)6)));
    builder_emit1(builder, (u8)(base_reg | (index << (u8)3) | (scale << (u8)6)));
}

static void emit_modrm(MachineBuilder* builder, u8 mod, int _reg, int _rm) {
    u8 reg = _reg;
    u8 rm = _rm;
    if (_rm == X64_REG_SP && mod != MODE_REG) {
        // SP register is not allowed with standard modrm byte, we must use a SIB
        emit_modrm_sib(builder, mod, _reg, SIB_SCALE_1, SIB_INDEX_NONE, _rm);
        return;
    }
    if (_rm == X64_REG_BP && mod == MODE_DEREF) {
        // BP register is not allowed with without a displacement.
        // But we can use a displacement of zero. HOWEVER!
        // bp with zero displacement points to the previous frame's base pointer
        // which we shouldn't overwrite so we SHOULD assert.
        // if (!disable_modrm_asserts) {
        ASSERT(("mov reg, [bp] is a bug", false));
        // }
        mod = MODE_DEREF_DISP8;
        builder_emit1(builder, (u8)(rm | (reg << (u8)3) | (mod << (u8)6)));
        builder_emit1(builder, (u8)0);
        return;
    }
    ASSERT((mod & ~3) == 0 && (reg & ~7) == 0 && (rm & ~7) == 0);
    // You probably made a mistake and used REG_BP thinking it works with just
    // ModRM byte.
    ASSERT(("Use addModRM_SIB instead", !(mod != 0b11 && rm == 0b100)));
    // X64_REG_BP isn't available with mod=0b00, You must use a displacement. see
    // intel x64 manual about 32 bit addressing for more details
    ASSERT(("Use addModRM_disp32 instead", !(mod == 0b00 && rm == 0b101)));
    // ASSERT(("Use addModRM_disp32 instead",(mod!=0b10)));
    builder_emit1(builder, (u8)(rm | (reg << (u8)3) | (mod << (u8)6)));
}

// static void emit_modrm_sib(MachineBuilder* builder, u8 mod, int _reg, u8 scale, u8 index, int _base) {
//     u8 base = _base - 1;
//     u8 reg = _reg - 1;
//     //  register to register (mod = 0b11) doesn't work with SIB byte
//     Assert(("Use addModRM instead", mod != 0b11));

//     Assert(("Ignored meaning in SIB byte. Look at intel x64 manual and fix it.",
//                     base != 0b101));

//     u8 rm = 0b100;
//     Assert((mod & ~3) == 0 && (reg & ~7) == 0 && (rm & ~7) == 0);
//     Assert((scale & ~3) == 0 && (index & ~7) == 0 && (base & ~7) == 0);

//     builder_emit1(builder, (u8)(rm | (reg << (u8)3) | (mod << (u8)6)));
//     builder_emit1(builder, (u8)(base | (index << (u8)3) | (scale << (u8)6)));
// }

void emit_modrm_sib_slash(MachineBuilder* builder, u8 mod, u8 reg, u8 scale, u8 index, int _base) {
    u8 base = _base;
    //  register to register (mod = 0b11) doesn't work with SIB byte
    ASSERT(("Use addModRM instead", mod != 0b11));

    ASSERT(("Ignored meaning in SIB byte. Look at intel x64 manual and fix it.",
                    base != 0b101));

    u8 rm = 0b100;
    ASSERT((mod & ~3) == 0 && (reg & ~7) == 0 && (rm & ~7) == 0);
    ASSERT((scale & ~3) == 0 && (index & ~7) == 0 && (base & ~7) == 0);

    builder_emit1(builder, (u8)(rm | (reg << (u8)3) | (mod << (u8)6)));
    builder_emit1(builder, (u8)(base | (index << (u8)3) | (scale << (u8)6)));
}

static void emit_modrm_slash(MachineBuilder* builder, u8 mod, int reg, int _rm) {
    if (_rm == X64_REG_SP && mod != MODE_REG) {
        // SP register is not allowed with standard modrm byte, we must use a SIB
        emit_modrm_sib_slash(builder, mod, reg, SIB_SCALE_1, SIB_INDEX_NONE, _rm);
        return;
    }
    u8 rm = _rm;
    ASSERT((mod & ~3) == 0 && (reg & ~7) == 0 && (rm & ~7) == 0);
    // You probably made a mistake and used REG_BP thinking it works with just
    // ModRM byte.
    ASSERT(("Use addModRM_SIB instead", !(mod != 0b11 && rm == 0b100)));
    // X64_REG_SP isn't available with mod=0b00, see intel x64 manual about 32 bit
    // addressing for more details
    ASSERT(("Use addModRM_disp32 instead", !(mod == 0b00 && rm == 0b101)));
    // Assert(("Use addModRM_disp32 instead",(mod!=0b10)));
    builder_emit1(builder, (u8)(rm | (reg << (u8)3) | (mod << (u8)6)));
}

static void emit_modrm_rip32(MachineBuilder* builder, int _reg, u32 disp32) {
    u8 reg = _reg;
    u8 mod = 0b00;
    u8 rm = 0b101;
    ASSERT((mod & ~3) == 0 && (reg & ~7) == 0 && (rm & ~7) == 0);
    builder_emit1(builder, (u8)(rm | (reg << (u8)3) | (mod << (u8)6)));
    builder_emit4(builder, disp32);
}
static void emit_modrm_rip32_slash(MachineBuilder* builder, u8 _reg, u32 disp32) {
    u8 reg = _reg;
    u8 mod = 0b00;
    u8 rm = 0b101;
    ASSERT((mod & ~3) == 0 && (reg & ~7) == 0 && (rm & ~7) == 0);
    builder_emit1(builder, (u8)(rm | (reg << (u8)3) | (mod << (u8)6)));
    builder_emit4(builder, disp32);
}


void x86_emit_push(MachineBuilder* builder, int reg) {
    EMIT_PRELUDE()

    // No need to add REXW to push
    maybe_emit_prefix(builder, 0, reg, 0);
    builder_emit1(builder, OPCODE_PUSH_REG_RD | CLAMP_EXT_REG(reg));
}
void x86_emit_pop(MachineBuilder* builder, int reg) {
    EMIT_PRELUDE()

    // No need to add REXW to pop
    maybe_emit_prefix(builder, 0, reg, 0);
    builder_emit1(builder, OPCODE_POP_REG_RD | CLAMP_EXT_REG(reg));
}

void x86_emit_add(MachineBuilder* builder, int dst_reg, int input_reg) {
    EMIT_PRELUDE()

    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, dst_reg, input_reg);
    builder_emit1(builder, OPCODE_ADD_REG_RM);
    emit_modrm(builder, MODE_REG, CLAMP_EXT_REG(dst_reg), CLAMP_EXT_REG(input_reg));
}
void x86_emit_sub(MachineBuilder* builder, int dst_reg, int input_reg) {
    EMIT_PRELUDE()

    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, dst_reg, input_reg);
    builder_emit1(builder, OPCODE_SUB_REG_RM);
    emit_modrm(builder, MODE_REG, CLAMP_EXT_REG(dst_reg), CLAMP_EXT_REG(input_reg));
}

void x86_emit_imul(MachineBuilder* builder, int dst_reg, int input_reg) {
    EMIT_PRELUDE()

    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, dst_reg, input_reg);
    builder_emit2(builder, OPCODE_2_IMUL_REG_RM);
    emit_modrm(builder, MODE_REG, CLAMP_EXT_REG(dst_reg), CLAMP_EXT_REG(input_reg));
}


void x86_emit_idiv(MachineBuilder* builder, int dst_reg, int input_reg) {
    EMIT_PRELUDE()

    ASSERT(dst_reg == X64_REG_A);

    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, 0, input_reg);
    builder_emit1(builder, OPCODE_IDIV_A_RM_SLASH_7);
    emit_modrm_slash(builder, MODE_REG, 7, CLAMP_EXT_REG(input_reg));
}

void x86_emit_cdq(MachineBuilder* builder, int dst_reg, int input_reg) {
    EMIT_PRELUDE()

    ASSERT(dst_reg == X64_REG_A);
    ASSERT(input_reg == X64_REG_A);

    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, 0, 0);
    builder_emit1(builder, OPCODE_CDQ);
}

void x86_emit_add_imm(MachineBuilder* builder, int reg, int immediate) {
    EMIT_PRELUDE()

    // @TODO If immediate fits in 8 bits then don't use 32 bit immediate
    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, 0, reg);
    builder_emit1(builder, OPCODE_ADD_RM_IMM_SLASH_0);
    emit_modrm_slash(builder, MODE_REG, 0, CLAMP_EXT_REG(reg));
    builder_emit4(builder, immediate);
}

void x86_emit_sub_imm(MachineBuilder* builder, int reg, int immediate) {
    EMIT_PRELUDE()

    // @TODO If immediate fits in 8 bits then don't use 32 bit immediate
    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, 0, reg);
    builder_emit1(builder, OPCODE_SUB_RM_IMM_SLASH_5);
    emit_modrm_slash(builder, MODE_REG, 5, CLAMP_EXT_REG(reg));
    builder_emit4(builder, immediate);
}

void x86_emit_load_rip(MachineBuilder* builder, int dst_reg, u32* out_fixup_address, X86ModeFlags flags) {
    EMIT_PRELUDE()
    
    X86ModeFlags regSize = flags & X86_REG_SIZE_MASK;

    int extra_flags = 0;
    int opcode = OPCODE_MOV_REG_RM;
    if (regSize == X86_REG_SIZE_8) {
        extra_flags = PREFIX_REXW;
    } else if (regSize == X86_REG_SIZE_1) {
        opcode = OPCODE_MOV_REG8_RM8;
    } else if (regSize == X86_REG_SIZE_2) {
        builder_emit1(builder, PREFIX_16BIT);
    } else if (regSize == X86_REG_SIZE_4) {
        // default values are good.
    } else {
        ASSERT(false);
    }

    maybe_emit_prefix(builder, extra_flags, dst_reg, 0);

    builder_emit1(builder, OPCODE_MOV_REG_RM);
    
    emit_modrm_rip32(builder, CLAMP_EXT_REG(dst_reg), 0);
    *out_fixup_address = builder_buffer_size(builder) - 4;
}

void x86_emit_load(MachineBuilder* builder, int dst_reg, int mem_reg, int displacement) {
    EMIT_PRELUDE()

    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, dst_reg, mem_reg);

    builder_emit1(builder, OPCODE_MOV_REG_RM);
    
    u8 mode = MODE_DEREF_DISP32;
    if (displacement == 0) {
        mode = MODE_DEREF;
    } else if (displacement >= -0x80 && displacement < 0x7F) {
        mode = MODE_DEREF_DISP8;
    }
    emit_modrm(builder, mode, CLAMP_EXT_REG(dst_reg), CLAMP_EXT_REG(mem_reg));
    if (mode == MODE_DEREF) {

    } else if (mode == MODE_DEREF_DISP8)
        builder_emit1(builder, (u8)(i8)displacement);
    else
        builder_emit4(builder, (u32)(i32)displacement);
}

void x86_emit_store(MachineBuilder* builder, int src_reg, int mem_reg, int displacement) {
    EMIT_PRELUDE()

    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, src_reg, mem_reg);

    builder_emit1(builder, OPCODE_MOV_RM_REG);
    
    u8 mode = MODE_DEREF_DISP32;
    if (displacement == 0) {
        mode = MODE_DEREF;
    } else if (displacement >= -0x80 && displacement < 0x7F) {
        mode = MODE_DEREF_DISP8;
    }
    emit_modrm(builder, mode, CLAMP_EXT_REG(src_reg), CLAMP_EXT_REG(mem_reg));
    if (mode == MODE_DEREF) {

    } else if (mode == MODE_DEREF_DISP8)
        builder_emit1(builder, (u8)(i8)displacement);
    else
        builder_emit4(builder, (u32)(i32)displacement);
}

void x86_emit_mov(MachineBuilder* builder, int dst_reg, int src_reg, X86ModeFlags flags) {
    EMIT_PRELUDE()

    X86ModeFlags regSize = flags & X86_REG_SIZE_MASK;

    int extra_flags = 0;
    int opcode = OPCODE_MOV_REG_RM;
    if (regSize == X86_REG_SIZE_8) {
        extra_flags = PREFIX_REXW;
    } else if (regSize == X86_REG_SIZE_1) {
        opcode = OPCODE_MOV_REG8_RM8;
    } else if (regSize == X86_REG_SIZE_2) {
        builder_emit1(builder, PREFIX_16BIT);
    } else if (regSize == X86_REG_SIZE_4) {
        // default values are good.
    } else {
        ASSERT(false);
    }
    maybe_emit_prefix(builder, extra_flags, dst_reg, src_reg);

    builder_emit1(builder, opcode);
    emit_modrm(builder, MODE_REG, CLAMP_EXT_REG(dst_reg), CLAMP_EXT_REG(src_reg));
}

void x86_emit_lea(MachineBuilder* builder, int dst_reg, int mem_reg, int displacement) {
    EMIT_PRELUDE()
    
    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, dst_reg, mem_reg);
    builder_emit1(builder, OPCODE_LEA_REG_M);

    u8 mode = MODE_DEREF_DISP32;
    // MODE_DEREF and BP is not allowed, we must have some displacement.
    if (displacement == 0 && mem_reg != X64_REG_BP) {
        mode = MODE_DEREF;
    } else if (displacement >= -0x80 && displacement < 0x7F) {
        mode = MODE_DEREF_DISP8;
    }
    emit_modrm(builder, mode, CLAMP_EXT_REG(dst_reg), CLAMP_EXT_REG(mem_reg));
    if (mode == MODE_DEREF) {

    } else if (mode == MODE_DEREF_DISP8)
        builder_emit1(builder, (u8)(i8)displacement);
    else
        builder_emit4(builder, (u32)(i32)displacement);
}

void x86_emit_lea_rip(MachineBuilder* builder, int dst_reg, u32* out_fixup_address) {
    EMIT_PRELUDE()
    
    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, dst_reg, 0);
    builder_emit1(builder, OPCODE_LEA_REG_M);
    emit_modrm_rip32(builder, CLAMP_EXT_REG(dst_reg), 0);
    *out_fixup_address = builder_buffer_size(builder) - 4;
}


// void x86_emit_imm8(MachineBuilder* builder, int dst_reg, u32 immediate) {
//     EMIT_PRELUDE()

//     maybe_emit_prefix(builder, 0, dst_reg, 0);
//     builder_emit1(builder, (u8)(OPCODE_MOV_REG8_IMM_RD | CLAMP_EXT_REG(dst_reg)));
//     builder_emit4(builder, (u32)immediate);
// }

void x86_emit_imm32_zeroext(MachineBuilder* builder, int dst_reg, u32 immediate) {
    EMIT_PRELUDE()

    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, dst_reg, 0);
    builder_emit1(builder, (u8)(OPCODE_MOV_REG_IMM_RD | CLAMP_EXT_REG(dst_reg)));
    builder_emit4(builder, (u32)immediate);
}

void x86_emit_imm32_signext(MachineBuilder* builder, int dst_reg, u32 immediate) {
    EMIT_PRELUDE()

    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, 0, dst_reg);
    builder_emit1(builder, (u8)(OPCODE_MOV_RM_IMM32_SLASH_0));
    emit_modrm_slash(builder, MODE_REG, 0, CLAMP_EXT_REG(dst_reg));
    builder_emit4(builder, immediate);
}
void x86_emit_imm64(MachineBuilder* builder, int dst_reg, u64 immediate) {
    EMIT_PRELUDE()

    maybe_emit_prefix(builder, PREFIX_REXW, dst_reg, 0);
    builder_emit1(builder, (u8)(OPCODE_MOV_REG_IMM_RD | CLAMP_EXT_REG(dst_reg)));
    builder_emit8(builder, immediate);
}

void x86_emit_ret(MachineBuilder* builder) {
    EMIT_PRELUDE()

    builder_emit1(builder, OPCODE_RET);
}


void x86_emit_call_rel(MachineBuilder* builder, u32* out_fixup_address) {
    EMIT_PRELUDE()

    builder_emit1(builder, OPCODE_CALL_IMM);
    builder_emit4(builder, 0);
    *out_fixup_address = builder_buffer_size(builder) - 4;
}

void x86_emit_call_rip(MachineBuilder* builder, u32* out_fixup_address) {
    EMIT_PRELUDE()

    builder_emit1(builder, OPCODE_CALL_RM_SLASH_2);
    emit_modrm_rip32_slash(builder, 2, 0);
    *out_fixup_address = builder_buffer_size(builder) - 4;
}

void x86_emit_call_reg(MachineBuilder* builder, int reg) {
    EMIT_PRELUDE()

    maybe_emit_prefix(builder, REXW_IF_64_BIT_ARCH, 0, reg);
    builder_emit1(builder, OPCODE_CALL_RM_SLASH_2);
    emit_modrm_slash(builder, MODE_REG, 2, reg);
}


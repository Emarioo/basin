
#include "basin/backend/arm_gen.h"

#include "basin/backend/arm_defs.h"

/*
 https://armconverter.com/?disasm

 @TODO: We may need to add .ARM.attributes section in ELF to get
    correct disassembly from objdump.
    https://github.com/ARM-software/abi-aa/blob/main/addenda32/addenda32.rst

Relocations
https://refspecs.linuxbase.org/elf/ARMELFA08.pdf
Reloc on arm
https://stackoverflow.com/questions/64838776/understanding-arm-relocation-example-str-x0-tmp-lo12zbi-paddr

@TODO: Can we use THUMB instructions?
*/

static void reserve_bytes(ARMBuilder* builder) {
    if (builder->function->code_len + 256 >= builder->function->code_max) {
        int new_max = builder->function->code_max * 2 + 256;
        builder->function->code = mem__allocate(new_max, builder->function->code);
        builder->function->code_max = new_max;
    }
}
#define EMIT_PRELUDE() reserve_bytes(builder);

void arm_emit1(ARMBuilder* builder, u8 value) {
    EMIT_PRELUDE()
    builder->function->code[builder->function->code_len++] = value;
}
void arm_emit2(ARMBuilder* builder, u16 value) {
    EMIT_PRELUDE()
    *(u16*)&builder->function->code[builder->function->code_len] = value;
    builder->function->code_len += 2;
}
void arm_emit4(ARMBuilder* builder, u32 value) {
    EMIT_PRELUDE()
    *(u32*)&builder->function->code[builder->function->code_len] = value;
    builder->function->code_len += 4;
}
void arm_emit8(ARMBuilder* builder, u64 value) {
    EMIT_PRELUDE()
    *(u64*)&builder->function->code[builder->function->code_len] = value;
    builder->function->code_len += 8;
}


void arm_set_imm24(ARMBuilder* builder, int index, int imm) {
    // @TODO: Make sure immediate fits within 24 bits
    builder->function->code[index+0] = imm & 0xFF;
    builder->function->code[index+1] = (imm>>8) & 0xFF;
    builder->function->code[index+2] = (imm>>16) & 0xFF;
}
void arm_set_imm12(ARMBuilder* builder, int index, int imm) {
    // @TODO: Make sure immediate fits within 12 bits
    builder->function->code[index+0] = imm & 0xFF;
    builder->function->code[index+1] = ((imm>>8) & 0xF) | (builder->function->code[index+1] & 0xF0);
}
// int alloc_register(BCRegister reg) {
//     if(reg == BC_REG_LOCALS)
//         return ARM_REG_FP;
//     int max_used = 0;
//     int arm_reg = 1;
//     for(int i=1;i<ARM_REG_GENERAL_MAX;i++) {
//         auto& info = arm_registers[i];
//         if(info.used) {
//             if(max_used < info.last_used) {
//                 max_used = info.last_used;
//                 arm_reg = i;
//             }
//             continue;
//         }
//         info.used = true;
//         info.bc_reg = reg;
//         info.last_used = 0;
        
//         auto& bc_info = bc_registers[reg];
//         bc_info.arm_reg = (int)i;
//         return (int)i;
//     }
//     auto& info = arm_registers[arm_reg];
//     info.used = true;
//     info.bc_reg = reg;
//     info.last_used = 0;
    
//     auto& bc_info = bc_registers[reg];
//     bc_info.arm_reg = (int)arm_reg;
//     return (int)arm_reg;
// }
// int find_register(BCRegister reg) {
//     if(reg == BC_REG_LOCALS)
//         return ARM_REG_FP;
//     auto& bc_info = bc_registers[reg];
//     ASSERT(bc_info.arm_reg != ARM_REG_INVALID);
//     for(int i=1;i<ARM_REG_GENERAL_MAX;i++) {
//         if(i == bc_info.arm_reg) {
//             arm_registers[i].last_used = 0;
//         } else {
//             arm_registers[i].last_used++;
//         }
//     }
//     return bc_info.arm_reg;
// }
// void free_register(int reg) {
//     if(reg == ARM_REG_FP)
//         return;
//     auto& info = arm_registers[reg-1];
//     ASSERT(info.used);
    
//     if(info.bc_reg != BC_REG_INVALID) {
//         auto& bc_info = bc_registers[info.bc_reg];
//         bc_info.arm_reg = ARM_REG_INVALID;
//     }
//     info.used = false;
//     info.bc_reg = BC_REG_INVALID;
// }

void arm_emit_add(ARMBuilder* builder, int rd, int rn, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/ADD--register--ARM-?lang=en
    ARM_CLAMP_dnm()
    int S = 0;
    int cond = ARM_COND_AL;
    int imm5 = 0;
    int type = ARM_SHIFT_TYPE_LSL;
    int inst = BITS(cond, 4, 28) | BITS(0b0000100, 7, 21) | BITS(S, 1, 20)
        | BITS(Rn,4,16) | BITS(Rd,4,12) | BITS(imm5, 5, 7) | BITS(type, 2, 5)
         | BITS(Rm, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_add_imm(ARMBuilder* builder, int rd, int rn, int imm, int cond) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/ADD--immediate--ARM-?lang=en
    // imm == 0 could be a bug so we ASSERT
    ASSERT(imm > 0 && imm <= 0xFFF);
    ARM_CLAMP_dn()
    int S = 0;
    int imm12 = imm;
    int inst = BITS(cond, 4, 28) | BITS(0b0010100, 7, 21) | BITS(S, 1, 20)
        | BITS(Rn,4,16) | BITS(Rd,4,12) | BITS(imm12, 12, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_sub(ARMBuilder* builder, int rd, int rn, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/SUB--register-?lang=en
    ARM_CLAMP_dnm()
    int S = 0;
    int cond = ARM_COND_AL;
    int imm5 = 0;
    int type = ARM_SHIFT_TYPE_LSL;
    int inst = BITS(cond, 4, 28) | BITS(0b0000010, 7, 21) | BITS(S, 1, 20)
        | BITS(Rn,4,16) | BITS(Rd,4,12) | BITS(imm5, 5, 7) | BITS(type, 2, 5)
         | BITS(Rm, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_sub_imm(ARMBuilder* builder, int rd, int rn, int imm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/SUB--immediate--ARM-?lang=en
    // imm == 0 could be a bug so we ASSERT
    ASSERT(imm > 0 && imm <= 0xFFF);
    ARM_CLAMP_dn()
    int S = 0;
    int cond = ARM_COND_AL;
    int imm12 = imm;
    int inst = BITS(cond, 4, 28) | BITS(0b0010010, 7, 21) | BITS(S, 1, 20)
        | BITS(Rn,4,16) | BITS(Rd,4,12) | BITS(imm12, 12, 0);
    
    arm_emit4(builder, (u32)inst);
}

void arm_emit_mul(ARMBuilder* builder, int rd, int rn, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/MUL?lang=en
    ARM_CLAMP_dnm()
    // int inst = BITS(0b111110110000, 12, 20) | BITS(Rn, 4, 16)
    //     | BITS(0b1111,4,12) | BITS(Rd,4, 8) | BITS(Rm, 4, 0);
    int S = 0;
    int cond = ARM_COND_AL;
    int inst =  BITS(cond, 4, 28) | BITS(S, 1, 20) | BITS(Rd, 4, 16)
        | BITS(Rm, 4, 8) | BITS(0b1001, 4, 4) | BITS(Rn, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
// void arm_emit_smull(ARMBuilder* builder, int rdlo, int rdhi, int rn, int rm) {
//     // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/SMULL?lang=en
//     ARM_CLAMP_nm()
//     ASSERT(rdlo > 0 && rdlo < ARM_REG_MAX);
//     ASSERT(rdhi > 0 && rdhi < ARM_REG_MAX);
//     u8 RdLo = rdlo-1;
//     u8 RdHi = rdhi-1;
//     int inst = BITS(0b111110111000, 12, 20) | BITS(Rn, 4, 16)
//         | BITS(RdLo,4,12) | BITS(RdHi,4, 8) | BITS(Rm, 4, 0);
    
//     arm_emit4(builder, (u32)inst);
// }
// void arm_emit_umull(ARMBuilder* builder, int rdlo, int rdhi, int rn, int rm) {
//     // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/UMULL
//     ARM_CLAMP_nm()
//     ASSERT(rdlo > 0 && rdlo < ARM_REG_MAX);
//     ASSERT(rdhi > 0 && rdhi < ARM_REG_MAX);
//     u8 RdLo = rdlo-1;
//     u8 RdHi = rdhi-1;
//     int inst = BITS(0b111110111010, 12, 20) | BITS(Rn, 4, 16)
//         | BITS(RdLo,4,12) | BITS(RdHi,4, 8) | BITS(Rm, 4, 0);
    
//     arm_emit4(builder, (u32)inst);
// }
void arm_emit_sdiv(ARMBuilder* builder, int rd, int rn, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/SDIV
    ARM_CLAMP_dnm()
    // int inst = BITS(0b111110111001, 12, 20) | BITS(Rn, 4, 16)
    //     | BITS(0xF,4,12) | BITS(Rd,4, 8) | BITS(0xF,4, 4) | BITS(Rm, 4, 0);
    int cond = ARM_COND_AL;
    int inst =  BITS(cond, 4, 28) | BITS(0b01110001, 8, 20) | BITS(Rd, 4, 16)
        | BITS(0b1111, 4, 12) | BITS(Rm, 4, 8) | BITS(0b0001, 4, 4) | BITS(Rn, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_udiv(ARMBuilder* builder, int rd, int rn, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/UDIV
    ARM_CLAMP_dnm()
    // int inst = BITS(0b111110111011, 12, 20) | BITS(Rn, 4, 16)
    //     | BITS(0xF,4,12) | BITS(Rd,4, 8) | BITS(0xF,4, 4) | BITS(Rm, 4, 0);
    int cond = ARM_COND_AL;
    int inst =  BITS(cond, 4, 28) | BITS(0b01110011, 8, 20) | BITS(Rd, 4, 16)
        | BITS(0b1111, 4, 12) | BITS(Rm, 4, 8) | BITS(0b0001, 4, 4) | BITS(Rn, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_and(ARMBuilder* builder, int rd, int rn, int rm, int cond) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/AND--register-
    ARM_CLAMP_dnm()
    int S = 0;
    int imm5 = 0;
    int type = ARM_SHIFT_TYPE_LSL;
    int inst = BITS(cond, 4, 28) | BITS(0b0000000, 7, 21) | BITS(S,1,20) | BITS(Rn, 4, 16)
        | BITS(Rd,4, 12) | BITS(imm5,5, 7) | BITS(type,2,5) | BITS(Rm, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_and_imm(ARMBuilder* builder, int rd, int rn, int imm, int cond) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/AND--register-
    ARM_CLAMP_dn()
    // @TODO: Check range of 12-bit immediate
    int S = 0;
    int imm12 = imm & 0xFFF;
    int inst = BITS(cond, 4, 28) | BITS(0b0010000, 7, 21) | BITS(S,1,20) | BITS(Rn, 4, 16)
        | BITS(Rd,4, 12) | BITS(imm12,12,0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_orr(ARMBuilder* builder, int rd, int rn, int rm, bool set_flags) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/ORR--register-
    ARM_CLAMP_dnm()
    int cond = ARM_COND_AL;
    int S = set_flags ? 1 : 0;
    int imm5 = 0;
    int type = ARM_SHIFT_TYPE_LSL;
    int inst = BITS(cond, 4, 28) | BITS(0b0001100, 7, 21) | BITS(S,1,20) | BITS(Rn, 4, 16)
        | BITS(Rd,4, 12) | BITS(imm5,5, 7) | BITS(type,2,5) | BITS(Rm, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_eor(ARMBuilder* builder, int rd, int rn, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/EOR--register-
    ARM_CLAMP_dnm()
    int cond = ARM_COND_AL;
    int S = 0;
    int imm5 = 0;
    int type = ARM_SHIFT_TYPE_LSL;
    int inst = BITS(cond, 4, 28) | BITS(0b0000001, 7, 21) | BITS(S,1,20) | BITS(Rn, 4, 16)
        | BITS(Rd,4, 12) | BITS(imm5,5, 7) | BITS(type,2,5) | BITS(Rm, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_lsl(ARMBuilder* builder, int rd, int rn, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/LSL--register-
    ARM_CLAMP_dnm()
    int cond = ARM_COND_AL;
    int S = 0;
    int imm5 = 0;
    int type = ARM_SHIFT_TYPE_LSL;
    int inst = BITS(cond, 4, 28) | BITS(0b0001101, 7, 21) | BITS(S,1,20) | BITS(Rd, 4, 12)
        | BITS(Rm,4, 8) | BITS(0b0001,4,4) | BITS(Rn, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_lsr(ARMBuilder* builder, int rd, int rn, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/LSR--register-
    ARM_CLAMP_dnm()
    int cond = ARM_COND_AL;
    int S = 0;
    int imm5 = 0;
    int type = ARM_SHIFT_TYPE_LSL;
    int inst = BITS(cond, 4, 28) | BITS(0b0001101, 7, 21) | BITS(S,1,20) | BITS(Rd, 4, 12)
        | BITS(Rm,4, 8) | BITS(0b0011,4,4) | BITS(Rn, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_mvn(ARMBuilder* builder, int rd, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/MVN--register-
    ARM_CLAMP_dm()
    int cond = ARM_COND_AL;
    int S = 0;
    int imm5 = 0;
    int type = ARM_SHIFT_TYPE_LSL;
    int inst = BITS(cond, 4, 28) | BITS(0b0001111, 7, 21) | BITS(S,1,20)
        | BITS(Rd,4, 12) | BITS(imm5,5, 7) | BITS(type,2,5) | BITS(Rm, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_cmp(ARMBuilder* builder, int rn, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/CMP--register-
    ARM_CLAMP_nm()
    int cond = ARM_COND_AL;
    int imm5 = 0;
    int type = ARM_SHIFT_TYPE_LSL;
    int inst = BITS(cond, 4, 28) | BITS(0b00010101, 8, 20) | BITS(Rn, 4, 16)
        | BITS(imm5,5,7) | BITS(type, 2, 5) | BITS(Rm, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_cmp_imm(ARMBuilder* builder, int rn, int imm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/CMP--immediate-
    ASSERT(rn > 0 && rn < ARM_REG_MAX);
    // @TODO: Fix 12-bit immediate range check
    // ASSERT(imm& >= 0x800 && imm <= 0x7FF);
    u8 Rn = rn-1;
    int cond = ARM_COND_AL;
    int imm12 = imm & 0xFFF;
    int inst = BITS(cond, 4, 28) | BITS(0b00110101, 8, 20) | BITS(Rn, 4, 16)
        | BITS(imm, 12, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_mov(ARMBuilder* builder, int rd, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/MOV--register--ARM-?lang=en
    ARM_CLAMP_dm()
    int S = 0;
    int cond = ARM_COND_AL;
    int inst = BITS(cond, 4, 28) | BITS(0b0001101, 7, 21) | BITS(S, 1, 20)
        | BITS(Rd,4,12) | BITS(Rm, 4, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_movw(ARMBuilder* builder, int rd, u16 imm16, int cond) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/MOV--immediate-
    ARM_CLAMP_d()
    int imm4 = imm16 >> 12;
    int imm12 = imm16 & 0x0FFF;
    int inst = BITS(cond, 4, 28) | BITS(0b00110000, 8, 20) | BITS(imm4, 4, 16)
        | BITS(Rd,4,12) | BITS(imm12, 12, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_mov_imm(ARMBuilder* builder, int rd, u16 imm, int cond) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/MOVT
    ARM_CLAMP_d()
    int S = 0;
    int imm12 = imm & 0x0FFF;
    int inst = BITS(cond, 4, 28) | BITS(0b0011101, 7, 21) | BITS(S, 1, 20) | 
                BITS(Rd, 4, 12) | BITS(imm12, 12, 0);

    arm_emit4(builder, (u32)inst);
}
void arm_emit_movt(ARMBuilder* builder, int rd, u16 imm16) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/MOVT
    ARM_CLAMP_d()
    int cond = ARM_COND_AL;
    int imm4 = imm16 >> 12;
    int imm12 = imm16 & 0x0FFF;
    int inst = BITS(cond, 4, 28) | BITS(0b00110100, 8, 20) | BITS(imm4, 4, 16)
        | BITS(Rd,4,12) | BITS(imm12, 12, 0);
    
    arm_emit4(builder, (u32)inst);
}
void arm_emit_push(ARMBuilder* builder, int r) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/PUSH?lang=en
    ASSERT(r > 0 && r < ARM_REG_MAX);
    u8 reg = r-1;
    int cond = ARM_COND_AL;
    int reglist = 1 << reg;
    int inst = BITS(cond, 4, 28) | BITS(0b100100101101, 12, 16) | BITS(reglist, 16, 0);
    
    arm_emit4(builder, (u32)inst);
    
    // if (push_offsets.size())
    //     push_offsets.last() += REGISTER_SIZE;
    // ret_offset += REGISTER_SIZE;
}
void arm_emit_pop(ARMBuilder* builder, int r) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/POP--ARM-?lang=en
    ASSERT(r > 0 && r < ARM_REG_MAX);
    u8 reg = r-1;
    int cond = ARM_COND_AL;
    int reglist = 1 << reg;
    int inst = BITS(cond, 4, 28) | BITS(0b100010111101, 12, 16) | BITS(reglist, 16, 0);
    
    arm_emit4(builder, (u32)inst);
    
    // if (push_offsets.size())
    //     push_offsets.last() -= REGISTER_SIZE;
    // ret_offset -= REGISTER_SIZE;
}
void arm_emit_push_reglist(ARMBuilder* builder, const int* regs, int count) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/PUSH?lang=en
    ASSERT(count > 0);
    int cond = ARM_COND_AL;
    int reglist = 0;
    for(int i=0;i<count;i++) {
        int r = regs[i];
        u8 reg = r-1;
        ASSERT(r > 0 && r < ARM_REG_MAX);
        reglist |= 1<<reg;
    }
    int inst = BITS(cond, 4, 28) | BITS(0b100100101101, 12, 16) | BITS(reglist, 16, 0);
    
    arm_emit4(builder, (u32)inst);
    
    // if (push_offsets.size())
    //     push_offsets.last() += REGISTER_SIZE * count;
    // ret_offset += REGISTER_SIZE * count;
}
void arm_emit_pop_reglist(ARMBuilder* builder, const int* regs, int count) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/POP--ARM-?lang=en
    ASSERT(count > 0);
    int cond = ARM_COND_AL;
    int reglist = 0;
    for(int i=0;i<count;i++) {
        int r = regs[i];
        u8 reg = r-1;
        ASSERT(r > 0 && r < ARM_REG_MAX);
        reglist |= 1<<reg;
    }
    int inst = BITS(cond, 4, 28) | BITS(0b100010111101, 12, 16) | BITS(reglist, 16, 0);
    
    arm_emit4(builder, (u32)inst);
    
    // if (push_offsets.size())
    //     push_offsets.last() -= REGISTER_SIZE * count;
    // ret_offset -= REGISTER_SIZE * count;
}


void arm_emit_push_fp_lr(ARMBuilder* builder) {
    int regs[] = { ARM_REG_FP, ARM_REG_LR };
    arm_emit_push_reglist(builder, regs,2);
}
void arm_emit_pop_fp_lr(ARMBuilder* builder) {
    int regs[] = { ARM_REG_FP, ARM_REG_LR };
    arm_emit_pop_reglist(builder, regs,2);
}

void arm_emit_ldr(ARMBuilder* builder, int rt, int rn, i16 imm16) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/LDR--immediate--ARM-?lang=en
    ASSERT(rt > 0 && rt < ARM_REG_MAX);
    ASSERT(rn > 0 && rn < ARM_REG_MAX);
    // immediate can't be larger than 12-bits. it can be signed, not including the 12 bits
    ASSERT(((imm16 & 0x8000) && (imm16 & 0x7000) == 0x7000) || (imm16 & 0xF000) == 0);
    u8 Rt = rt-1;
    u8 Rn = rn-1;
    
    int cond = ARM_COND_AL;
    int P = 1; // P=0 would write back (Rn=Rn+imm) which we don't want
    int U = !(imm16 >> 15);
    int W = 0; // W=1 would write back
    int imm12 = imm16 & 0xFFF;
    if(!U)
        imm12 = -imm12;
    int inst = BITS(cond, 4, 28) | BITS(0b010, 3, 25) | BITS(P, 1, 24)
        | BITS(U, 1, 23) | BITS(W, 1, 21) | BITS(1, 1, 20) | BITS(Rn, 4, 16)
        | BITS(Rt, 4, 12) | BITS(imm12, 12, 0);
    // NOTE: Differs from str at bit 20, bit is 0 in str and 1 in ldr
    arm_emit4(builder, (u32)inst);
}

void arm_emit_ldr_pc(ARMBuilder* builder, int rt, u32* fixup_address) {
    *fixup_address = builder->function->code_len;
    arm_emit_ldr(builder, rt, ARM_REG_PC, 0);
}

void arm_emit_ldrb(ARMBuilder* builder, int rt, int rn, i16 imm16) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/LDR--immediate--ARM-?lang=en
    ASSERT(rt > 0 && rt < ARM_REG_MAX);
    ASSERT(rn > 0 && rn < ARM_REG_MAX);
    // immediate can't be larger than 12-bits. it can be signed, not including the 12 bits
    ASSERT(((imm16 & 0x8000) && (imm16 & 0x7000) == 0x7000) || (imm16 & 0xF000) == 0);
    u8 Rt = rt-1;
    u8 Rn = rn-1;
    
    int cond = ARM_COND_AL;
    int P = 1; // P=0 would write back (Rn=Rn+imm) which we don't want
    int U = !(imm16 >> 15);
    int W = 0; // W=1 would write back
    int imm12 = imm16 & 0xFFF;
    if(!U)
        imm12 = -imm12;
    int inst = BITS(cond, 4, 28) | BITS(0b010, 3, 25) | BITS(P, 1, 24)
        | BITS(U, 1, 23) | BITS(1, 1, 22) | BITS(W, 1, 21) | BITS(1, 1, 20) | BITS(Rn, 4, 16)
        | BITS(Rt, 4, 12) | BITS(imm12, 12, 0);
    // NOTE: Differs from str at bit 20, bit is 0 in str and 1 in ldr
    arm_emit4(builder, (u32)inst);
}
void arm_emit_ldrh(ARMBuilder* builder, int rt, int rn, i16 imm16) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/LDR--immediate--ARM-?lang=en
    ASSERT(rt > 0 && rt < ARM_REG_MAX);
    ASSERT(rn > 0 && rn < ARM_REG_MAX);
    // immediate can't be larger than 8-bits. it can be signed, not including the 12 bits
    ASSERT(((imm16 & 0x8000) && (imm16 & 0x7000) == 0x7000) || (imm16 & 0xF000) == 0);
    u8 Rt = rt-1;
    u8 Rn = rn-1;
    
    int cond = ARM_COND_AL;
    int P = 1; // P=0 would write back (Rn=Rn+imm) which we don't want
    int U = !(imm16 >> 15);
    int W = 0; // W=1 would write back
    int imm4h = (imm16 >> 4) & 0xF;
    int imm4l = imm16 & 0xF;
    if(!U)
        imm4h = -imm4h;
    int inst = BITS(cond, 4, 28) | BITS(0b000, 3, 25) | BITS(P, 1, 24)
        | BITS(U, 1, 23) | BITS(1, 1, 22) | BITS(W, 1, 21) | BITS(1, 1, 20) | BITS(Rn, 4, 16)
        | BITS(Rt, 4, 12) | BITS(imm4h, 4, 8) | BITS(0b1011, 4, 4) | BITS(imm4l, 4, 0);
    // NOTE: Differs from str at bit 20, bit is 0 in str and 1 in ldr
    arm_emit4(builder, (u32)inst);
}
void arm_emit_str(ARMBuilder* builder, int rt, int rn, i16 imm16) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/LDR--immediate--ARM-?lang=en
    ASSERT(rt > 0 && rt < ARM_REG_MAX);
    ASSERT(rn > 0 && rn < ARM_REG_MAX);
    // immediate can't be larger than 12-bits. it can be signed, not including the 12 bits
    ASSERT(((imm16 & 0x8000) && (imm16 & 0x7000) == 0x7000) || (imm16 & 0xF000) == 0);
    u8 Rt = rt-1;
    u8 Rn = rn-1;
    
    int cond = ARM_COND_AL;
    int P = 1; // P=0 would write back (Rn=Rn+imm) which we don't want
    int U = !(imm16 >> 15);
    int W = 0; // W=1 would write back
    int imm12 = imm16 & 0xFFF;
    if(!U)
        imm12 = -imm12;
    int inst = BITS(cond, 4, 28) | BITS(0b010, 3, 25) | BITS(P, 1, 24)
        | BITS(U, 1, 23) | BITS(W, 1, 21) | BITS(Rn, 4, 16)
        | BITS(Rt, 4, 12) | BITS(imm12, 12, 0);
    // NOTE: Differs from ldr at bit 20, bit is 0 in str and 1 in ldr
    arm_emit4(builder, (u32)inst);
}
void arm_emit_strh(ARMBuilder* builder, int rt, int rn, i16 imm16) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/LDR--immediate--ARM-?lang=en
    ASSERT(rt > 0 && rt < ARM_REG_MAX);
    ASSERT(rn > 0 && rn < ARM_REG_MAX);
    // immediate can't be larger than 8-bits. it can be signed, not including the 12 bits
    ASSERT(((imm16 & 0x8000) && (imm16 & 0x7000) == 0x7000) || (imm16 & 0xF000) == 0);
    u8 Rt = rt-1;
    u8 Rn = rn-1;
    
    int cond = ARM_COND_AL;
    int P = 1; // P=0 would write back (Rn=Rn+imm) which we don't want
    int U = !(imm16 >> 15);
    int W = 0; // W=1 would write back
    int imm4h = (imm16 >> 4) & 0xF;
    int imm4l = imm16 & 0xF;
    if(!U)
        imm4h = -imm4h;
    int inst = BITS(cond, 4, 28) | BITS(0b000, 3, 25) | BITS(P, 1, 24)
        | BITS(U, 1, 23) | BITS(1, 1, 22) | BITS(W, 1, 21) | BITS(0, 1, 20) | BITS(Rn, 4, 16)
        | BITS(Rt, 4, 12) | BITS(imm4h, 4, 8) | BITS(0b1011, 4, 4) | BITS(imm4l, 4, 0);
    // NOTE: Differs from str at bit 20, bit is 0 in str and 1 in ldr
    arm_emit4(builder, (u32)inst);
}

void arm_emit_strb(ARMBuilder* builder, int rt, int rn, i16 imm16) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/LDR--immediate--ARM-?lang=en
    ASSERT(rt > 0 && rt < ARM_REG_MAX);
    ASSERT(rn > 0 && rn < ARM_REG_MAX);
    // immediate can't be larger than 12-bits. it can be signed, not including the 12 bits
    ASSERT(((imm16 & 0x8000) && (imm16 & 0x7000) == 0x7000) || (imm16 & 0xF000) == 0);
    u8 Rt = rt-1;
    u8 Rn = rn-1;
    
    int cond = ARM_COND_AL;
    int P = 1; // P=0 would write back (Rn=Rn+imm) which we don't want
    int U = !(imm16 >> 15);
    int W = 0; // W=1 would write back
    int imm12 = imm16 & 0xFFF;
    if(!U)
        imm12 = -imm12;
    int inst = BITS(cond, 4, 28) | BITS(0b010, 3, 25) | BITS(P, 1, 24)
        | BITS(U, 1, 23) | BITS(1, 1, 22) | BITS(W, 1, 21) | BITS(0, 1, 20) | BITS(Rn, 4, 16)
        | BITS(Rt, 4, 12) | BITS(imm12, 12, 0);
    // NOTE: Differs from str at bit 20, bit is 0 in str and 1 in ldr
    arm_emit4(builder, (u32)inst);
}
void arm_emit_b(ARMBuilder* builder, int imm, int cond) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/B
    // TODO: double check these bit checks with maximum,minimum allowed immediates.
    ASSERT(((imm & 0x80000000) && (imm & 0x7F000000) == 0x7F000000) || (imm & 0xFF000000) == 0);
    
    int imm24 = imm & 0xFFFFFF;
    int inst = BITS(cond, 4, 28) | BITS(0b1010, 4, 24) | BITS(imm24, 24, 0);
    arm_emit4(builder, (u32)inst);
}
void arm_emit_bl(ARMBuilder* builder, int imm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/B
    // TODO: double check these bit checks with maximum,minimum allowed immediates.
    ASSERT(((imm & 0x80000000) && (imm & 0x7F000000) == 0x7F000000) || (imm & 0xFF000000) == 0);
    int cond = ARM_COND_AL;
    int imm24 = imm & 0xFFFFFF;
    int inst = BITS(cond, 4, 28) | BITS(0b1011, 4, 24) | BITS(imm24, 24, 0);
    arm_emit4(builder, (u32)inst);
}
void arm_emit_bl_rel(ARMBuilder* builder, u32* fixup_address) {
    // @TODO We want to put -2 for Linux ABI.
    //   For REL_ARM_ABS32 we want zero here (eabi freestanding).
    arm_emit_bl(builder, -2);
    // arm_emit_bl(builder, -8);
    *fixup_address = builder->function->code_len - 4;
}
void arm_emit_blx(ARMBuilder* builder, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/BLX--register-
    ASSERT(rm > 0 && rm < ARM_REG_MAX);
    u8 Rm = rm-1;
    int cond = ARM_COND_AL;
    int inst = BITS(cond, 4, 28) | BITS(0b00010010, 8, 20) 
        | BITS(0xFFF, 12, 8) | BITS(0b0011,4,4) | BITS(Rm,4,0);
    arm_emit4(builder, (u32)inst);
}
void arm_emit_bx(ARMBuilder* builder, int rm) {
    // https://developer.arm.com/documentation/ddi0406/c/Application-Level-Architecture/Instruction-Details/Alphabetical-list-of-instructions/BX?lang=en
    ASSERT(rm > 0 && rm < ARM_REG_MAX);
    u8 Rm = rm-1;
    int cond = ARM_COND_AL;
    int inst = BITS(cond, 4, 28) | BITS(0b00010010, 8, 20)
        | BITS(0xFFF, 12, 8) | BITS(0b0001, 4, 4) | BITS(Rm, 4, 0);
    arm_emit4(builder, (u32)inst);
}

// bool prepare_assembly(BytecodeASM& asmInst) {
//     using namespace engone;
    
//     #define SEND_ERROR() compiler->compile_stats.errors++;
    
//     // TODO: Use one inline assembly file per thread and reuse them.
//     //   bin path gets full of assembly files otherwise.
//     //   The only downside is that if there was a problem, the user can't take a look at
//     //   the assembly because it might have been overwritten so spamming assembly files will do for the time being.
//     std::string asm_file = "bin/inline_asm"+std::to_string(tinycode->index)+".s";
//     std::string obj_file = "bin/inline_asm"+std::to_string(tinycode->index)+".o";
//     auto file = engone::FileOpen(asm_file,FILE_CLEAR_AND_WRITE);
//     defer { if(file) engone::FileClose(file); };
//     if(!file) {
//         SEND_ERROR();
//         log::out << log::RED << "Could not create " << asm_file << "!\n";
//         return false;
//     }
//     const char* pretext = nullptr;
//     const char* posttext = nullptr;
//     int asm_line_offset = 0;
//     std::string cmd = "";
//     std::string assembler = "arm-none-eabi-as";
//     // We assume arm-none-eabi
//     pretext = ".text\n";
//     posttext = "\n"; // assembler complains about not having a newline so we add one here
//     asm_line_offset = 3;
//     cmd = assembler + " -o " + obj_file + " " + asm_file;
    
//     bool yes = engone::FileWrite(file, pretext, strlen(pretext));
//     ASSERT(yes);
//     char* asmText = bytecode->rawInlineAssembly._ptr + asmInst.start;
//     u32 asmLen = asmInst.end - asmInst.start;
//     yes = engone::FileWrite(file, asmText, asmLen);
//     ASSERT(yes);
//     yes = engone::FileWrite(file, posttext, strlen(posttext));
//     ASSERT(yes);

//     engone::FileClose(file);
//     file = {};

//     // TODO: Turn off logging from ml64? or at least pipe into somewhere other than stdout.
//     //  If ml64 failed then we do want the error messages.
//     // TODO: ml64 can compile multiple assembly files into multiple object files. Not sure how we
//     //    separate them out later. This is probably faster than doing one by one. Altough, be wary 
//     //    of command line character limit.
//     //  
//     auto asmLog = engone::FileOpen("bin/asm.log",FILE_CLEAR_AND_WRITE);
//     defer { if(asmLog) engone::FileClose(asmLog); };
    
//     int exitCode = 0;
//     yes = engone::StartProgram((char*)cmd.data(), PROGRAM_WAIT, &exitCode, nullptr, {}, asmLog, asmLog);
//     if(exitCode != 0 || !yes) {
//         u64 fileSize = engone::FileGetSize(asmLog);
//         if(fileSize != 0) {
//             engone::FileSetHead(asmLog, 0);
//             QuickArray<char> errorMessages{};
//             errorMessages.resize(fileSize);
            
//             yes = engone::FileRead(asmLog, errorMessages.data(), errorMessages.size());
//             ASSERT(yes);
//             if(yes) {
//                 // log::out << std::string(errorMessages.data(), errorMessages.size());
//                 ReformatAssemblerError(LINKER_GCC, asmInst, errorMessages, -asm_line_offset);
//             }
//         } else {
//             // If asmLog is empty then we probably misused it
//             // and assembler printed to the compiler's stdout.
//             // We print a message anyway in case the user just
//             // got "Compiler failed with 5 errors". Debugging that would be rough without this message.
//             log::out << log::RED << "Assembly error\n";
//         }
//         SEND_ERROR();
//         return false;
//     }
//     engone::FileClose(asmLog);
//     asmLog = {};

//     // TODO: DeconstructFile isn't optimized and we deconstruct symbols and segments we don't care about.
//     //  Write a specific function for just the text segment.
//     ASSERT(compiler->options->target == TARGET_ARM);
//     if(compiler->options->target == TARGET_ARM) {
//         // TODO: What about arch64?
//         auto objfile = FileELF::DeconstructFile(obj_file);
//         defer { FileELF::Destroy(objfile); };
//         if(!objfile) {
//             log::out << log::RED << "Could not find " << obj_file  << "!\n";
//             SEND_ERROR();
//             return false;
//         }
//         int textSection_index = objfile->sectionIndexByName(".text");
//         if(textSection_index == 0) {
//             log::out << log::RED << "Text section could not be found for the compiled inline assembly. Compiler bug?\n";
//             SEND_ERROR();
//             return false;
//         }
//         int relocations_count=0;
//         if(objfile->is_32bit) {
//             auto relocations = objfile->relaOfSection32(textSection_index, &relocations_count);
//         } else {
//             auto relocations = objfile->relaOfSection(textSection_index, &relocations_count);
//         }
//         if(relocations_count!=0){
//             log::out << log::RED << "Relocations are not supported in inline assembly.\n";
//             SEND_ERROR();
//             return false;
//         }
        
//         int textSize = 0;
//         const u8* textData = objfile->dataOfSection(textSection_index, &textSize);
//         ASSERT(textData);
        
//         // u8* ptr = objfile->_rawFileData + section->PointerToRawData;
//         // u32 len = section->SizeOfRawData;
//         // log::out << "Inline assembly "<<i << " size: "<<len<<"\n";
//         asmInst.iStart = bytecode->rawInstructions.used;
//         bytecode->rawInstructions.reserve(bytecode->rawInstructions.used + textSize);
//         memcpy(bytecode->rawInstructions._ptr + bytecode->rawInstructions.used, textData, textSize);
//         bytecode->rawInstructions.used += textSize;
//         asmInst.iEnd = bytecode->rawInstructions.used;
//     }
//     return true;
// }



const char* arm_register_names[] = {
    "INVALID", // ARM_REG_INVALID = 0,
    "r0",      // ARM_REG_R0,
    "r1",      // ARM_REG_R1,
    "r2",      // ARM_REG_R2,
    "r3",      // ARM_REG_R3,
    "r4",      // ARM_REG_R4,
    "r5",      // ARM_REG_R5,
    "r6",      // ARM_REG_R6,
    "r7",      // ARM_REG_R7,
    "r8",      // ARM_REG_R8,
    "r9",      // ARM_REG_R9,
    "r10",     // ARM_REG_R10,
    "fp",     // ARM_REG_R11,
    "ip",     // ARM_REG_R12,
    "sp",     // ARM_REG_R13,
    "lr",     // ARM_REG_R14,
    "pc",     // ARM_REG_R15,
};

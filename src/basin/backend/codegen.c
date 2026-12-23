#include "basin/backend/codegen.h"

#include "basin/core/driver.h"
#include "basin/frontend/ir.h"

#include "basin/backend/x86_gen.h"
#include "basin/backend/x86_defs.h"
#include "basin/backend/arm_gen.h"
#include "basin/backend/arm_defs.h"

#include "basin/frontend/ast.h"

#include "basin/logger.h"


typedef struct DataptrReloc {
    u32         pc_offset;
    u32         data_offset;
    IRSectionID data_section;
} DataptrReloc;

typedef struct CodeptrReloc {
    u32 pc_offset;
    u32 tinycode_index;
} CodeptrReloc;

DEF_ARRAY(DataptrReloc)
DEF_ARRAY(CodeptrReloc)


static CodegenResult validate_platform_options(const PlatformOptions* options);


typedef struct Instruction Instruction;
struct Instruction {
    // IROpcode opcode;
    IROpcode* base;
    int uses;
    
    union {
        struct {
            Instruction* output;
            Instruction* input0;
            Instruction* input1;
        };
        Instruction** inputs_outputs;
    };
};

typedef struct MachineDataObject {
    int machine_register;
    // int stack_offset;
} MachineDataObject;

typedef struct {
    Compilation* compilation;
    const IRFunction* ir_func;
    MachineFunction* machine_func;
    
    Instruction* reg_to_inst_mapping[256];

    Instruction* instructions;
    int instructions_len;
    int instructions_cap;

    Instruction** operands;
    int operands_len;
    int operands_cap;

    Instruction** inst_sequence;
    int inst_sequence_len;
    int inst_sequence_cap;

    MachineDataObject reg_to_machine_register[256];

    bool used_machine_registers[256];
    int max_machine_registers;

    // jmp_buf jump_state;
    // SourceLocation bad_location;
    // CLocation c_location;
    // char error_message[512];
    
    // // Zones for tracy are cleaned up when long jumping.
    // int zones_cap;
    // int zones_len;
    // TracyCZoneCtx* zones;
} CodegenContext;


#define PROFILE_START() TracyCZone(zone, 1)

#define PROFILE_END() TracyCZoneEnd(zone)


//###########################
//      PUBLIC FUNCTIONS
//###########################

void resolve_instruction_dependencies(CodegenContext* context);
void x86_generate(CodegenContext* context);
void arm_generate(CodegenContext* context);



CodegenResult codegen_generate_function(Compilation* compilation, const IRFunction* in_function, MachineFunction** out_function) {
    PROFILE_START();
    
    CodegenResult result = {};
    result.error_type = CODEGEN_SUCCESS;
    result.error_message = NULL;
    *out_function = NULL;

    // result = validate_platform_options(options);
    // if (result.error_type != CODEGEN_SUCCESS)
    //     return result;

    // switch(options->cpu_kind) {
    //     case CPU_x86_64:
    //         gen_x86();
    //     case CPU_ARMv6:
    //         gen_arm();
    // }

    // debug info to consider

    // whether it's entry point or not

    // nocheckin TODO: DO NOT HEAP ALLOC LIKE THIS, call allocator->heap_alloc
    
    
    CodegenContext _context = {};
    CodegenContext* context = &_context;
    context->compilation = compilation;
    context->ir_func = in_function;

    MachineFunction func = {};
    func.function_id = in_function->id;
    int index = atomic_array_push(&compilation->machine_program->functions, &func);
    context->machine_func = atomic_array_getptr(&compilation->machine_program->functions, index);

    resolve_instruction_dependencies(context);

    switch (compilation->target_arch) {
        case BASIN_TARGET_ARCH_x86_64: {
            x86_generate(context);
        } break;
        case BASIN_TARGET_ARCH_arm: {
            arm_generate(context);
        } break;
        default: ASSERT(false);
    }

    if (DUMP_INTERNAL_DATA()) {
        // @TODO Disassemble into instructions
        dump_hex(context->machine_func->code, context->machine_func->code_len, 12);
    }
    // on success do this
    *out_function = context->machine_func;
    PROFILE_END();
    return result;
}


//#############################
//     PRIVATE FUNCTIONS
//#############################ty

void reserve_code_sequence(CodegenContext* context) {
    if (context->inst_sequence_len + 1 >= context->inst_sequence_cap) {
        int new_cap = context->inst_sequence_cap*2 + 2560;
        // @TODO We need bucket array
        Instruction** new_insts = mem__allocate(new_cap * sizeof(Instruction*), context->inst_sequence);
        memset(&new_insts[context->inst_sequence_cap], 0, (new_cap - context->inst_sequence_cap) * sizeof(Instruction*));
        context->inst_sequence = new_insts;
        context->inst_sequence_cap = new_cap;
    }
}
Instruction* alloc_inst(CodegenContext* context) {
    if (context->instructions_len + 1 >= context->instructions_cap) {
        // @TODO We need bucket array
        int new_cap = context->instructions_cap*2 + 2560;
        Instruction* new_insts = mem__allocate(new_cap * sizeof(Instruction), context->instructions);
        memset(&new_insts[context->instructions_cap], 0, (new_cap - context->instructions_cap) * sizeof(Instruction));
        context->instructions = new_insts;
        context->instructions_cap = new_cap;
    }

    Instruction* inst = &context->instructions[context->instructions_len];
    context->instructions_len++;
    return inst;
}

Instruction** alloc_operands(CodegenContext* context, int count) {
    if (context->operands_len + count >= context->operands_cap) {
        // @TODO We need bucket array
        // @TODO We leak memory for previous IROperand array.
        //    We'll improve the 'Instruction' struct later so it's fine for now.
        //    I must explore the complexity before I know which layout to use.
        int new_cap = context->operands_cap*2 + count + 100;
        Instruction** new_operands = mem__allocate(new_cap * sizeof(Instruction*), NULL);
        memset(&new_operands[context->operands_cap], 0, (new_cap - context->operands_cap) * sizeof(Instruction*));
        context->operands = new_operands;
        context->operands_cap = new_cap;
        context->operands_len = 0;
    }

    Instruction** operands = &context->operands[context->operands_len];
    context->operands_len += count;
    return operands;
}

int alloc_machine_register(CodegenContext* context) {
    int found = -1;
    // for (int i=ARRAY_LENGTH(context->used_machine_registers)-1;i>=0;i--) {
    if (context->compilation->options->target_arch == BASIN_TARGET_ARCH_x86_64) {
        for (int i = context->max_machine_registers - 1; i >= 0; i--) {
            if (i == X64_REG_SP || i == X64_REG_BP)
                continue;
            // @NOCHECKIN These don't need to be here. We don't consider register's as volatile at them moment.
            if (i == X64_REG_A || i == X64_REG_C || i == X64_REG_D)
                continue;
            if (i == X64_REG_R8 || i == X64_REG_R9 || i == X64_REG_R10 || i == X64_REG_R11)
                continue;
            if (!context->used_machine_registers[i]) {
                found = i;
                break;
            }
        }
    } else {
        for (int i = context->max_machine_registers - 1; i >= 0; i--) {
            int mach_reg = i + 1;
            if ( mach_reg == ARM_REG_FP
              || mach_reg == ARM_REG_IP
              || mach_reg == ARM_REG_SP
              || mach_reg == ARM_REG_LR
              || mach_reg == ARM_REG_PC)
                continue;
            if (!context->used_machine_registers[i]) {
                found = i;
                break;
            }
        }
    }

    ASSERT(found != -1);
    context->used_machine_registers[found] = true;
    return found;
}

int alloc_specific_machine_register(CodegenContext* context, int reg) {
    ASSERT(!context->used_machine_registers[reg]);
    context->used_machine_registers[reg] = true;
    return reg;
}

void free_machine_register_from_ir_reg(CodegenContext* context, int ir_reg) {
    int machine_reg = context->reg_to_machine_register[ir_reg].machine_register;
    ASSERT(context->used_machine_registers[machine_reg]);
    context->used_machine_registers[machine_reg] = false;
}

void free_machine_register(CodegenContext* context, int machine_register) {
    ASSERT(context->used_machine_registers[machine_register]);
    context->used_machine_registers[machine_register] = false;
}

bool is_machine_register_free(CodegenContext* context, int reg) {
    return !context->used_machine_registers[reg];
}

void add_call_relocation(CodegenContext* context, int code_offset, IRFunction_id function_id) {
    MachineRelocation rel = {};
    rel.code_offset = code_offset;
    rel.type = RELOCATION_TYPE_FUNCTION;
    rel.function_id = function_id;
    array_push(&context->machine_func->relocations, &rel);
}

void add_object_relocation(CodegenContext* context, int code_offset, IRSectionID section_id, int value_offset) {
    MachineRelocation rel = {};
    rel.code_offset = code_offset;
    rel.type = RELOCATION_TYPE_DATA_OBJECT;
    rel.section_id = section_id;
    rel.value_offset= value_offset;
    array_push(&context->machine_func->relocations, &rel);
}


void resolve_instruction_dependencies(CodegenContext* context) {
    const IRFunction* ir = context->ir_func;
    MachineFunction* mac = context->machine_func;

    #define APPEND_INST() context->inst_sequence[context->inst_sequence_len++] = inst
    
    int head = 0;
    while (head < ir->code_len) {
        IROpcode* opcode = (IROpcode*)&ir->code[head];
        
        // @TODO Optimize, IR builder can keep a count on number of instructions, we can reserve that
        //    many because we'll never need more. This buffer can be kept per thread.
        reserve_code_sequence(context);
        
        switch(*opcode) {
            case IR_ADD:
            case IR_SUB:
            case IR_MUL:
            case IR_DIV:
            case IR_MOD: {
                IRInstruction_op3* irinst = (IRInstruction_op3*)opcode;
                Instruction* inst = alloc_inst(context);
                inst->base = (IROpcode*)irinst;
                inst->input0 = context->reg_to_inst_mapping[irinst->input0];
                inst->input1 = context->reg_to_inst_mapping[irinst->input1];
                inst->input0->uses++;
                inst->input1->uses++;
                
                context->reg_to_inst_mapping[irinst->output] = inst;
                head += sizeof(IRInstruction_op3);
                APPEND_INST();
            } break;
            case IR_LOAD: {
                IRInstruction_load* irinst = (IRInstruction_load*)opcode;
                Instruction* inst = alloc_inst(context);
                inst->base = (IROpcode*)irinst;
                inst->input0 = context->reg_to_inst_mapping[irinst->memory];
                inst->input0->uses++;
                
                context->reg_to_inst_mapping[irinst->output] = inst;
                head += sizeof(IRInstruction_load);
                APPEND_INST();
            } break;
            case IR_STORE: {
                IRInstruction_store* irinst = (IRInstruction_store*)opcode;
                Instruction* inst = alloc_inst(context);
                inst->base = (IROpcode*)irinst;
                inst->input0 = context->reg_to_inst_mapping[irinst->memory];
                inst->input1 = context->reg_to_inst_mapping[irinst->input];
                inst->input0->uses++;
                inst->input1->uses++;

                head += sizeof(IRInstruction_store);
                APPEND_INST();
            } break;
            case IR_CALL: {
                IRInstruction_call* irinst = (IRInstruction_call*)opcode;
                Instruction* inst = alloc_inst(context);
                inst->base = (IROpcode*)irinst;
                if (irinst->arg_count + irinst->ret_count > 0) {
                    inst->inputs_outputs = alloc_operands(context, irinst->arg_count + irinst->ret_count);
                    for (int i=0;i<irinst->arg_count;i++) {
                        int reg = CALL_GET_ARG(irinst, i);
                        inst->inputs_outputs[i] = context->reg_to_inst_mapping[reg];
                        inst->inputs_outputs[i]->uses++;
                    }
                    for (int i=0;i<irinst->ret_count;i++) {
                        int reg = CALL_GET_RET_VALUE(irinst, i);
                        context->reg_to_inst_mapping[reg] = inst;
                    }
                }
                
                head += sizeof(IRInstruction_call) + irinst->arg_count + irinst->ret_count;
                APPEND_INST();
            } break;
            case IR_IMM8:
            case IR_IMM16:
            case IR_IMM32:
            case IR_IMM64: {
                IRInstruction_imm8* irinst = (IRInstruction_imm8*)opcode;
                Instruction* inst = alloc_inst(context);
                inst->base = (IROpcode*)irinst;
                
                context->reg_to_inst_mapping[irinst->output] = inst;
                if (*opcode == IR_IMM8) {
                    head += sizeof(IRInstruction_imm8);
                } else if (*opcode == IR_IMM16) {
                    head += sizeof(IRInstruction_imm16);
                } else if (*opcode == IR_IMM32) {
                    head += sizeof(IRInstruction_imm32);
                } else if (*opcode == IR_IMM64) {
                    head += sizeof(IRInstruction_imm64);
                } else ASSERT(false);
                APPEND_INST();
            } break;
            case IR_ADDRESS_OF_VARIABLE: {
                IRInstruction_address_of_variable* irinst = (IRInstruction_address_of_variable*)opcode;
                Instruction* inst = alloc_inst(context);
                inst->base = (IROpcode*)irinst;
                
                context->reg_to_inst_mapping[irinst->output] = inst;
                head += sizeof(IRInstruction_address_of_variable);
                APPEND_INST();
            } break;
            case IR_RET: {
                IRInstruction_ret* irinst = (IRInstruction_ret*)opcode;
                Instruction* inst = alloc_inst(context);
                inst->base = (IROpcode*)irinst;
                if (irinst->ret_count > 0) {
                    inst->inputs_outputs = alloc_operands(context, irinst->ret_count);
                    for (int i=0;i<irinst->ret_count;i++) {
                        inst->inputs_outputs[i] = context->reg_to_inst_mapping[irinst->operands[i]];
                        inst->inputs_outputs[i]->uses++;
                    }
                }
                
                head += sizeof(IRInstruction_ret) + irinst->ret_count;
                APPEND_INST();
            } break;
            default: {
                ASSERT(false);
            }
        }
    }
    #undef APPEND_INST

    // @TODO return failure.
}

void x86_generate(CodegenContext* context) {
    PROFILE_START();
    const IRFunction* ir = context->ir_func;
    MachineFunction* mac = context->machine_func;

    /*
    
        var_addr r1, [.stack + 4]
            lea rax, [rsp + 4]
        imm r2, 7
            mov ecx, 7
        var_addr r3, [.rodata + 0]
            lea rdx, [.rodata + 0]
            RELOCATION .rodata
        store [r1 + 0], r3
            mov [rax], rdx
        store [r1 + 8], r2
            mov [rax + 8], ecx
        imm r1, 1
            mov eax, 1
        var_addr r2, [.stack + 16]
        load r2, [r2 + 6]
        var_addr r3, [.stack + 16]
        load r3, [r3 + 6]
        call main, r1, r2, r3 -> r4
        imm r5, 5
        ret r5
    */


    CallingConvention callingConvention;

    if (context->compilation->target_os == BASIN_TARGET_OS_windows && context->compilation->target_arch == BASIN_TARGET_ARCH_x86_64) {
        callingConvention = CALLING_CONVENTION_winx64;
    } else if (context->compilation->target_os == BASIN_TARGET_OS_linux) {
        callingConvention = CALLING_CONVENTION_sysv;
    } else {
        ASSERT(false);
    }


    // 
    // Compute register allocations
    // 

    /*
        Complexities to deal with:
        - Running out of x86 registers. Store stuff that should have been in registers on stack.
        - Branching. Do we optimize and keep values in registers before and after branching of a for loop?
        - Function calls. Non volatile registers.
    */

    MachineBuilder _builder = {};
    MachineBuilder* builder = &_builder;
    builder_attach_function(builder, context->machine_func);

    X86ModeFlags pointerMode = 0;
    X86ModeFlags defaultMode = 0;
    switch (context->compilation->target_arch) {
        case BASIN_TARGET_ARCH_x86_64: {
            builder->pointer_size = 8;
            context->max_machine_registers = 16;
            pointerMode = X86_REG_SIZE_8;
            defaultMode = X86_REG_SIZE_8;
        } break;
        // @TODO 32-bit x86
        default: ASSERT(false);
    }

    

    //
    // Prelude
    //
    int extraFrameSize = 64; // @TODO +64 to make temporary space for extra arguments and temporary values. We shouldn't hardcode it.
    int frameSize = context->ir_func->frame_size + extraFrameSize; 
    ASSERT((frameSize & 15) == 0); // Must be 16-byte aligned

    int start_of_locals = extraFrameSize;


    // @TODO If the function is process entry point on Linux then it is already 16-byte aligned.
    //   We therefore need to add +8 to frame size. Or don't push RBP but we want RBP so can't do that.
    //   '_start' needs +8. 'main' does not unless main is set to be entry point and c runtime isn't used.
    
    // @OPTIMIZE_OUTPUT  When possible omit RBP. RSP can fulfill it's use cases. We get some problems
    //   with debug info, exception and unwinding. However DWARF has good support for describing stack layout with OPs
    //   and our language doesn't have exceptions or unwinding. It may be problematic with stack traces though?
    //   stack traces could read DWARF do no? Also does PDB have similar support to omit RBP as PDB, probably?
    //   To allow omission of RBP we will only use RSP in the codegen.

    x86_emit_push(builder, X64_REG_BP);
    x86_emit_sub_imm(builder, X64_REG_SP, frameSize);
    x86_emit_mov(builder, X64_REG_BP, X64_REG_SP, pointerMode);
    // @TODO We should fixup frame size when done with codegen. In the loop below we may need bigger stack for temporary values or big stack for arguments.
    //   Since we don't know in advance we would fixup frame size afterwards.

    #define EPILOG() do {                                  \
        x86_emit_add_imm(builder, X64_REG_SP, frameSize);  \
        x86_emit_pop(builder, X64_REG_BP);                 \
        } while(false);

    for (int inst_index=0;inst_index<context->inst_sequence_len;inst_index++) {
        Instruction* inst = context->inst_sequence[inst_index];

        switch (*inst->base) {
            case IR_ADD:
            case IR_SUB:
            case IR_MUL:
            case IR_DIV:
            case IR_MOD: {
                IRInstruction_op3* ir_inst = (IRInstruction_op3*)inst->base;
                
                int machine_in0 = context->reg_to_machine_register[ir_inst->input0].machine_register;
                int machine_in1 = context->reg_to_machine_register[ir_inst->input1].machine_register;

                inst->input0->uses--;
                inst->input1->uses--;

                int op0,op1;
                if (inst->input0->uses == 0) {
                    int machine_out = machine_in0;
                    
                    if (inst->input1->uses == 0) {
                        free_machine_register_from_ir_reg(context, ir_inst->input1);
                    }

                    context->reg_to_machine_register[ir_inst->output].machine_register = machine_out;
                    op0 = machine_out;
                    op1 = machine_in1;
                    // x86_emit_add(builder, machine_out, machine_in1);
                } else if (inst->input1->uses == 0) {
                    int machine_out = machine_in1;
                    
                    // free_machine_register_from_ir_reg(context, ir_inst->input1);
                    // alloc_specific_machine_register(context, machine_out);
                    context->reg_to_machine_register[ir_inst->output].machine_register = machine_out;
    
                    op0 = machine_out;
                    op1 = machine_in0;
                    // x86_emit_add(builder, machine_out, machine_in0);
                } else {
                    int machine_out = alloc_machine_register(context);
                    context->reg_to_machine_register[ir_inst->output].machine_register = machine_out;
    
                    x86_emit_mov(builder, machine_out, machine_in0, defaultMode);
                    op0 = machine_out;
                    op1 = machine_in1;
                    // x86_emit_add(builder, machine_out, machine_in1);
                    
                }

                switch (*inst->base) {
                    case IR_ADD: x86_emit_add(builder, op0, op1); break;
                    case IR_SUB: x86_emit_sub(builder, op0, op1); break;
                    case IR_MUL: x86_emit_imul(builder, op0, op1); break;
                    case IR_DIV: {
                        int extraReg = alloc_specific_machine_register(context, X64_REG_A);
                        int extraReg2 = alloc_specific_machine_register(context, X64_REG_D);
                        x86_emit_mov(builder, extraReg, op0, defaultMode);
                        x86_emit_cdq(builder, X64_REG_A, X64_REG_A);
                        x86_emit_idiv(builder, extraReg, op1);
                        x86_emit_mov(builder, op0, extraReg, defaultMode);
                        free_machine_register(context, extraReg);
                        free_machine_register(context, extraReg2);
                    } break;
                    case IR_MOD: {
                        int extraReg = alloc_specific_machine_register(context, X64_REG_A);
                        int extraReg2 = alloc_specific_machine_register(context, X64_REG_D);
                        x86_emit_mov(builder, extraReg, op0, defaultMode);
                        x86_emit_cdq(builder, X64_REG_A, X64_REG_A);
                        x86_emit_idiv(builder, extraReg, op1);
                        x86_emit_mov(builder, op0, extraReg2, defaultMode);
                        free_machine_register(context, extraReg);
                        free_machine_register(context, extraReg2);
                    } break;
                    default: ASSERT(false);
                }
                
            } break;
            case IR_ADDRESS_OF_VARIABLE: {
                IRInstruction_address_of_variable* ir_inst = (IRInstruction_address_of_variable*)inst->base;
                
                if (ir_inst->section == SECTION_ID_STACK) {
                    int machine_reg = alloc_machine_register(context);
                    context->reg_to_machine_register[ir_inst->output].machine_register = machine_reg;

                    x86_emit_lea(builder, machine_reg, X64_REG_SP, ir_inst->offset + extraFrameSize);

                } else {
                    int machine_reg = alloc_machine_register(context);
                    context->reg_to_machine_register[ir_inst->output].machine_register = machine_reg;

                    u32 fixup_address;
                    x86_emit_lea_rip(builder, machine_reg, &fixup_address);
                    
                    add_object_relocation(context, fixup_address, ir_inst->section, ir_inst->offset);
                    // debug("  %04x: lea reg%d, [rip+?] (requires relocation)\n", fixup_address, machine_reg);
                }
            } break;
            case IR_IMM8:
            case IR_IMM16:
            case IR_IMM32:
            case IR_IMM64: {
                IRInstruction_imm8* ir_inst = (IRInstruction_imm8*)inst->base;
                IRInstruction_imm16* ir_inst16 = (IRInstruction_imm16*)inst->base;
                IRInstruction_imm32* ir_inst32 = (IRInstruction_imm32*)inst->base;
                IRInstruction_imm64* ir_inst64 = (IRInstruction_imm64*)inst->base;
                
                // @TODO How do we know when we are done with the register?
                //   We have limited machine registers and must free them.
                //   If we need to keep the register values then we put onto the stack
                //   until we need them again. To be efficient we should put the register
                //   that is used 7 instructions from now rather than registers that are used
                //   in the next 3. How to calculate register usage like this?
                //   What about jumps, basic blocks, and function calls?

                int machine_reg = alloc_machine_register(context);
                context->reg_to_machine_register[ir_inst->output].machine_register = machine_reg;

                int byte_size = BYTE_SIZE_OF_IR_TYPE(ir_inst->type);
                
                // @NOCHECKIN How to handle floats.

                switch (*inst->base) {
                    case IR_IMM8: {
                        ASSERT(byte_size >= 1);
                        if (IR_TYPE_IS_SIGNED(ir_inst->type)) {
                            x86_emit_imm32_signext(builder, machine_reg, (i32)ir_inst->immediate);
                         } else if (IR_TYPE_IS_UNSIGNED(ir_inst->type)) {
                            x86_emit_imm32_zeroext(builder, machine_reg, (u32)(u8)ir_inst->immediate);
                         } else {
                            ASSERT(false);
                         }
                    } break;
                    case IR_IMM16: {
                        ASSERT(byte_size >= 2);
                        if (IR_TYPE_IS_SIGNED(ir_inst->type)) {
                            x86_emit_imm32_signext(builder, machine_reg, (i32)ir_inst16->immediate);
                         } else if (IR_TYPE_IS_UNSIGNED(ir_inst->type)) {
                            x86_emit_imm32_zeroext(builder, machine_reg, (u32)(u16)ir_inst16->immediate);
                         } else {
                            ASSERT(false);
                         }
                    } break;
                    case IR_IMM32: {
                        ASSERT((IR_TYPE_IS_FLOAT(ir_inst->type) && byte_size == 4) ||
                            (!IR_TYPE_IS_FLOAT(ir_inst->type) && byte_size >= 4));
                         if (IR_TYPE_IS_SIGNED(ir_inst->type)) {
                            x86_emit_imm32_signext(builder, machine_reg, ir_inst32->immediate);
                         } else if (IR_TYPE_IS_UNSIGNED(ir_inst->type)) {
                            x86_emit_imm32_zeroext(builder, machine_reg, ir_inst32->immediate);
                         } else {
                            ASSERT(false);
                         }
                    } break;
                    case IR_IMM64: {
                        ASSERT(byte_size == 8);
                        x86_emit_imm64(builder, machine_reg, ir_inst64->immediate);
                    } break;
                }
            } break;
            case IR_LOAD: {
                IRInstruction_load* ir_inst = (IRInstruction_load*)inst->base;
                
                inst->input0->uses--;
                ASSERT(inst->input0->uses >= 0);
                if (inst->input0->uses == 0) {
                    free_machine_register_from_ir_reg(context, ir_inst->memory);
                }

                int machine_reg = alloc_machine_register(context);
                context->reg_to_machine_register[ir_inst->output].machine_register = machine_reg;
                int machine_mem_reg = context->reg_to_machine_register[ir_inst->memory].machine_register;



                x86_emit_load(builder, machine_reg, machine_mem_reg, ir_inst->displacement);
            } break;
            case IR_STORE: {
                IRInstruction_store* ir_inst = (IRInstruction_store*)inst->base;
                
                int machine_src_reg = context->reg_to_machine_register[ir_inst->input].machine_register;
                int machine_mem_reg = context->reg_to_machine_register[ir_inst->memory].machine_register;

                inst->input0->uses--;
                ASSERT(inst->input0->uses >= 0);
                if (inst->input0->uses == 0) {
                    free_machine_register_from_ir_reg(context, ir_inst->memory);
                }
                inst->input1->uses--;
                ASSERT(inst->input1->uses >= 0);
                if (inst->input1->uses == 0) {
                    free_machine_register_from_ir_reg(context, ir_inst->input);
                }

                x86_emit_store(builder, machine_src_reg, machine_mem_reg, ir_inst->displacement);
            } break;
            case IR_CALL: {
                IRInstruction_call* ir_inst = (IRInstruction_call*)inst->base;
                IRFunction* callee = atomic_array_getptr(&context->compilation->program->functions, ir_inst->function_id);

                // @TODO We should get callingConvention from IRFunction.
                //   If it is specified as host then we use ABI.
                //   If the ABI is host then we use the operating systems ABI.
                //   If OS is host then we use the ABI of the OS when compiling.
                
                ASSERT(ir_inst->ret_count <= 1);
                // ASSERT(ir_inst->arg_count <= 4);  // check if we don't support args on stack
                ASSERT(ir_inst->arg_count <= 8); // we hardcode 64 bytes of extra stack at the start.

                // @IMPORTANT THIS code is SO FLAWED that a light feather will break it if it were ice.

                // @TODO Save used volatile registers (EAX...) to stack
                //   Only those that aren't freed after they have been used as arguments.
                // CALLING_CONVENTION_winx64
                // CALLING_CONVENTION_sysv

                int* table = NULL;
                int from_table[8] = {};
                int first_args = 0;
                int max_regs = 0;
                int extra_space = 0;


                int table_msx64[] = {
                    X64_REG_C,
                    X64_REG_D,
                    X64_REG_R8,
                    X64_REG_R9,
                };
                int table_sysv[] = {
                    X64_REG_DI,
                    X64_REG_SI,
                    X64_REG_D,
                    X64_REG_C,
                    X64_REG_R8,
                    X64_REG_R9,
                };

                switch (callingConvention) {
                    case CALLING_CONVENTION_winx64: {
                        table = table_msx64;
                        max_regs = 4;
                        extra_space = 32;
                    } break;
                    case CALLING_CONVENTION_sysv: {
                        table = table_sysv;
                        max_regs = 6;
                        extra_space = 0;
                    } break;
                    default: ASSERT(false);
                }

                first_args = ir_inst->arg_count <= max_regs ? ir_inst->arg_count : max_regs;

                int temp_reg = X64_REG_R15;
                // ASSERT(is_machine_register_free(context, temp_reg));


                for (int i=0;i<first_args;i++) {
                    int ir_reg = CALL_GET_ARG(ir_inst, i);
                    int machine_reg = context->reg_to_machine_register[ir_reg].machine_register;
                    from_table[i] = machine_reg;
                }

                // @TODO We need to implement Artificial Registers like we had in BTB's codegen.
                //    Artificial registers represents a lifetime of a value in a register.

                // @OPTIMIZE_OUTPUT  The instruction that puts stuff in a register could put it directly onto argument stack.
                //     May be efficient in some situations?
                const int REGISTER_SIZE = builder->pointer_size;
                for (int i=max_regs;i<ir_inst->arg_count;i++) {
                    int ir_reg = CALL_GET_ARG(ir_inst, i);
                    int machine_reg = context->reg_to_machine_register[ir_reg].machine_register;
                    x86_emit_store(builder, machine_reg, X64_REG_SP, extra_space + (i-max_regs) * REGISTER_SIZE);

                    inst->inputs_outputs[i]->uses--;
                    ASSERT(inst->inputs_outputs[i]->uses >= 0);
                    if (inst->inputs_outputs[i]->uses == 0) {
                        free_machine_register_from_ir_reg(context, ir_reg);
                    }
                }


                for (int i=first_args-1;i>=0;i--) {
                    int ir_reg = CALL_GET_ARG(ir_inst, i);
                    int machine_reg = from_table[i];

                    if (table[i] != machine_reg) {
                    //     // The from_table and this loop makes sure we don't mix argument registers and loose values.
                    //     // when moving them around.
                    //     for (int j=i + 1;j<ir_inst->arg_count;j++) {
                    //         int inner = from_table[j];
                    //         if (table[i] == inner) {
                    //             // @TODO AAAAAAAAAHHHHHHHHHH this only solves one move, if the in arg registers and convention table
                    //             // are reversed from each other then it wont work!
                    //             x86_emit_mov(builder, temp_reg, inner);
                    //             from_table[j] = temp_reg;
                    //             break;
                    //         }
                    //     }

                    //     // @TODO We are potentially overwriting used registers which is why we need to save used volatile registers.
                        x86_emit_mov(builder, table[i], machine_reg, defaultMode);
                    }


                    inst->inputs_outputs[i]->uses--;
                    ASSERT(inst->inputs_outputs[i]->uses >= 0);
                    if (inst->inputs_outputs[i]->uses == 0) {
                        free_machine_register_from_ir_reg(context, ir_reg);
                    }
                }

        

                // @TODO Depending on function_id we emit direct or indirect call.
                u32 fixup_address;
                x86_emit_call_rel(builder, &fixup_address);
                // debug("  %04x: call %s (requires relocation)\n", fixup_address, callee->name.ptr);

                add_call_relocation(context, fixup_address, ir_inst->function_id);
                
                if (ir_inst->ret_count > 0) {
                    int reg;
                    if (is_machine_register_free(context, X64_REG_A)) {
                        // Prefer to allocate EAX register.
                        reg = alloc_specific_machine_register(context, X64_REG_A);
                    } else {
                        // Otherwise move EAX to allocated register.
                        reg = alloc_machine_register(context);
                        x86_emit_mov(builder, reg, X64_REG_A, defaultMode);
                    }
                    int ir_reg = CALL_GET_RET_VALUE(ir_inst, 0);
                    context->reg_to_machine_register[ir_reg].machine_register = reg;
                }

                // @TODO Restore used volatile registers (EAX...) from stack

            } break;
            case IR_RET: {
                IRInstruction_ret* ir_inst = (IRInstruction_ret*)inst->base;
                
                // @TODO Do stuff based on function's calling convention.
                //    Pretty much all calling convention return value in EAX but want
                //    something here that shows that we have thought about it.

                if (ir_inst->ret_count == 0) {
                    // nothing
                } else if (ir_inst->ret_count == 1) {
                    inst->inputs_outputs[0]->uses--;
                    ASSERT(inst->inputs_outputs[0]->uses >= 0);
                    if (inst->inputs_outputs[0]->uses == 0) {
                        free_machine_register_from_ir_reg(context, ir_inst->operands[0]);
                    }
                    
                    int machine_reg = context->reg_to_machine_register[ir_inst->operands[0]].machine_register;

                    if (X64_REG_A != machine_reg) {
                        // @TODO Optimize register allocation so that we'll put it in register EAX and don't need this move, most of the time.
                        x86_emit_mov(builder, X64_REG_A, machine_reg, defaultMode);
                    }
                } else {
                    ASSERT((false, "x86 gen can't handle multiple return values"));
                }

                EPILOG();
                
                x86_emit_ret(builder);
            } break;
        }

    }

    // Make sure we end with a return
    if (builder->buffer[builder->buffer_len-1] != OPCODE_RET) {
        EPILOG();
        x86_emit_ret(builder);
    }


    //
    // Code generation
    // 

    // optimization

    // register allocation

    // reuse patterns for x86, ARM, powerpc, RISC V, arduino arch
    
    PROFILE_END();
}


void arm_generate(CodegenContext* context) {

    PROFILE_START();
    const IRFunction* ir = context->ir_func;
    MachineFunction* mac = context->machine_func;

    BasinTargetArch target_arch = determine_arch(context->compilation->options);
    BasinTargetOS target_os = determine_os(context->compilation->options);

    // CallingConvention callingConvention;
    // if (target_os == BASIN_TARGET_OS_linux) {
    //     callingConvention = CALLING_CONVENTION_eabi;
    // } else {
    //     ASSERT(false);
    // }

    MachineBuilder _builder = {};
    MachineBuilder* builder = &_builder;
    builder_attach_function(builder, context->machine_func);
    switch (target_arch) {
        case BASIN_TARGET_ARCH_arm: {
            builder->pointer_size = 4;
            context->max_machine_registers = 16;
        } break;
        default: ASSERT(false);
    }

    //
    // Prelude
    //
    int extraFrameSize = 64; // @TODO +64 to make temporary space for extra arguments and temporary values. We shouldn't hardcode it.
    int frameSize = context->ir_func->frame_size + extraFrameSize; 
    ASSERT((frameSize & 15) == 0); // Must be 16-byte aligned


    Array_DataptrReloc dataptr_relocs = {};
    Array_CodeptrReloc codeptr_relocs = {};

    arm_emit_push_fp_lr(builder);
    arm_emit_sub_imm(builder, ARM_REG_SP, ARM_REG_SP, frameSize);
    arm_emit_mov(builder, ARM_REG_FP, ARM_REG_SP);
    
    #undef EPILOG
    #define EPILOG() do {                                         \
        arm_emit_add_imm(builder, ARM_REG_SP, ARM_REG_SP, frameSize, ARM_COND_AL); \
        arm_emit_pop_fp_lr(builder);                                  \
        arm_emit_bx(builder, ARM_REG_LR);                             \
        } while(0);

    bool ends_with_return = false;
    for (int inst_index=0;inst_index<context->inst_sequence_len;inst_index++) {
        Instruction* inst = context->inst_sequence[inst_index];

        switch (*inst->base) {
            case IR_ADD:
            case IR_SUB:
            case IR_MUL:
            case IR_DIV:
            case IR_MOD: {
                IRInstruction_op3* ir_inst = (IRInstruction_op3*)inst->base;
                
                int machine_in0 = context->reg_to_machine_register[ir_inst->input0].machine_register;
                int machine_in1 = context->reg_to_machine_register[ir_inst->input1].machine_register;

                inst->input0->uses--;
                inst->input1->uses--;

                int op0, op1, op2;
                if (inst->input0->uses == 0) {
                    int machine_out = machine_in0;
                    
                    if (inst->input1->uses == 0) {
                        free_machine_register_from_ir_reg(context, ir_inst->input1);
                    }

                    context->reg_to_machine_register[ir_inst->output].machine_register = machine_out;
                    op0 = machine_out;
                    op1 = machine_in0;
                    op2 = machine_in1;
                } else if (inst->input1->uses == 0) {
                    int machine_out = machine_in1;
                    
                    context->reg_to_machine_register[ir_inst->output].machine_register = machine_out;
    
                    op0 = machine_out;
                    op1 = machine_in0;
                    op2 = machine_in1;
                } else {
                    int machine_out = alloc_machine_register(context);
                    context->reg_to_machine_register[ir_inst->output].machine_register = machine_out;
    
                    op0 = machine_out;
                    op1 = machine_in0;
                    op2 = machine_in1;
                }

                switch (*inst->base) {
                    case IR_ADD: arm_emit_add(builder, op0, op1, op2); break;
                    case IR_SUB: arm_emit_sub(builder, op0, op1, op2); break;
                    case IR_MUL: {
                        arm_emit_mul(builder, op0, op1, op2);
                        // arm_emit_smull(builder, op0, temp_reg, op1, op2);
                        // int temp_reg = alloc_machine_register(context);
                        // free_machine_register(context, temp_reg);
                    } break;
                    case IR_DIV: arm_emit_sdiv(builder,  op0, op1, op2); break;
                    case IR_MOD: {
                        int maybe_temp_reg = op0;
                        if (op0 == op1 || op0 == op2) {
                            maybe_temp_reg = alloc_machine_register(context);
                        }

                        arm_emit_sdiv(builder, maybe_temp_reg, op1, op2);
                        arm_emit_mul(builder, maybe_temp_reg, maybe_temp_reg, op2);
                        arm_emit_sub(builder, op0, op1, maybe_temp_reg);

                        if (maybe_temp_reg != op0) {
                            free_machine_register(context, maybe_temp_reg);
                        }
                    } break;
                    default: ASSERT(false);
                }

            } break;
            case IR_ADDRESS_OF_VARIABLE: {
                IRInstruction_address_of_variable* ir_inst = (IRInstruction_address_of_variable*)inst->base;
                
                if (ir_inst->section == SECTION_ID_STACK) {
                    int machine_reg = alloc_machine_register(context);
                    context->reg_to_machine_register[ir_inst->output].machine_register = machine_reg;

                    arm_emit_add_imm(builder, machine_reg, ARM_REG_SP, ir_inst->offset + extraFrameSize, ARM_COND_AL);
                } else {
                    int machine_reg = alloc_machine_register(context);
                    context->reg_to_machine_register[ir_inst->output].machine_register = machine_reg;

                    u32 fixup_address;
                    arm_emit_ldr_pc(builder, machine_reg, &fixup_address);
                    // @TODO This differs depending on ABI, static binary or not.
                    arm_emit_add(builder, machine_reg, ARM_REG_PC, machine_reg);
                    
                    DataptrReloc rel = {};
                    rel.pc_offset = fixup_address;
                    rel.data_section = ir_inst->section;
                    rel.data_offset = ir_inst->offset;
                    array_push(&dataptr_relocs, &rel);
                    
                    // debug("  %04x: lea reg%d, [rip+?] (requires relocation)\n", fixup_address, machine_reg);
                }
            } break;
            case IR_IMM8:
            case IR_IMM16:
            case IR_IMM32:
            case IR_IMM64: {
                IRInstruction_imm8* ir_inst = (IRInstruction_imm8*)inst->base;
                IRInstruction_imm16* ir_inst16 = (IRInstruction_imm16*)inst->base;
                IRInstruction_imm32* ir_inst32 = (IRInstruction_imm32*)inst->base;
                IRInstruction_imm64* ir_inst64 = (IRInstruction_imm64*)inst->base;
                
                // @TODO How do we know when we are done with the register?
                //   We have limited machine registers and must free them.
                //   If we need to keep the register values then we put onto the stack
                //   until we need them again. To be efficient we should put the register
                //   that is used 7 instructions from now rather than registers that are used
                //   in the next 3. How to calculate register usage like this?
                //   What about jumps, basic blocks, and function calls?

                int machine_reg = alloc_machine_register(context);
                context->reg_to_machine_register[ir_inst->output].machine_register = machine_reg;

                int byte_size = BYTE_SIZE_OF_IR_TYPE(ir_inst->type);
                
                // @NOCHECKIN How to handle floats.

                int imm;
                switch (*inst->base) {
                    case IR_IMM8: {
                        ASSERT(byte_size >= 1);
                        imm = (i32)ir_inst->immediate;
                    } break;
                    case IR_IMM16: {
                        imm = (i32)ir_inst16->immediate;
                    } break;
                    case IR_IMM32: {
                        imm = (i32)ir_inst32->immediate;
                    } break;
                    case IR_IMM64: {
                        imm = (i32)ir_inst64->immediate;
                    } break;
                    default: ASSERT(false);
                }

                arm_emit_movw(builder, machine_reg, imm & 0xFFFF, ARM_COND_AL);
                if((imm >> 16) != 0) {
                    arm_emit_movt(builder, machine_reg, imm >> 16);
                }

                // switch (*inst->base) {
                //     case IR_IMM8: {
                //         ASSERT(byte_size >= 1);
                //         if (IR_TYPE_IS_SIGNED(ir_inst->type)) {
                //             x86_emit_imm32_signext(builder, machine_reg, (i32)ir_inst->immediate);
                //          } else if (IR_TYPE_IS_UNSIGNED(ir_inst->type)) {
                //             x86_emit_imm32_zeroext(builder, machine_reg, (u32)(u8)ir_inst->immediate);
                //          } else {
                //             ASSERT(false);
                //          }
                //     } break;
                //     case IR_IMM16: {
                //         ASSERT(byte_size >= 2);
                //         if (IR_TYPE_IS_SIGNED(ir_inst->type)) {
                //             x86_emit_imm32_signext(builder, machine_reg, (i32)ir_inst16->immediate);
                //          } else if (IR_TYPE_IS_UNSIGNED(ir_inst->type)) {
                //             x86_emit_imm32_zeroext(builder, machine_reg, (u32)(u16)ir_inst16->immediate);
                //          } else {
                //             ASSERT(false);
                //          }
                //     } break;
                //     case IR_IMM32: {
                //         ASSERT((IR_TYPE_IS_FLOAT(ir_inst->type) && byte_size == 4) ||
                //             (!IR_TYPE_IS_FLOAT(ir_inst->type) && byte_size >= 4));
                //          if (IR_TYPE_IS_SIGNED(ir_inst->type)) {
                //             x86_emit_imm32_signext(builder, machine_reg, ir_inst32->immediate);
                //          } else if (IR_TYPE_IS_UNSIGNED(ir_inst->type)) {
                //             x86_emit_imm32_zeroext(builder, machine_reg, ir_inst32->immediate);
                //          } else {
                //             ASSERT(false);
                //          }
                //     } break;
                //     case IR_IMM64: {
                //         ASSERT(byte_size == 8);
                //         x86_emit_imm64(builder, machine_reg, ir_inst64->immediate);
                //     } break;
                // }
            } break;
            case IR_LOAD: {
                IRInstruction_load* ir_inst = (IRInstruction_load*)inst->base;
                
                inst->input0->uses--;
                ASSERT(inst->input0->uses >= 0);
                if (inst->input0->uses == 0) {
                    free_machine_register_from_ir_reg(context, ir_inst->memory);
                }

                int machine_reg = alloc_machine_register(context);
                context->reg_to_machine_register[ir_inst->output].machine_register = machine_reg;
                int machine_mem_reg = context->reg_to_machine_register[ir_inst->memory].machine_register;

                arm_emit_ldr(builder, machine_reg, machine_mem_reg, ir_inst->displacement);
            } break;
            case IR_STORE: {
                IRInstruction_store* ir_inst = (IRInstruction_store*)inst->base;
                
                int machine_src_reg = context->reg_to_machine_register[ir_inst->input].machine_register;
                int machine_mem_reg = context->reg_to_machine_register[ir_inst->memory].machine_register;

                inst->input0->uses--;
                ASSERT(inst->input0->uses >= 0);
                if (inst->input0->uses == 0) {
                    free_machine_register_from_ir_reg(context, ir_inst->memory);
                }
                inst->input1->uses--;
                ASSERT(inst->input1->uses >= 0);
                if (inst->input1->uses == 0) {
                    free_machine_register_from_ir_reg(context, ir_inst->input);
                }

                arm_emit_str(builder, machine_src_reg, machine_mem_reg, ir_inst->displacement);
            } break;
            case IR_CALL: {
                IRInstruction_call* ir_inst = (IRInstruction_call*)inst->base;
                IRFunction* callee = atomic_array_getptr(&context->compilation->program->functions, ir_inst->function_id);

                // @TODO We should get callingConvention from IRFunction.
                //   If it is specified as host then we use ABI.
                //   If the ABI is host then we use the operating systems ABI.
                //   If OS is host then we use the ABI of the OS when compiling.
                
                ASSERT(ir_inst->ret_count <= 1);
                // ASSERT(ir_inst->arg_count <= 4);  // check if we don't support args on stack
                ASSERT(ir_inst->arg_count <= 8); // we hardcode 64 bytes of extra stack at the start.

                // @IMPORTANT THIS code is SO FLAWED that a light feather will break it if it were ice.

                // @TODO Save used volatile registers (EAX...) to stack
                //   Only those that aren't freed after they have been used as arguments.
                // CALLING_CONVENTION_winx64
                // CALLING_CONVENTION_sysv

                int* table = NULL;
                int from_table[8] = {};
                int first_args = 0;
                int max_regs = 0;
                int extra_space = 0;


                int table_eabi[] = {
                    ARM_REG_R0,
                    ARM_REG_R1,
                    ARM_REG_R2,
                    ARM_REG_R3,
                };

                table = table_eabi;
                max_regs = 4;
                extra_space = 0;
                // switch (callingConvention) {
                //     case CALLING_CONVENTION_winx64: {
                //     } break;
                //     case CALLING_CONVENTION_sysv: {
                //         table = table_sysv;
                //         max_regs = 6;
                //         extra_space = 0;
                //     } break;
                //     default: ASSERT(false);
                // }

                first_args = ir_inst->arg_count <= max_regs ? ir_inst->arg_count : max_regs;

                // int temp_reg = X64_REG_R15;
                // ASSERT(is_machine_register_free(context, temp_reg));


                for (int i=0;i<first_args;i++) {
                    int ir_reg = CALL_GET_ARG(ir_inst, i);
                    int machine_reg = context->reg_to_machine_register[ir_reg].machine_register;
                    from_table[i] = machine_reg;
                }

                // @TODO We need to implement Artificial Registers like we had in BTB's codegen.
                //    Artificial registers represents a lifetime of a value in a register.

                // @OPTIMIZE_OUTPUT  The instruction that puts stuff in a register could put it directly onto argument stack.
                //     May be efficient in some situations?
                const int REGISTER_SIZE = builder->pointer_size;
                for (int i=max_regs;i<ir_inst->arg_count;i++) {
                    int ir_reg = CALL_GET_ARG(ir_inst, i);
                    int machine_reg = context->reg_to_machine_register[ir_reg].machine_register;
                    arm_emit_str(builder, machine_reg, ARM_REG_SP, extra_space + (i-max_regs) * REGISTER_SIZE);

                    inst->inputs_outputs[i]->uses--;
                    ASSERT(inst->inputs_outputs[i]->uses >= 0);
                    if (inst->inputs_outputs[i]->uses == 0) {
                        free_machine_register_from_ir_reg(context, ir_reg);
                    }
                }


                for (int i=first_args-1;i>=0;i--) {
                    int ir_reg = CALL_GET_ARG(ir_inst, i);
                    int machine_reg = from_table[i];

                    if (table[i] != machine_reg) {
                    //     // The from_table and this loop makes sure we don't mix argument registers and loose values.
                    //     // when moving them around.
                    //     for (int j=i + 1;j<ir_inst->arg_count;j++) {
                    //         int inner = from_table[j];
                    //         if (table[i] == inner) {
                    //             // @TODO AAAAAAAAAHHHHHHHHHH this only solves one move, if the in arg registers and convention table
                    //             // are reversed from each other then it wont work!
                    //             x86_emit_mov(builder, temp_reg, inner);
                    //             from_table[j] = temp_reg;
                    //             break;
                    //         }
                    //     }

                    //     // @TODO We are potentially overwriting used registers which is why we need to save used volatile registers.
                        arm_emit_mov(builder, table[i], machine_reg);
                    }


                    inst->inputs_outputs[i]->uses--;
                    ASSERT(inst->inputs_outputs[i]->uses >= 0);
                    if (inst->inputs_outputs[i]->uses == 0) {
                        free_machine_register_from_ir_reg(context, ir_reg);
                    }
                }

                u32 fixup_address;
                arm_emit_bl_rel(builder, &fixup_address);
                // debug("  %04x: call %s (requires relocation)\n", fixup_address, callee->name.ptr);

                add_call_relocation(context, fixup_address, ir_inst->function_id);
                
                if (ir_inst->ret_count > 0) {
                    int reg;
                    if (is_machine_register_free(context, ARM_REG_R0)) {
                        // Prefer to allocate EAX register.
                        reg = alloc_specific_machine_register(context, ARM_REG_R0);
                    } else {
                        // Otherwise move EAX to allocated register.
                        reg = alloc_machine_register(context);
                        arm_emit_mov(builder, reg, ARM_REG_R0);
                    }
                    int ir_reg = CALL_GET_RET_VALUE(ir_inst, 0);
                    context->reg_to_machine_register[ir_reg].machine_register = reg;
                }

                // @TODO Restore used volatile registers (EAX...) from stack

            } break;
            case IR_RET: {
                IRInstruction_ret* ir_inst = (IRInstruction_ret*)inst->base;
                
                // @TODO Do stuff based on function's calling convention.
                //    Pretty much all calling convention return value in EAX but want
                //    something here that shows that we have thought about it.

                if (ir_inst->ret_count == 0) {
                    // nothing
                } else if (ir_inst->ret_count == 1) {
                    inst->inputs_outputs[0]->uses--;
                    ASSERT(inst->inputs_outputs[0]->uses >= 0);
                    if (inst->inputs_outputs[0]->uses == 0) {
                        free_machine_register_from_ir_reg(context, ir_inst->operands[0]);
                    }
                    
                    int machine_reg = context->reg_to_machine_register[ir_inst->operands[0]].machine_register;

                    if (ARM_REG_R0 != machine_reg) {
                        // @TODO Optimize register allocation so that we'll put it in register EAX and don't need this move, most of the time.
                        arm_emit_mov(builder, ARM_REG_R0, machine_reg);
                    }
                } else {
                    ASSERT((false, "ARM gen can't handle multiple return values"));
                }

                EPILOG();
                ends_with_return = true;
            } break;
            default: {
                ends_with_return = false;
            } break;
        }

    }

    if (!ends_with_return) {
        EPILOG();
    }


    for(int i=0;i<array_size(&dataptr_relocs);i++) {
        DataptrReloc* rel = array_getptr(&dataptr_relocs, i);

        i32 disp32_offset = builder_buffer_size(builder);
        // arm_emit4(builder, (u32)rel->data_offset); // do this when absolute?
        arm_emit4(builder, disp32_offset - rel->pc_offset - 12); // Trial and error to find this value.
        arm_set_imm12(builder, rel->pc_offset, disp32_offset - rel->pc_offset - 8);
        add_object_relocation(context, disp32_offset, rel->data_section, rel->data_offset);
    }

    // @TODO Memory leak if we return early or get an error and do setjmp in parent call.
    array_cleanup(&dataptr_relocs);
    array_cleanup(&codeptr_relocs);

    builder_attach_function(builder, context->machine_func);

    PROFILE_END();
}



// static CodegenResult validate_platform_options(const PlatformOptions* options) {
//     CodegenResult result = {};
//     result.error_message = NULL;
//     result.error_type = CODEGEN_SUCCESS;

//     switch (options->cpu_kind) {
//         case CPU_x86_64: break;
//         default:
//             result.error_message = "Invalid CPU kind options";
//             result.error_type = CODEGEN_INVALID_PLATFORM_OPTIONS;
//             return result;
//     }

//     switch (options->host_kind) {
//         case HOST_windows:
//         case HOST_linux: break;
//         default:
//             result.error_message = "Invalid HOST kind options";
//             result.error_type = CODEGEN_INVALID_PLATFORM_OPTIONS;
//             return result;
//     }

//     return result;

// LABEL_invalid:
// }

const char* platform_string(const PlatformOptions* options) {
    // @TODO This is not thread safe!!!
    static char buffer[128];
    snprintf(buffer, sizeof(buffer), "cpu: %s, host: %s", cpu_kind_string(options->cpu_kind), host_kind_string(options->host_kind));
    return buffer;
}

const char* cpu_kind_string(CPUKind kind) {
    switch(kind) {
        case CPU_x86:    return "x86";
        case CPU_x86_64: return "x86_64";
        case CPU_ARM:    return "ARM";
        case CPU_ARMv6:  return "ARMv6";
        case CPU_none:   break;
    }
    ASSERT((false, "invalid cpu kind"));
    return NULL;
}

const char* host_kind_string(HostKind kind) {
    static const char* names[HOST_KIND_MAX] = {
        "none",
        "baremetal",
        "windows",
        "linux",
    };
    ASSERT_INDEX(kind >= 0 && kind <= HOST_KIND_MAX);
    return names[kind];
}

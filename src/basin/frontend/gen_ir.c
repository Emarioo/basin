
#include "basin/frontend/gen_ir.h"

#include "basin/core/driver.h"
#include "basin/frontend/parser.h"
#include "basin/frontend/ast.h"
#include "basin/frontend/ir.h"

#include "platform/platform.h"

#include <setjmp.h>
#include <stdarg.h>


#ifdef TRACY_ENABLED
    #define PROFILE_START() TracyCZone(zone, 1); push_profile_zone(context, zone)
    #define PROFILE_END() TracyCZoneEnd(zone); pop_profile_zone(context)
#else
    #define PROFILE_START()
    #define PROFILE_END()
#endif

typedef struct {
    Driver* driver;
    Compilation* compilation;
    AST* ast;
    IRBuilder builder;

    ASTExpression_Block* current_block;

    TypeInfo* inferred_type;

    bool registers[256];

    
    jmp_buf jump_state;
    SourceLocation bad_location;
    CLocation c_location;
    char error_message[512];
    
    // Zones for tracy are cleaned up when long jumping.
    int zones_cap;
    int zones_len;
    TracyCZoneCtx* zones;
} GenIRContext;

#define INVALID_REG_NUM (-1)

typedef struct IRValue {
    int regnum;
    IRSectionID section;
    int offset;
} IRValue;


static inline void cleanup_profile_zones(GenIRContext* ctx) {
    while (ctx->zones_len) {
        ctx->zones_len--;
        TracyCZoneEnd(ctx->zones[ctx->zones_len]);
    }
}

static inline void push_profile_zone(GenIRContext* ctx, TracyCZoneCtx zone) {
    if (ctx->zones_len + 1 >= ctx->zones_cap) {
        int new_cap = ctx->zones_cap * 2 + 100;
        void* new_zones = mem__allocate(new_cap, ctx->zones);
        ctx->zones = new_zones;
        ctx->zones_cap = new_cap;
    }
    ctx->zones[ctx->zones_len] = zone;
    ctx->zones_len++;
}
static inline void pop_profile_zone(GenIRContext* ctx) {
    ASSERT(ctx->zones_len > 0);
    ctx->zones_len--;
}

int allocate_register(GenIRContext* context) {
    // @TODO Optimize
    int max = sizeof(context->registers)/sizeof(*context->registers);
    for (int i=0;i<max;i++) {
        if (context->registers[i] == false) {
            context->registers[i] = true;
            return i;
        }
    }
    ASSERT(false); // compiler bug, or rather flaw
    return -1;
}

void free_register(GenIRContext* context, int regnum) {
    ASSERT(context->registers[regnum] != false);
    context->registers[regnum] = false;
}




typedef enum GenFlags {
    GEN_NONE         = 0x0,
    GEN_IGNORE_VALUE = 0x1,
    GEN_INFER_TYPE   = 0x2,
} GenFlags;

void walk(GenIRContext* context, ASTExpression* _expr);
void generate_function(GenIRContext* context, ASTFunction* func);
IRValue generate_expression(GenIRContext* context, ASTExpression* expr, GenFlags flags);

#define gen_error(LOC, FMT, ...) ( context->c_location.path = __FILE__, context->c_location.line = __LINE__, _gen_error(context, LOC, FMT __VA_OPT__(,)  __VA_ARGS__) )

void _gen_error(GenIRContext* context, SourceLocation loc, char* fmt, ...) {
    context->bad_location = loc;

    va_list ap;
    va_start(ap, fmt);
    vsnprintf(context->error_message, sizeof(context->error_message), fmt, ap);
    va_end(ap);

    longjmp(context->jump_state, 1);
}


Result generate_ir(Compilation* compilation, AST* ast, IRProgram* program) {
    TracyCZone(zone, 1);
    // Find functions and generate them
    // We implement this recursively because it's easier to debug issues
    Result result = {};
    result.kind = SUCCESS;
    result.message.ptr = NULL;
    result.message.max = 0;
    result.message.len = 0;

    IRFunction func = {};

    // @TODO Comp time function for AST
    // atomic_array_push(&driver->program->functions, &func);


    GenIRContext context = {0};
    context.compilation = compilation;
    context.driver = compilation->driver;
    context.ast = ast;
    context.builder.program = compilation->program;

    int res = setjmp(context.jump_state);

    if (res == 0) {

        walk(&context, (ASTExpression*)ast->global_block);

    } else {
        int line, column;
        string code;
        bool yes = compute_source_info(ast->import, context.bad_location, &line, &column, &code);

        char buffer[1024];
        int len = 0;
        len += snprintf(buffer + len, sizeof(buffer) - len, "\033[0;30m%s:%d\033[0m\n", context.c_location.path, context.c_location.line);
        len += snprintf(buffer + len, sizeof(buffer) - len, "\033[31m%s:%d:%d:\033[0m %s\n%s", ast->import->path.ptr, line, column, context.error_message, code.ptr);
        result.kind = FAILURE;
        result.message = string_clone_cptr(buffer);
    }

    TracyCZoneEnd(zone);
    return result;
}

u32 submit_rodata_string(GenIRContext* context, cstring str) {
    u32 prev_offset = atomic_fetch_add64(&context->compilation->section_rodata->data_len, str.len+1);
    memcpy(context->compilation->section_rodata->data + prev_offset, str.ptr, str.len);
    context->compilation->section_rodata->data[prev_offset + str.len] = '\0';
    return prev_offset;
}

void walk(GenIRContext* context, ASTExpression* _expr) {
    switch (_expr->kind) {
        case EXPR_BLOCK: {
            ASTExpression_Block* expr = (ASTExpression_Block*) _expr;
            for (int i=0;i<expr->functions.len;i++) {
                ASTFunction* func = expr->functions.ptr[i];
                generate_function(context, func);
            }
        }
        default: break; // @TODO Handle more expression types?
    }
}


void generate_function(GenIRContext* context, ASTFunction* func) {
    PROFILE_START();

    if (DUMP_GENIR_STAGE()) {
        debug("Gen Func %s\n", func->name.ptr);
    }
    
    if(!func->body) {
        if (DUMP_GENIR_STAGE()) {
            debug(" skip no body %s\n", func->name.ptr);
        }
        goto end;
    }

    IRFunction* ir_func;
    {
        IRFunction empty_func = {};
        ir_func = atomic_array_getptr(&context->compilation->program->functions, func->ir_function_id);

        // @TODO Init_builder(func);
        context->builder.function = ir_func;
    }

    // generate_prologue(func);

    // allocate stack space for local variables
    // temporary variables, argument passed on stack.
    // maybe determine this after IR has been generated?

    generate_expression(context, func->body, GEN_NONE);
    
    // Check if we have RET at the end, only add if we don't.

    if (context->builder.function->frame_size & 15)
        context->builder.function->frame_size += 16 - (context->builder.function->frame_size & 15);

    // ir_ret(&context->builder, 0, NULL);

    // generate_epilog(func);

    // fini_builder(func);



    if (DUMP_INTERNAL_DATA()) {
        print_ir_function(context->compilation->program, ir_func);
    }

    Task task = {};
    task.kind = TASK_GEN_MACHINE;
    task.compilation = context->compilation;
    task.gen_machine.ir_function = ir_func;
    Task* pTask = driver_create_task(context->driver, &task);
    driver_mark_task_ready(context->driver, pTask, false);

end:
    PROFILE_END();
}

IRValue generate_reference(GenIRContext* context, ASTExpression* _expression) {
    PROFILE_START();
    IRValue ir_value = {};
    IRBuilder* builder = &context->builder;
    switch (_expression->kind) {
        case EXPR_IDENTIFIER: {
            ASTExpression_Identifier* iden = (ASTExpression_Identifier*)_expression;
            FindResult result = {};
            bool yes = find_identifier(cstr(iden->name), context->ast, context->current_block, &result);
            switch (result.kind) {
                case FOUND_VARIABLE: {
                    int offset = result.f_variable->frame_offset;

                    // ir_value.regnum = INVALID_REG_NUM;
                    // ir_value.section = SECTION_ID_STACK;
                    // ir_value.offset = offset;
                    // _expression->type = result.f_variable->type;
            

                    ir_value.regnum = allocate_register(context);
                    ir_address_of_variable(builder, ir_value.regnum, SECTION_ID_STACK, offset);
                } break;
                // case FOUND_GLOBAL:
                // case FOUND_CONSTANT:
                // case FOUND_FUNCTION:
                // case FOUND_IMPORT:
                // case FOUND_LIBRARY:
                // case FOUND_STRUCT:
                // case FOUND_ENUM:
                // case FOUND_ENUM_MEMBER:

                default: ASSERT(false);
            }
        }break;
        case EXPR_MEMBER: {
            ASTExpression_Member* member = (ASTExpression_Member*)_expression;

            IRValue inner_value = generate_reference(context, member->expr);

            // @TODO Check if type is pointer or not

            if (inner_value.regnum != INVALID_REG_NUM) {
                ASSERT(false);
            } else {
                // get type of the expression
                // is it a struct
                // is it a pointer
                // get the offset to
            }

            /*
                var.member
                var.member.subname
                value.name*
                value*.name
                value*.member*.name
                arr[5].member
                arr[5].subname.member
            */

        } break;
        default: ASSERT(false);
    }

    PROFILE_END();
    return ir_value;
}


IRValue generate_call(GenIRContext* context, ASTExpression_Call* expr_call) {
    // @TODO Handle polymorphic arguments
    ASSERT(expr_call->polymorphic_args.len == 0);
    // @TODO Handle calling function pointers

    IRBuilder* builder = &context->builder;

    if (expr_call->name.len > 0) {
        IRValue ir_value = {};
        ir_value.regnum = allocate_register(context);

        ASSERT(expr_call->arguments.len <= 2);

        IRValue operands[2];
        for (int i=0;i<expr_call->arguments.len;i++) {
            operands[i] = generate_expression(context, expr_call->arguments.ptr[i].expr, 0);
        }

        if (string_equal_cstr(cstr(expr_call->name), "V+V")) {
            ir_add(builder, ir_value.regnum, operands[0].regnum, operands[1].regnum, IR_TYPE_S64);
        } else if (string_equal_cstr(cstr(expr_call->name), "V-V")) {
            ir_sub(builder, ir_value.regnum, operands[0].regnum, operands[1].regnum, IR_TYPE_S64);
        } else if (string_equal_cstr(cstr(expr_call->name), "V*V")) {
            ir_mul(builder, ir_value.regnum, operands[0].regnum, operands[1].regnum, IR_TYPE_S64);
        } else if (string_equal_cstr(cstr(expr_call->name), "V/V")) {
            ir_div(builder, ir_value.regnum, operands[0].regnum, operands[1].regnum, IR_TYPE_S64);
        } else if (string_equal_cstr(cstr(expr_call->name), "V%V")) {
            ir_mod(builder, ir_value.regnum, operands[0].regnum, operands[1].regnum, IR_TYPE_S64);
        } else if (string_equal_cstr(cstr(expr_call->name), "-V")) {
            IRValue temp_value = {};
            temp_value.regnum = allocate_register(context);

            ir_imm32(builder, temp_value.regnum, 0, IR_TYPE_S64);
            ir_sub(builder, ir_value.regnum, temp_value.regnum, operands[0].regnum, IR_TYPE_S64);

            free_register(context, temp_value.regnum);
        } else {
            gen_error(expr_call->location, "Operation '%s' is not implemented.", expr_call->name.ptr);
        }

        for (int i=0;i<expr_call->arguments.len;i++) {
            free_register(context, operands[i].regnum);
        }

        return ir_value;
    }

    ASSERT(expr_call->expr->kind == EXPR_IDENTIFIER);
    
    ASTExpression_Identifier* expr_ident = (ASTExpression_Identifier*) expr_call->expr;

    // @TODO Implement find_function. special stuff for overloading etc. ?
    FindResult result = {};
    bool res = find_identifier(cstr(expr_ident->name), context->ast, context->current_block, &result);
    if (!res) {
        gen_error(expr_ident->location, "Could not find '%s'", expr_ident->name.ptr);
    }
    
    if (result.kind != FOUND_FUNCTION) {
        // @TODO Print what kind we found (struct, global, etc)
        gen_error(expr_ident->location, "Cannot call non-function '%s'", expr_ident->name.ptr);
    }
    
    ASTFunction* func = result.f_function;
    ASSERT(func);

    IROperand ir_args[20];
    IROperand ir_ret_values[20];
    IRType    ir_ret_types[20];
    int arg_count = func->parameters.len;
    int ret_count = func->return_values.len;
    ASSERT(arg_count <= (int)ARRAY_LENGTH(ir_args));
    ASSERT(ret_count <= (int)ARRAY_LENGTH(ir_ret_values));

    for (int i=0;i<expr_call->arguments.len;i++) {
        ASTExpression_Call_Argument* arg = &expr_call->arguments.ptr[i];

        int param_index = i;
        if (arg->name.len) {
            param_index = find_function_parameter(cstr(arg->name), func);
            if (param_index == -1) {
                gen_error(arg->location, "Function '%s' does not have parameter '%s', mispelled?", func->name.ptr, arg->name.ptr);
            }
        }

        ASTFunction_Parameter* param = &func->parameters.ptr[param_index];

        // @TODO Infer type from param
        IRValue arg_value = generate_expression(context, arg->expr, GEN_NONE);

        ir_args[param_index] = arg_value.regnum;
    }

    for (int i=0;i<func->return_values.len;i++) {
        ASTFunction_Parameter* param = &func->return_values.ptr[i];
        ir_ret_values[i] = allocate_register(context);
        ir_ret_types[i] = IR_TYPE_S64;
    }

    IRFunction_id id = func->ir_function_id;
    
    ir_call(&context->builder, id, func->parameters.len, func->return_values.len, ir_args, ir_ret_values, ir_ret_types);

    for (int i=0;i<arg_count;i++) {
        free_register(context, ir_args[i]);
    }

    ASSERT(func->return_values.len <= 1);

    if(func->return_values.len == 0) {
        IRValue value = {};
        value.regnum = INVALID_REG_NUM;
        return value;
    } else {
        IRValue value = {};
        value.regnum = ir_ret_values[0];
        return value;
    }


    // @TODO How to return multiple IR values?
    //    Only assignment allows multiple IR values
}


IRValue generate_expression(GenIRContext* context, ASTExpression* _expression, GenFlags flags) {
    PROFILE_START();
    IRValue ir_value = {};
    IRBuilder* builder = &context->builder;
    switch (_expression->kind) {
        case EXPR_BLOCK: {
            ASTExpression_Block* expression = (ASTExpression_Block*) _expression;
            ASTExpression_Block* prev_block = context->current_block;
            context->current_block = expression;

            // @TODO This may be a bad way to compute frame offsets.
            //   They won't end up in linear order. on the stack.
            //   all top variables values are first even if they are declared last in the function
            //   and earlier variables in inner scopes exist.
            for (int i=0;i<expression->variables.len;i++) {
                ASTVariable* var = expression->variables.ptr[i];
                var->frame_offset = context->builder.function->frame_size;
                if (string_equal_cstr(cstr(var->name), "text")) {
                    context->builder.function->frame_size += 16; // @NOCHECKIN Increment by size of variable!!!
                } else {
                    context->builder.function->frame_size += 8; // @NOCHECKIN Increment by size of variable!!!
                }

                if (DUMP_GENIR_STAGE()) {
                    debug("Install %s at %d\n", var->name.ptr, var->frame_offset);
                }
            }

            for (int i=0;i<expression->expressions.len;i++) {
                generate_expression(context, expression->expressions.ptr[i], GEN_IGNORE_VALUE);
            }
            context->current_block = prev_block;
        } break;
        case EXPR_LITERAL: {
            ASTExpression_Literal* expression = (ASTExpression_Literal*) _expression;
            switch (expression->literal_kind) {
                case EXPR_LITERAL_INTEGER: {
                    // @TODO Don't assume type
                    //   Get type from parent expression?
                    if (context->inferred_type) {
                        ASSERT(false);
                    } else {
                        int reg = allocate_register(context);
                        ir_imm32(&context->builder, reg, expression->int_value, IR_TYPE_S64);
                        ir_value.regnum = reg;
                    }
                } break;
                case EXPR_LITERAL_FLOAT: {
                    // @TODO Don't assume type
                    //   Get type from parent expression?
                    if (context->inferred_type) {
                        ASSERT(false);
                    } else {
                        int reg = allocate_register(context);
                        float v = expression->float_value;
                        ir_imm32(&context->builder, reg, *(i32*)&v, IR_TYPE_S64);
                        ir_value.regnum = reg;
                    }
                } break;
                case EXPR_LITERAL_STRING: {
                    // int offset = 8;
                    
                    // find offset to string in .rodata section

                    // int reg = allocate_register(context);
                    // ir_imm32(builder, reg, offset, IR_TYPE_S64);

                    // WHAT THE HELL DO WE DO HERE?
                    // ALLOCATE TWO REG NUMS?
                    // WHAT ABOUT A STRUCT WITH 10 FIELDS?
                    // WE CAN'T ALLOCATE AND RETURN 10 REG NUMS!
                    // SO PUT IT ON THE STACK?
                    // i guess
                    ASSERT(false);
                } break;
                default: ASSERT(false);
            }
        } break;
        case EXPR_MEMBER: {
            ASTExpression_Member* expr_member = (ASTExpression_Member*)_expression;

            if (expr_member->expr->kind == EXPR_IDENTIFIER) {
                ASTExpression_Identifier* expr_identifier = (ASTExpression_Identifier*)expr_member->expr;
                FindResult result = {};
                bool yes = find_identifier(cstr(expr_identifier->name), context->ast, context->current_block, &result);
                switch (result.kind) {
                    case FOUND_VARIABLE: {
                        ir_value.regnum = allocate_register(context);
                        int var_offset = result.f_variable->frame_offset;
                        ir_address_of_variable(builder, ir_value.regnum, SECTION_ID_STACK, var_offset);

                        // @NOCHECKIN Don't hardcode field names
                        int field_offset;
                        if (string_equal_cstr(cstr(expr_member->name), "ptr")) {
                            field_offset = 0;
                        } else if (string_equal_cstr(cstr(expr_member->name), "len")) {
                            field_offset = 8;
                        } else ASSERT(false);

                        ir_load(builder, ir_value.regnum, ir_value.regnum, field_offset, IR_TYPE_S64);
                    } break;
                    // case FOUND_GLOBAL:
                    // case FOUND_CONSTANT:
                    // case FOUND_FUNCTION:
                    // case FOUND_IMPORT:
                    // case FOUND_LIBRARY:
                    // case FOUND_STRUCT:
                    // case FOUND_ENUM:
                    // case FOUND_ENUM_MEMBER:
                    case FOUND_NONE: {
                        gen_error(expr_identifier->location, "Could not find '%s'", expr_identifier->name.ptr);
                    } break;
                    default: ASSERT(false);
                }
            } else if (expr_member->expr->kind == EXPR_LITERAL) {
                ASTExpression_Literal* value = (ASTExpression_Literal*) expr_member->expr;
                switch (value->literal_kind) {
                    case EXPR_LITERAL_STRING: {
                        int field_offset;
                        if (string_equal_cstr(cstr(expr_member->name), "ptr")) {
                            ir_value.regnum = allocate_register(context);
                            int offset = submit_rodata_string(context, cstr(value->string_value));
                            ir_address_of_variable(&context->builder, ir_value.regnum, context->compilation->sectionid_rodata, offset);
                        } else if (string_equal_cstr(cstr(expr_member->name), "len")) {
                            ir_value.regnum = allocate_register(context);
                            int length = value->string_value.len;
                            ir_imm32(&context->builder, ir_value.regnum, length, IR_TYPE_S64);
                        } else {
                            gen_error(expr_member->location, "Literal string does not have member '%s'.", expr_member->name.ptr);
                        }
                    } break;
                    default: ASSERT(false);
                }
            } else {
                ASSERT(false);
            }
        } break;
        case EXPR_IDENTIFIER: {
            ASTExpression_Identifier* expr_identifier = (ASTExpression_Identifier*)_expression;

            if (string_equal_cstr(cstr(expr_identifier->name), "null")) {
                ir_value.regnum = allocate_register(context);
                ir_imm32(builder, ir_value.regnum, 0, IR_TYPE_S64);
                break;
            }

            FindResult result = {};
            bool yes= find_identifier(cstr(expr_identifier->name), context->ast, context->current_block, &result);
            switch (result.kind) {
                case FOUND_VARIABLE:{
                    ir_value.regnum = allocate_register(context);
                    int var_offset = result.f_variable->frame_offset;
                    ir_address_of_variable(builder, ir_value.regnum, SECTION_ID_STACK, var_offset);
                    // int field_offset = 6;
                    ir_load(builder, ir_value.regnum, ir_value.regnum, 0, IR_TYPE_S64);
                } break;
                // case FOUND_PARAMETER:{

                // } break;
                // case FOUND_GLOBAL:
                // case FOUND_CONSTANT:
                // case FOUND_FUNCTION:
                // case FOUND_IMPORT:
                // case FOUND_LIBRARY:
                // case FOUND_STRUCT:
                // case FOUND_ENUM:
                // case FOUND_ENUM_MEMBER:
                case FOUND_NONE: {
                    gen_error(expr_identifier->location, "Could not find '%s'", expr_identifier->name.ptr);
                } break;
                default: ASSERT(false);
            }
        } break;
        case EXPR_RETURN: {
            ASTExpression_Return* expr_return = (ASTExpression_Return*)_expression;

            IROperand operands[10];
            for (int i=0;i<expr_return->exprs.len;i++) {
                IRValue value = generate_expression(context, expr_return->exprs.ptr[i], 0);
                operands[i] = value.regnum;
            }
            ir_ret(builder, expr_return->exprs.len, operands);
        } break;
        // case EXPR_BINARY: {
        //     ASTExpression_Binary* expr_binary = (ASTExpression_Binary*) _expression;

        //     IRValue left_value = generate_expression(context, expr_binary->left, 0);
        //     IRValue right_value = generate_expression(context, expr_binary->right, 0);

        //     ir_value.regnum = allocate_register(context);

        //     switch (expr_binary->op_kind) {
        //         case EXPR_OP_ADD: {
        //             ir_add(builder, ir_value.regnum, left_value.regnum, right_value.regnum, IR_TYPE_S64);
        //         } break;
        //         case EXPR_OP_SUB: {
        //             ir_sub(builder, ir_value.regnum, left_value.regnum, right_value.regnum, IR_TYPE_S64);
        //         } break;
        //         case EXPR_OP_MUL: {
        //             ir_mul(builder, ir_value.regnum, left_value.regnum, right_value.regnum, IR_TYPE_S64);
        //         } break;
        //         case EXPR_OP_DIV: {
        //             ir_div(builder, ir_value.regnum, left_value.regnum, right_value.regnum, IR_TYPE_S64);
        //         } break;
        //         case EXPR_OP_MODULO: {
        //             ir_mod(builder, ir_value.regnum, left_value.regnum, right_value.regnum, IR_TYPE_S64);
        //         } break;

        //         case EXPR_OP_LESS:
        //         case EXPR_OP_GREATER:
        //         case EXPR_OP_LESS_EQUAL:
        //         case EXPR_OP_GREATER_EQUAL:
        //         case EXPR_OP_EQUAL:
        //         case EXPR_OP_NOT_EQUAL:

        //         case EXPR_OP_BITWISE_OR:
        //         case EXPR_OP_BITWISE_AND:
        //         case EXPR_OP_BITWISE_XOR:
        //         case EXPR_OP_BITWISE_LSHIFT:
        //         case EXPR_OP_BITWISE_RSHIFT:
        //         case EXPR_OP_BITWISE_NEGATE:

        //         case EXPR_OP_LOGICAL_NOT:
        //         case EXPR_OP_LOGICAL_AND:
        //         case EXPR_OP_LOGICAL_OR:
    
        //         case EXPR_OP_ADDRESS_OF:
        //         case EXPR_OP_DEREF:
        //         default: ASSERT(false);
        //     }

        //     free_register(context, left_value.regnum);
        //     free_register(context, right_value.regnum);
        // } break;
        //  case EXPR_UNARY: {
        //     ASTExpression_Unary* expr_unary = (ASTExpression_Unary*) _expression;

        //     IRValue left_value = generate_expression(context, expr_unary->expr, 0);

        //     IRValue temp_value = {};
        //     temp_value.regnum = allocate_register(context);

        //     switch (expr_unary->op_kind) {
        //         case EXPR_OP_SUB: {
        //             ir_imm32(builder, temp_value.regnum, 0, IR_TYPE_S64);
        //             ir_sub(builder, left_value.regnum, temp_value.regnum, left_value.regnum, IR_TYPE_S64);
        //         } break;
        //         default: ASSERT(false);
        //     }

        //     free_register(context, temp_value.regnum);
        //     ir_value = left_value;
        // } break;
        case EXPR_ASSIGN: {
            ASTExpression_Assign* expr_assign = (ASTExpression_Assign*) _expression;

            // if type is integer
            //   if ref is identifier
            //     if identifier is variable
            //       calculate integer value, store value to stack offset
            //     if identifier is argument
            //       not allowed
            //     if identifier is global
            //       
            //   if ref is member
            //     if ref is identifier
            //       if identifier is variable
            //         calculate integer value, store value to stack offset
            //      

            #define GEN_REF IRValue ref = generate_reference(context, expr_assign->ref);

            if (expr_assign->value->kind == EXPR_LITERAL) {
                GEN_REF

                ASTExpression_Literal* value = (ASTExpression_Literal*) expr_assign->value;
                switch (value->literal_kind) {
                    case EXPR_LITERAL_STRING: {
                        // @TODO Check type of ref. Is it pointer to char[], pointer to string or something else?

                        int length = value->string_value.len;
                        int offset = submit_rodata_string(context, cstr(value->string_value));

                        int reg_length = allocate_register(context);
                        int reg_ptr = allocate_register(context);

                        ir_imm32(&context->builder, reg_length, length, IR_TYPE_S64);
                        ir_store(&context->builder, ref.regnum, reg_length, 8, IR_TYPE_S64);
                        free_register(context, reg_length);
                        
                        ir_address_of_variable(&context->builder, reg_ptr, context->compilation->sectionid_rodata, offset);
                        ir_store(&context->builder, ref.regnum, reg_ptr, 0, IR_TYPE_S64);
                        free_register(context, reg_ptr); 

                        free_register(context, ref.regnum);
                    } break;
                    case EXPR_LITERAL_INTEGER: {
                        int reg_value = allocate_register(context);
                        ir_imm32(&context->builder, reg_value, value->int_value, IR_TYPE_S64);
                        ir_store(&context->builder, ref.regnum, reg_value, 0, IR_TYPE_S64);
                        free_register(context, ref.regnum);
                        free_register(context, reg_value);
                    } break;
                    case EXPR_LITERAL_FLOAT: {
                        int reg_value = allocate_register(context);
                        float lit_value = value->float_value;
                        ir_imm32(&context->builder, reg_value, *(u32*)&lit_value, IR_TYPE_F64);
                        ir_store(&context->builder, ref.regnum, reg_value, 0, IR_TYPE_F64);
                        free_register(context, ref.regnum);
                        free_register(context, reg_value);
                    } break;
                    default: ASSERT(false);
                }
                // IRValue val = generate_expression(context, expr_assign->value, 0);
                // // @TODO Handle structs and what not
                // ir_store(&context->builder, ref.regnum, val.regnum, 0, IR_TYPE_S64);

                // free_register(context, ref.regnum);
                // free_register(context, val.regnum);
            } else if (expr_assign->value->kind == EXPR_IDENTIFIER) {
                ASTExpression_Identifier* expr_identifier = (ASTExpression_Identifier*)_expression;

                if (string_equal_cstr(cstr(expr_identifier->name), "null")) {
                    ir_value.regnum = allocate_register(context);
                    ir_imm32(builder, ir_value.regnum, 0, IR_TYPE_S64);
                    break;
                }

                FindResult result = {};
                bool yes= find_identifier(cstr(expr_identifier->name), context->ast, context->current_block, &result);
                switch (result.kind) {
                    case FOUND_VARIABLE:{
                        ir_value.regnum = allocate_register(context);
                        int var_offset = result.f_variable->frame_offset;
                        ir_address_of_variable(builder, ir_value.regnum, SECTION_ID_STACK, var_offset);
                        // int field_offset = 6;
                        ir_load(builder, ir_value.regnum, ir_value.regnum, 0, IR_TYPE_S64);
                    } break;
                    // case FOUND_PARAMETER:{

                    // } break;
                    // case FOUND_GLOBAL:
                    // case FOUND_CONSTANT:
                    // case FOUND_FUNCTION:
                    // case FOUND_IMPORT:
                    // case FOUND_LIBRARY:
                    // case FOUND_STRUCT:
                    // case FOUND_ENUM:
                    // case FOUND_ENUM_MEMBER:
                    case FOUND_NONE: {
                        gen_error(expr_identifier->location, "Could not find '%s'", expr_identifier->name.ptr);
                    } break;
                    default: ASSERT(false);
                }
            } else if (expr_assign->value->kind == EXPR_CALL) {
                IRValue value = generate_call(context, (ASTExpression_Call*)expr_assign->value);
                ASSERT(value.regnum != -1);

                GEN_REF

                // @TODO Handle struct

                ir_store(&context->builder, ref.regnum, value.regnum, 0, IR_TYPE_S64);
                free_register(context, ref.regnum);
                free_register(context, value.regnum);

                // @TODO How to return multiple IR values?
                //    Only assignment allows multiple IR values
            } else ASSERT(false);

            // return no IR value
        } break;
        case EXPR_CALL: {
            IRValue value = generate_call(context, (ASTExpression_Call*) _expression);

            if (value.regnum != INVALID_REG_NUM && (flags & GEN_IGNORE_VALUE)) {
                free_register(context, value.regnum);
                IRValue out = {0};
                out.regnum = INVALID_REG_NUM;
                ir_value = out;
            } else {
                ir_value = value;
            }
        } break;
        default: ASSERT(false);
    }
    PROFILE_END();
    return ir_value;
}



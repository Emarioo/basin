#include "basin/assembler/assembler.h"

#include "basin/core/driver.h"
#include "basin/frontend/parser_util.h"
#include "basin/backend/x86_gen.h"
#include "basin/backend/x86_defs.h"
#include "basin/backend/objfile.h"



typedef struct Section Section;
struct Section {
    string   name;
    string   flags;

    u8* data;
    u32 data_len;
    u32 data_max;

    // MachineFunction machineFunction;
    
    // int     objects_len;
    // int     objects_max;
    // Object* objects;
    
    // int     labels_len;
    // int     labels_max;
    // Label*  labels;

    // uint64_t estimatedAddress_low; // relative to section
    // uint64_t estimatedAddress_high;
};

DEF_ARRAY(Section)

typedef struct {
    Compilation* compilation;
    Driver* driver;
    Import* import;
    // u32 head; // token head
    AST* ast;

    ParserUtilContext parserUtil;


    u32 locationCounter; // Should be 64-bit?

    Section* currentSection;
    Array_Section sections;

    MachineBuilder builder;
    
    // ASTExpression_Block* previous_block;
    // ASTFunction*         current_function;

    // ComptimeKind comptime_kind;
    
    // cstring temp_cstring;
    // string temp_string;

    

    // SourceLocation bad_location;
    // jmp_buf jump_state;
    // CLocation c_location; // token causing bad syntax
    // char error_message[512];

    // // Zones for tracy are cleaned up when long jumping.
    // int zones_cap;
    // int zones_len;
    // TracyCZoneCtx* zones;
} AssemblerContext;



#define _set_macro_loc context->parserUtil.c_location.path = __FILE__, context->parserUtil.c_location.line = __LINE__
#define match_rune(RUNE)      ( _set_macro_loc, _match_rune(&context->parserUtil, RUNE, false) )
#define match_newline()       ( _set_macro_loc, _match_newline(&context->parserUtil, false) )
#define match_word(WORD)      ( _set_macro_loc, _match_word(&context->parserUtil, WORD, false) )
#define match_string()        ( _set_macro_loc, _match_string(&context->parserUtil, &context->parserUtil.temp_string, false), context->parserUtil.temp_string )
#define match_int(PTR)        ( _set_macro_loc, _match_int(&context->parserUtil, PTR, false) )
#define match_float(PTR)      ( _set_macro_loc, _match_float(&context->parserUtil, PTR, false) )
#define match_id()            ( _set_macro_loc, _match_id(&context->parserUtil, &context->parserUtil.temp_cstring, false), context->parserUtil.temp_cstring )
#define match_symbol()        ( _set_macro_loc, _match_symbol(&context->parserUtil, &context->parserUtil.temp_cstring, false), context->parserUtil.temp_cstring )
#define try_match_rune(RUNE)  ( _set_macro_loc, _match_rune(&context->parserUtil, RUNE, true) )
#define try_match_newline()   ( _set_macro_loc, _match_newline(&context->parserUtil, true) )
#define try_match_id(PTR)     ( _set_macro_loc, _match_id(&context->parserUtil, PTR, true) )
#define try_match_symbol(PTR) ( _set_macro_loc, _match_symbol(&context->parserUtil, PTR, true) )
#define try_match_int(PTR)    ( _set_macro_loc, _match_int(&context->parserUtil, PTR, true) )
#define try_match_float(PTR)  ( _set_macro_loc, _match_float(&context->parserUtil, PTR, true) )
#define try_match_string(PTR) ( _set_macro_loc, _match_string(&context->parserUtil, PTR, true) )
#define try_match_word(WORD)  ( _set_macro_loc, _match_word(&context->parserUtil, WORD, true) )
#define peek_rune(N)    _peek_rune(&context->parserUtil, N)
#define advance()       _advance(&context->parserUtil)
#define srcloc()        _srcloc(&context->parserUtil)
#define skip_space()    _skip_space(&context->parserUtil)
#define skip_non_newline_space()    _skip_non_newline_space(&context->parserUtil)
#define headpos()       _headpos(&context->parserUtil)
#define restorepos(POS) _restorepos(&context->parserUtil, POS)

#define parse_error(TOK, FMT, ...) do { (context->parserUtil.c_location.path = __FILE__, context->parserUtil.c_location.line = __LINE__, _parse_error(&context->parserUtil, TOK, FMT __VA_OPT__(,)  __VA_ARGS__)); } while (0)

#ifdef TRACY_ENABLE
    #define PROFILE_START() TracyCZone(zone, 1); push_profile_zone(&context->parserUtil, zone)
    #define PROFILE_END() TracyCZoneEnd(zone); pop_profile_zone(&context->parserUtil)
#else
    #define PROFILE_START()
    #define PROFILE_END()
#endif

void parse_content(AssemblerContext* context);
void prepare_object_data(AssemblerContext* context);
void parse_instruction(AssemblerContext* context, cstring symbol, SourceLocation symbol_loc);

Result parse_assembly_import(Compilation* compilation, Import* import) {
    TracyCZone(zone, 1);
    // We implement this recursively because it's easier to debug issues
    Result result = {};
    result.kind = SUCCESS;
    result.message.ptr = NULL;
    result.message.max = 0;
    result.message.len = 0;


    AssemblerContext _context = {0};
    AssemblerContext* context = &_context;
    context->import = import;
    context->compilation = compilation;
    context->driver = compilation->driver;
    init_parser_util(&context->parserUtil, compilation, import);


    switch (context->compilation->target_arch) {
        case BASIN_TARGET_ARCH_x86_64: {
            context->builder.pointer_size = 8;
        } break;
        // case BASIN_TARGET_ARCH_arm: {
        //     context->arm_builder.pointer_size = 4;
        // } break;
        default: ASSERT(false);
    }


    int res = setjmp(context->parserUtil.jump_state);

    if (res == 0) {
        string text = import->text;

        if (text.len >= 2 && text.ptr[context->parserUtil.head] == '#' && text.ptr[context->parserUtil.head+1] == '!') {
            // Skip shebang
            context->parserUtil.head += 2;
            while (context->parserUtil.head < text.len) {
                context->parserUtil.head++;
                if (text.ptr[context->parserUtil.head-1] == '\n')
                    break;
            }
        }

        parse_content(context);

        prepare_object_data(context);

        bool result = generate_object_file(compilation);
        if (!result) {
            compilation->driver->failed = true;
        }

    } else {
        cleanup_profile_zones(&context->parserUtil);

        int line, column;
        string code;
        bool yes = compute_source_info(import, context->parserUtil.bad_location, &line, &column, &code);

        char buffer[1024];
        int len = 0;
        len += snprintf(buffer + len, sizeof(buffer) - len, "\033[0;37m%s:%d\033[0m\n", context->parserUtil.c_location.path, context->parserUtil.c_location.line);
        len += snprintf(buffer + len, sizeof(buffer) - len, "\033[0;31m%s:%d:%d:\033[0m %s\n%s", import->path.ptr, line, column, context->parserUtil.error_message, code.ptr);
        result.kind = FAILURE;
        result.message = string_clone_cptr(buffer);
    }

    TracyCZoneEnd(zone);
    return result;
}

void prepare_object_data(AssemblerContext* context) {
    ObjectFile* obj = HEAP_ALLOC_OBJECT(ObjectFile);
    *obj = (ObjectFile){};

    for (int i=0;i<context->sections.len;i++) {
        Section* sec = &context->sections.ptr[i];
        array_push(&obj->sections, (ObjectSection*)NULL);
        ObjectSection* objsec = array_getptr(&obj->sections, obj->sections.len-1);
        objsec->name = sec->name;
        objsec->data = sec->data;
        objsec->data_len = sec->data_len;
        objsec->data_max = sec->data_max;
        for (int ci=0;ci<(int)sec->flags.len;ci++) {
            char chr = sec->flags.ptr[ci];
            if (chr == 'a') {
                objsec->flags |= OBJSEC_ALLOCATED;
            } else if (chr == 'w') {
                objsec->flags |= OBJSEC_WRITEABLE;
            } else if (chr == 'x') {
                objsec->flags |= OBJSEC_EXECUTABLE;
            }
        }
        // objsec->relocations = ;
    }

    // @TODO Handle error
    context->compilation->objectFile = obj;
}


void deselect_current_section(AssemblerContext* context) {
    if (context->currentSection) {
        builder_detach_buffer(&context->builder,
            &context->currentSection->data,
            &context->currentSection->data_len,
            &context->currentSection->data_max);
        context->currentSection = NULL;
    }
}

void select_section(AssemblerContext* context, cstring name, cstring flags, SourceLocation flags_loc) {
    // @TODO Handle flags
    Section* foundSection = NULL;
    for (int i=0;i<array_size(&context->sections);i++) {
        Section* sec = &context->sections.ptr[i];
        if (string_equal(cstr(sec->name), name)) {
            foundSection = sec;
            break;

        }
    }

    if (!foundSection) {
        array_push(&context->sections, (Section*)NULL);
        foundSection = &context->sections.ptr[context->sections.len-1];
        foundSection->name = string_clone_cstr(name);
        foundSection->flags = string_clone_cstr(flags);
    } else {
        // Flags as empty suggests no flags were specified.
        if (foundSection->flags.len == 0 && flags.len != 0) {
            // Previous section had no flags.
            // Use the ones we passed.
            foundSection->flags = string_clone_cstr(flags);
        } else if (flags.len != 0 && !string_equal(cstr(foundSection->flags), flags)) {
            parse_error(flags_loc, "Section was declared previously with different flags (%s != %s)", foundSection->flags, flags.ptr);
        }
    }

    if (context->currentSection) {
        deselect_current_section(context);
    }

    context->currentSection = foundSection;
    builder_attach_buffer(&context->builder,
        context->currentSection->data,
        context->currentSection->data_len,
        context->currentSection->data_max);
}

void parse_content(AssemblerContext* context) {

    PROFILE_START();

    printf("PARSING CONTENT\n");

    // @TODO Parse .intel_syntax noprefix


    // @TODO Where does GNU Assembler talk about default section?
    //    We assume .text for now.
    // flags_loc parameter is unused because there is no previous section
    // and flags will always be accepted.
    select_section(context, cstr_cptr(".text"), cstr_cptr("ax"), NULL_SOURCE_LOCATION);

    while (1) {

        skip_space();

        if(try_match_rune(EOF_RUNE)) {
            // DONE
            break;
        }

        // Parse statement by statement.


        // Parse labels
        SourceLocation symbol_loc;
        cstring symbol = {};
        while (1) {
            symbol = (cstring) {};

            int savedPos = headpos();

            symbol_loc = srcloc();
            bool matched = try_match_symbol(&symbol);
            if (!matched) {
                // no symbol.
                break;
            }

            bool matched_colon = try_match_rune(':');
            if (!matched_colon) {
                // No label.
                // But we do have symbol.
                break;
            }

            skip_non_newline_space();

            // A label
            printf("LABEL %.*s\n", (int)symbol.len, symbol.ptr);
        }

        if (symbol.len > 0) {
            // Check if directive.

            if (symbol.ptr[0] == '.') {
                printf("DIRECTIVE %.*s\n", (int)symbol.len, symbol.ptr);

                skip_non_newline_space();

                if (string_equal_cstr(symbol, ".align")) {
                    
                    // @TODO Parse expression.
                    //   We only allow integer literal at the moment.
                    i64 alignment;
                    match_int(&alignment);

                    // @TODO Ensure alignment on location counter.

                    if (alignment > 0 && 0 != context->locationCounter % alignment) {
                        context->locationCounter += alignment - context->locationCounter % alignment;
                    }

                    printf("ALIGN %d (lc=0x%x)\n", (int)alignment, (int)context->locationCounter);

                } else if (string_equal_cstr(symbol, ".ascii")) {
                    
                    // @TODO Parse strings separated by commas

                    printf("ASCII\n");

                } else if (string_equal_cstr(symbol, ".asciz")) {
                    
                    // @TODO Parse strings separated by commas

                    printf("ASCIZ\n");


                } else if (string_equal_cstr(symbol, ".byte")) {
                    
                    // @TODO Parse strings separated by commas

                    skip_non_newline_space();

                    i64 value;
                    match_int(&value);

                    i8 byteValue = value;

                    builder_emit_bytes(&context->builder, &byteValue, 1);

                    printf("BYTE %d\n", (int)value);

                } else if (string_equal_cstr(symbol, ".extern")) {
                    
                    // @TODO Parse strings separated by commas

                    printf("EXTERN\n");

                } else if (string_equal_cstr(symbol, ".fill")) {
                    
                    // @TODO Parse strings separated by commas

                    printf("FILL\n");

                } else if (string_equal_cstr(symbol, ".global") || string_equal_cstr(symbol, ".globl")) {
                    
                    // @TODO Parse strings separated by commas

                    printf("GOBAL\n");

                } else if (string_equal_cstr(symbol, ".include")) {
                    
                    // @TODO Parse strings separated by commas

                    printf("INCLUDE\n");

                } else if (string_equal_cstr(symbol, ".long")) {

                    skip_non_newline_space();

                    i64 value;
                    match_int(&value);

                    i32 longValue = value;

                    builder_emit_bytes(&context->builder, &longValue, 4);

                    printf("LONG\n");

                } else if (string_equal_cstr(symbol, ".org")) {

                    printf("ORG\n");

                } else if (string_equal_cstr(symbol, ".quad")) {
                    
                    skip_non_newline_space();
                    
                    i64 value;
                    match_int(&value);

                    builder_emit_bytes(&context->builder, &value, 8);

                    printf("QUAD\n");

                } else if (string_equal_cstr(symbol, ".section")) {

                    string sectionName = {};
                    cstring sectionName_sym; 
                    bool matchedSymbol = try_match_symbol(&sectionName_sym);
                    if (!matchedSymbol) {
                        sectionName = match_string();
                    } else {
                        sectionName = string_clone_cstr(sectionName_sym);
                    }

                    SourceLocation flags_loc = NULL_SOURCE_LOCATION;
                    string sectionFlags = {};
                    bool matched_comma = try_match_rune(',');
                    if (matched_comma) {
                        flags_loc = srcloc();
                        sectionFlags = match_string();
                    }

                    select_section(context, cstr(sectionName), cstr(sectionFlags), flags_loc);
                    
                    printf("SECTION %s, flags %s\n", sectionName.ptr, sectionFlags.ptr);

                } else if (string_equal_cstr(symbol, ".short")) {

                    skip_non_newline_space();
                    
                    i64 value;
                    match_int(&value);

                    i16 shortValue = value;

                    builder_emit_bytes(&context->builder, &shortValue, 2);

                    printf("SHORT\n");

                } else if (string_equal_cstr(symbol, ".skip")) {
                    
                    printf("SKIP\n");

                } else {
                    parse_error(symbol_loc, "Unknown directive %.*s", (int)symbol.len, symbol.ptr);
                }
            } else {

                parse_instruction(context, symbol, symbol_loc);

            }

        }

        bool matched_newline = try_match_newline();
        if (matched_newline) {
            // End of statement
            continue;
        }
        bool matched_semicolon = try_match_rune(';');
        if (matched_semicolon) {
            // End of statement
            continue;
        }

        SourceLocation loc = srcloc();
        parse_error(loc, "Invalid character.");
        // This includes EOF as invalid character. Which is correct according to GNU Assembler Syntax:
        // "It is an error to end any statement with end-of-file"

    }

    // This will detach buffer from builder to section struct.
    // Very important!
    deselect_current_section(context);

    for (int i=0;i<context->sections.len;i++) {
        Section* sec = &context->sections.ptr[i];
        printf("SECTION %s\n", sec->name.ptr);
        dump_hex(sec->data, sec->data_len, 8);
    }
    
    PROFILE_END();
}


bool get_register_info(cstring regname, int* regnum, int* regsize) {
    *regsize = 0;

    // @TODO Optimize

    if (string_equal_cstr(regname, "al")) {
        *regsize = 1;
        *regnum = X64_REG_A;
    } else if (string_equal_cstr(regname, "bl")) {
        *regsize = 1;
        *regnum = X64_REG_B;
    } else if (string_equal_cstr(regname, "cl")) {
        *regsize = 1;
        *regnum = X64_REG_C;
    } else if (string_equal_cstr(regname, "dl")) {
        *regsize = 1;
        *regnum = X64_REG_D;
    } else if (string_equal_cstr(regname, "dil")) {
        *regsize = 1;
        *regnum = X64_REG_DI;
    } else if (string_equal_cstr(regname, "sil")) {
        *regsize = 1;
        *regnum = X64_REG_SI;
    } else if (string_equal_cstr(regname, "spl")) {
        *regsize = 1;
        *regnum = X64_REG_SP;
    } else if (string_equal_cstr(regname, "bpl")) {
        *regsize = 1;
        *regnum = X64_REG_BP;

    } else if (string_equal_cstr(regname, "ax")) {
        *regsize = 2;
        *regnum = X64_REG_A;
    } else if (string_equal_cstr(regname, "bx")) {
        *regsize = 2;
        *regnum = X64_REG_B;
    } else if (string_equal_cstr(regname, "cx")) {
        *regsize = 2;
        *regnum = X64_REG_C;
    } else if (string_equal_cstr(regname, "dx")) {
        *regsize = 2;
        *regnum = X64_REG_D;
    } else if (string_equal_cstr(regname, "di")) {
        *regsize = 2;
        *regnum = X64_REG_DI;
    } else if (string_equal_cstr(regname, "si")) {
        *regsize = 2;
        *regnum = X64_REG_SI;
    } else if (string_equal_cstr(regname, "sp")) {
        *regsize = 2;
        *regnum = X64_REG_SP;
    } else if (string_equal_cstr(regname, "bp")) {
        *regsize = 2;
        *regnum = X64_REG_BP;

    } else if (string_equal_cstr(regname, "eax")) {
        *regsize = 4;
        *regnum = X64_REG_A;
    } else if (string_equal_cstr(regname, "ebx")) {
        *regsize = 4;
        *regnum = X64_REG_B;
    } else if (string_equal_cstr(regname, "ecx")) {
        *regsize = 4;
        *regnum = X64_REG_C;
    } else if (string_equal_cstr(regname, "edx")) {
        *regsize = 4;
        *regnum = X64_REG_D;
    } else if (string_equal_cstr(regname, "edi")) {
        *regsize = 4;
        *regnum = X64_REG_DI;
    } else if (string_equal_cstr(regname, "esi")) {
        *regsize = 4;
        *regnum = X64_REG_SI;
    } else if (string_equal_cstr(regname, "esp")) {
        *regsize = 4;
        *regnum = X64_REG_SP;
    } else if (string_equal_cstr(regname, "ebp")) {
        *regsize = 4;
        *regnum = X64_REG_BP;

    } else if (string_equal_cstr(regname, "rax")) {
        *regsize = 8;
        *regnum = X64_REG_A;
    } else if (string_equal_cstr(regname, "rbx")) {
        *regsize = 8;
        *regnum = X64_REG_B;
    } else if (string_equal_cstr(regname, "rcx")) {
        *regsize = 8;
        *regnum = X64_REG_C;
    } else if (string_equal_cstr(regname, "rdx")) {
        *regsize = 8;
        *regnum = X64_REG_D;
    } else if (string_equal_cstr(regname, "rdi")) {
        *regsize = 8;
        *regnum = X64_REG_DI;
    } else if (string_equal_cstr(regname, "rsi")) {
        *regsize = 8;
        *regnum = X64_REG_SI;
    } else if (string_equal_cstr(regname, "rsp")) {
        *regsize = 8;
        *regnum = X64_REG_SP;
    } else if (string_equal_cstr(regname, "rbp")) {
        *regsize = 8;
        *regnum = X64_REG_BP;
    }

    return *regnum != 0;
}

void parse_instruction(AssemblerContext* context, cstring symbol, SourceLocation symbol_loc) {

    if (context->compilation->target_arch == BASIN_TARGET_ARCH_x86_64) {
        
        MachineBuilder* builder = &context->builder;

        Instruction instruction = {};
        instruction.mnemonic = symbol;
        int registerSize = 0;

        printf("MNEMONIC %.*s\n", (int)symbol.len, symbol.ptr);

        while (1) {
            bool matched = false;

            skip_non_newline_space();

            cstring operand_symbol;
            i64 immediate;

            matched = try_match_symbol(&operand_symbol);
            if (matched) {
                printf("OPERAND %.*s\n", (int)operand_symbol.len, operand_symbol.ptr);
                // register?
                Operand* operand = &instruction.operands[instruction.operands_len++];
                bool wasRegister = get_register_info(operand_symbol, &operand->regnum, &registerSize);
                if (wasRegister) {
                    // YES
                } else {
                    // HUH?
                }

            }
            if (!matched) {
                matched = try_match_int(&immediate);
                if (matched) {
                    // immediate?
                    printf("OPERAND %d\n", (int)immediate);
                }
            }
            if (!matched) {
                matched = try_match_rune('[');
                if (matched) {
                    skip_non_newline_space();
                    // parse addressing form

                    matched = try_match_symbol(&operand_symbol);
                    if (matched) {
                        printf("MEMOPERAND %.*s\n", (int)operand_symbol.len, operand_symbol.ptr);
                    } else {
                        // hmm
                    }

                    skip_non_newline_space();

                    match_rune(']');
                }
            }

            if (!matched) {
                // No operands
                break;
            }

            skip_non_newline_space();

            if (!try_match_rune(',')) {
                break;
            }

        }

        if (string_equal_cstr(instruction.mnemonic, "mov")) {

            X86ModeFlags regFlags = X86_REG_SIZE_TO_FLAGS(registerSize);

            x86_emit_mov(builder, instruction.operands[0].regnum, instruction.operands[1].regnum, regFlags);
            
        } else if (string_equal_cstr(instruction.mnemonic, "ret")) {
            
            x86_emit_ret(builder);

        } else {
            parse_error(symbol_loc, "Unknown instruction %.*s", (int)symbol.len, symbol.ptr);
        }

    } else if (context->compilation->target_arch == BASIN_TARGET_ARCH_arm) {

        parse_error(symbol_loc, "Unknown instruction %.*s", (int)symbol.len, symbol.ptr);

    } else {

        parse_error(symbol_loc, "Unknown instruction %.*s", (int)symbol.len, symbol.ptr);

    }


}

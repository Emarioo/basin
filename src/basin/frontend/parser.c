/*
    The parsing and matching pretty much always uses TokenExt since it encompasses
    Token and TokenExt.
*/

#include "basin/frontend/parser.h"

#include "basin/core/driver.h"
#include "basin/frontend/ast.h"

#include "platform/platform.h"
#include "basin/common.h"


typedef struct {
    Compilation* compilation;
    Driver* driver;
    Import* import;
    // u32 head; // token head
    AST* ast;
    
    ASTExpression_Block* previous_block;
    ASTFunction*         current_function;

    ParserUtilContext parserUtil;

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
} ParserContext;


#define CREATE_EXPR(V, T, KIND, LOC)      \
    T* V = HEAP_ALLOC_OBJECT(T);          \
    V->kind = KIND;                       \
    V->location = LOC;


#define SET_EXPR(V, T, KIND, LOC)         \
    V = HEAP_ALLOC_OBJECT(T);          \
    V->kind = KIND;                       \
    V->location = LOC;

    
typedef enum {
    IN_FILE_SCOPE   = 0x1,
    IN_CASE_SCOPE = 0x2,
} ParseBlockFlags;


typedef struct {
    OperatorKind        op_kind;
    ASTExpression_Call* expr;
} Operand;

DEF_ARRAY(Operand);

bool parse_type(ParserContext* context, ASTType* typename);
ASTExpression* parse_expression(ParserContext* context);
ASTExpression_Block* parse_block_expression(ParserContext* context, ParseBlockFlags block_flags);
ASTFunction* parse_function(ParserContext* context);
ASTExpression_Enum* parse_enum(ParserContext* context, SourceLocation loc);
ASTExpression_Struct* parse_struct(ParserContext* context, SourceLocation loc);


#define _set_macro_loc context->parserUtil.c_location.path = __FILE__, context->parserUtil.c_location.line = __LINE__
#define match_rune(RUNE)      ( _set_macro_loc, _match_rune(&context->parserUtil, RUNE, false) )
#define match_word(WORD)      ( _set_macro_loc, _match_word(&context->parserUtil, WORD, false) )
#define match_string()        ( _set_macro_loc, _match_string(&context->parserUtil, &context->parserUtil.temp_string, false), context->parserUtil.temp_string )
#define match_int(PTR)        ( _set_macro_loc, _match_int(&context->parserUtil, PTR, false) )
#define match_float(PTR)      ( _set_macro_loc, _match_float(&context->parserUtil, PTR, false) )
#define match_id()            ( _set_macro_loc, _match_id(&context->parserUtil, &context->parserUtil.temp_cstring, false), context->parserUtil.temp_cstring )
#define try_match_rune(RUNE)  ( _set_macro_loc, _match_rune(&context->parserUtil, RUNE, true) )
#define try_match_id(PTR)     ( _set_macro_loc, _match_id(&context->parserUtil, PTR, true) )
#define try_match_int(PTR)    ( _set_macro_loc, _match_int(&context->parserUtil, PTR, true) )
#define try_match_float(PTR)  ( _set_macro_loc, _match_float(&context->parserUtil, PTR, true) )
#define try_match_string(PTR) ( _set_macro_loc, _match_string(&context->parserUtil, PTR, true) )
#define try_match_word(WORD)  ( _set_macro_loc, _match_word(&context->parserUtil, WORD, true) )
#define peek_rune(N)    _peek_rune(&context->parserUtil, N)
#define advance()       _advance(&context->parserUtil)
#define srcloc()        _srcloc(&context->parserUtil)
#define skip_space()    _skip_space(&context->parserUtil)
#define headpos()       _headpos(&context->parserUtil)
#define restorepos(POS) context->parserUtil.head = POS;

#define parse_error(TOK, FMT, ...) do { (context->parserUtil.c_location.path = __FILE__, context->parserUtil.c_location.line = __LINE__, _parse_error(&context->parserUtil, TOK, FMT __VA_OPT__(,)  __VA_ARGS__)); } while (0)

#ifdef TRACY_ENABLE
    #define PROFILE_START() TracyCZone(zone, 1); push_profile_zone(&context->parserUtil, zone)
    #define PROFILE_END() TracyCZoneEnd(zone); pop_profile_zone(&context->parserUtil)
#else
    #define PROFILE_START()
    #define PROFILE_END()
#endif



Result parse_import(Compilation* compilation, Import* import, AST** out_ast) {
    TracyCZone(zone, 1);
    // We implement this recursively because it's easier to debug issues
    Result result = {};
    result.kind = SUCCESS;
    result.message.ptr = NULL;
    result.message.max = 0;
    result.message.len = 0;

    AST* ast = HEAP_ALLOC_OBJECT(AST);
    ast->import = import;

    ParserContext _context = {0};
    ParserContext* context = &_context;
    context->import = import;
    context->compilation = compilation;
    context->driver = compilation->driver;
    context->ast = ast;
    init_parser_util(&context->parserUtil, compilation, import);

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

        ast->global_block = parse_block_expression(context, IN_FILE_SCOPE);

        *out_ast = ast;
    } else {
        cleanup_profile_zones(&context->parserUtil);

        int line, column;
        string code;
        bool yes = compute_source_info(import, context->parserUtil.bad_location, &line, &column, &code);

        char buffer[1024];
        int len = 0;
        len += snprintf(buffer + len, sizeof(buffer) - len, "\033[37m%s:%d\033[0m\n", context->parserUtil.c_location.path, context->parserUtil.c_location.line);
        len += snprintf(buffer + len, sizeof(buffer) - len, "\033[31m%s:%d:%d:\033[0m %s\n%s", import->path.ptr, line, column, context->parserUtil.error_message, code.ptr);
        result.kind = FAILURE;
        result.message = string_clone_cptr(buffer);
    }
    TracyCZoneEnd(zone);
    return result;
}

ASTExpression_Block* parse_block_expression(ParserContext* context, ParseBlockFlags block_flags) {
    PROFILE_START();

    bool in_file_scope = block_flags & IN_FILE_SCOPE;
    bool in_case_scope = block_flags & IN_CASE_SCOPE;

    skip_space();

    // const TokenExt* block_tok = peek(0);
    SourceLocation block_loc = srcloc();
    if (!in_file_scope && !in_case_scope) {
        match_rune('{');
        skip_space();
    }
    
    CREATE_EXPR(block_expr, ASTExpression_Block, EXPR_BLOCK, block_loc);
    block_expr->parent = context->previous_block;
    context->previous_block = block_expr;

    bool sharedAnot = false;

    while (true) {
        skip_space();
        SourceLocation tok_loc = srcloc();
        Rune tok = peek_rune(0);

        if (tok == EOF_RUNE && in_file_scope) {
            break;
        }

        if (tok == '@') {
            advance();
            ASTAnnotation anot = {};
            
            cstring anot_name = match_id();
            anot.name = string_clone_cstr(anot_name);

            Rune tok_start = peek_rune(0);
            if (tok_start == '(') {
                advance();
                u32 tok_start_pos = headpos();
                u32 tok_end_pos = -1;
                Rune tok_end = EOF_RUNE;
                int depth = 1;
                while (true) {
                    tok_end_pos = headpos();
                    tok_end = peek_rune(0);
                    if (tok_end == EOF_RUNE) {
                        SourceLocation loc = srcloc();
                        parse_error(loc, "Sudden end of file in annotantion");
                        break;
                    } else if (tok_end == '(') {
                        depth++;
                    } else if (tok_end == ')') {
                        depth--;
                        if (depth == 0) {
                            advance();
                            break;
                        }
                    }
                    advance();
                }

                if (tok_end_pos - tok_start_pos > 0) {
                    anot.content = string_clone(context->import->text.ptr + tok_start_pos, tok_end_pos - tok_start_pos);
                }
            }

            if (DUMP_PARSE_STAGE()) {
                debug("ANOT %s '%.*s'\n", anot.name.ptr, anot.content.len, anot.content.ptr);
            }

            if (string_equal_cstr(anot_name, "share")) {
                sharedAnot = true;
            }

            // TODO: Add annotations to the AST
            continue;
        }

        if(try_match_word(K_IMPORT)) {
            // advance();
            skip_space();
            
            SourceLocation path_loc = srcloc();
            string path = match_string();
            skip_space();
            
            string resolved_path = comp_resolve_import_path(context->compilation, context->import, cstr(path));
            if (resolved_path.len == 0) {
                parse_error(path_loc, "Could not resolve path '%s'. Use 'import \"linux\"' to resolve from import directories, use 'import \"./hello.bsn\"' to resolve from relative directory relative to current source file.", path.ptr);
            }
        
            ASTImport new_import = {};
            new_import.location = path_loc;
            new_import.shared = sharedAnot;
            sharedAnot = false; // consume annotation

            Import* foundImport = compilation_find_import_by_path(context->compilation, cstr(resolved_path));
            if (foundImport) {
                new_import.import = foundImport;
            } else {
                Task task = {};
                task.kind = TASK_PARSE;
                task.compilation = context->compilation;
                task.parse.import = driver_create_import_id(context->driver, cstr(resolved_path));
                compilation_add_import(context->compilation, task.parse.import);

                string_cleanup(&resolved_path);

                Task* pTask = driver_create_task(context->driver, &task);
                array_push(&context->ast->tasks, &pTask);
                driver_mark_task_ready(context->driver, pTask, false);
                new_import.import = task.parse.import;
            }
            
            // @TODO Implement annotation '@external(libc) import "unistd.h"'
            //   We don't reserve T_FROM anymore
            // tok = peek(0);
            // if (tok->kind == T_FROM) {
            //     advance();
            //     parse_error(tok, "@TODO implement 'import \"main\" from lib'");
            // }

            if (try_match_word(K_AS)) {
                skip_space();
                cstring name = match_id();
                new_import.name = string_clone_cstr(name);
            }

            array_push(&block_expr->imports, &new_import);

        } else if(try_match_word(K_LIBRARY)) {
            // advance();
            skip_space();
            
            SourceLocation path_loc = srcloc();
            string path = match_string();
            skip_space();

            ASTLibrary new_library = {};
            new_library.location = path_loc;
            new_library.library_name = path;

            if (try_match_word(K_AS)) {
                skip_space();
                cstring name = match_id();
                new_library.name = string_clone_cstr(name);
            }
            
            array_push(&block_expr->libraries, &new_library);

        } else if (try_match_word(K_GLOBAL)) {
            skip_space();
            
            SourceLocation name_loc = srcloc();
            cstring name = match_id();
            skip_space();
            
            match_rune(':');
            skip_space();
            
            ASTGlobal* data_object = HEAP_ALLOC_OBJECT(ASTGlobal);
            data_object->location = name_loc;
            data_object->name = string_clone_cstr(name);
            

            bool res = parse_type(context, &data_object->type_name);
            ASSERT(res);
            
            Rune equal_tok = peek_rune(0);
            if (equal_tok == '=') {
                advance();
                skip_space();
                data_object->value = parse_expression(context);
            }

            array_push(&block_expr->globals, &data_object);
        } else if (try_match_word(K_CONST)) {
            skip_space();
            
            SourceLocation name_loc = srcloc();
            cstring name = match_id();
            skip_space();
            
            ASTConstant* data_object = HEAP_ALLOC_OBJECT(ASTConstant);
            data_object->location = name_loc;
            data_object->name = string_clone_cstr(name);

            Rune colon_tok = peek_rune(0);
            if (colon_tok == ':') {
                advance();
                skip_space();
                bool res = parse_type(context, &data_object->type_name);
                ASSERT(res);
            }
            
            match_rune('=');
            skip_space();
            data_object->value = parse_expression(context);
            
            array_push(&block_expr->constants, &data_object);

        } else if (try_match_word(K_FN)) {
            skip_space();
            
            ASTFunction* function = parse_function(context);
            array_push(&block_expr->functions, &function);

        } else if (try_match_rune('}')) {
            if (!in_file_scope) {
                break;
            }
            parse_error(tok_loc, "Unexpected closing brace. (at file scope)");
        } else if (try_match_word(K_CASE) || try_match_word(K_DEFAULT)) {
            if (in_case_scope) {
                break;
            }
            parse_error(tok_loc, "'case' and 'default' is only allowed in switch scopes.");
        } else {
            u32 saved_pos = headpos();

            cstring name;
            bool matched_id = try_match_id(&name);
            skip_space();
            if (matched_id && peek_rune(0) == ':') {
                advance(); // skip :

                if (peek_rune(0) == ':') {
                    advance(); // skip :
                    skip_space();
                    
                    ASTExpression* rvalue = parse_expression(context);
                    
                    ASTBinding* binding = HEAP_ALLOC_OBJECT(ASTBinding);
                    binding->name = string_clone_cstr(name);
                    binding->expr = rvalue;
                    array_push(&block_expr->bindings, &binding);

                } else {
                    skip_space();
                    
                    ASTVariable* data_object = HEAP_ALLOC_OBJECT(ASTVariable);
                    data_object->location = tok_loc;
                    data_object->name = string_clone_cstr(name);

                    Rune equal_tok = peek_rune(0);
                    if (equal_tok != '=') {
                        SourceLocation equal_tok_loc = srcloc();
                        bool res = parse_type(context, &data_object->type_name);
                        if (!res) {
                            // @TODO The parse type function should throw error. No need for this?
                            parse_error(equal_tok_loc, "Type is bad.");
                        }
                        skip_space();
                    }
                    
                    equal_tok = peek_rune(0);
                    SourceLocation equal_tok_loc = srcloc();
                    if (equal_tok == '=') {
                        advance();
                        skip_space();

                        ASTExpression* rvalue = parse_expression(context);

                        CREATE_EXPR(expr_lval, ASTExpression_Identifier, EXPR_IDENTIFIER, tok_loc);
                        expr_lval->name = string_clone_cstr(name);

                        CREATE_EXPR(expr_assign, ASTExpression_Assign, EXPR_ASSIGN, equal_tok_loc);
                        expr_assign->ref = (ASTExpression*) expr_lval;
                        expr_assign->value = rvalue;

                        array_push(&block_expr->expressions, (ASTExpression**)&expr_assign);
                    }

                    array_push(&block_expr->variables, &data_object);
                }
            } else {
                restorepos(saved_pos);

                ASTExpression* expr = parse_expression(context);
                skip_space();
                
                SourceLocation equal_tok_loc = srcloc();
                Rune equal_tok = peek_rune(0);
                if (equal_tok == '=') {
                    advance();
                    skip_space();
                    ASTExpression* rvalue = parse_expression(context);

                    CREATE_EXPR(expr_assign, ASTExpression_Assign, EXPR_ASSIGN, equal_tok_loc);
                    expr_assign->ref = expr;
                    expr_assign->value = rvalue;

                    array_push(&block_expr->expressions, (ASTExpression**)&expr_assign);
                } else {
                    array_push(&block_expr->expressions, &expr);
                }
            }
        }
    }

    if (!in_file_scope && !in_case_scope) {
        skip_space();
        // match_rune('}');
    }

    context->previous_block = block_expr->parent;
    
    PROFILE_END();
    return block_expr;
}

int op_precedence(int op_kind) {
    // @TODO Table?
    switch(op_kind) {
        case EXPR_OP_BITWISE_LSHIFT:
        case EXPR_OP_BITWISE_RSHIFT:
            return 9;
        case EXPR_OP_BITWISE_AND:
            return 7;
        case EXPR_OP_BITWISE_XOR:
            return 8;
        case EXPR_OP_BITWISE_OR:
            return 6;
        case EXPR_OP_MUL:
        case EXPR_OP_DIV:
        case EXPR_OP_MODULO:
            return 5;
        case EXPR_OP_ADD:
        case EXPR_OP_SUB:
            return 4;
        case EXPR_OP_LESS:
        case EXPR_OP_GREATER:
        case EXPR_OP_LESS_EQUAL:
        case EXPR_OP_GREATER_EQUAL:
            return 3;
        case EXPR_OP_EQUAL:
        case EXPR_OP_NOT_EQUAL:
            return 2;
        case EXPR_OP_LOGICAL_AND:
            return 1;
        case EXPR_OP_LOGICAL_OR:
            return 0;
        default: break;
    }
    fprintf(stderr, "Missing operator precedence: %d (operator enum)\n", op_kind);
    ASSERT(false);
    return 0;
}

ASTExpression* parse_expression(ParserContext* context) {
    PROFILE_START();

    // const TokenExt* tok = peek(0);

    // TODO: Parse annotations

    ASTExpression* ret_expr;

    skip_space();

    SourceLocation tok_loc = srcloc();
    if (try_match_word(K_RETURN)) {
        skip_space();

        ASTExpression_Return* out_expr = HEAP_ALLOC_OBJECT(ASTExpression_Return);
        out_expr->kind                 = EXPR_RETURN;
        out_expr->location             = tok_loc;

        SourceLocation tok0_loc = srcloc();
        Rune tok0 = peek_rune(0);
        ASTExpression* expr = NULL;
        // if ((tok->flags & TF_POST_NEWLINE) || tok0->kind == ';') {
        if (tok0 == ';') {
            advance();
            // no expression
        } else {
            while (1) {
                expr = parse_expression(context);
                if (!expr) {
                    parse_error(tok0_loc, "Expected an expression (if condition).");
                }
                skip_space();

                array_push(&out_expr->exprs, &expr);

                tok0_loc = srcloc();
                tok0 = peek_rune(0);
                if (tok0 == ',') {
                    advance();
                    continue;
                }
                break;
            }
        }

        ret_expr = (ASTExpression*)out_expr;

    } else if (try_match_word(K_IF)) {
        skip_space();

        CREATE_EXPR(out_expr, ASTExpression_If, EXPR_IF, tok_loc)

        SourceLocation tok0_loc = srcloc();
        ASTExpression* expr = parse_expression(context);
        if (!expr)
            parse_error(tok0_loc, "Expected an expression (if condition).");
        skip_space();

        SourceLocation tok1_loc = srcloc();
        ASTExpression* body = parse_expression(context);
        if (!body)
            parse_error(tok1_loc, "Expected an expression (if body).");
        skip_space();

        ASTExpression* else_body = NULL;

        // const TokenExt* tok2 = peek(0);
        if (try_match_word(K_ELSE)) {
            skip_space();
            
            SourceLocation else_expr_tok_loc = srcloc();
            // const TokenExt* else_expr_tok = peek(0);
            else_body = parse_expression(context);
            if (!else_body) {
                parse_error(else_expr_tok_loc, "Expected an expression (else body).");
            }
        }
        
        out_expr->condition_expr   = expr;
        out_expr->body_expr        = body;
        out_expr->else_expr        = else_body;

        ret_expr = (ASTExpression*)out_expr;
    
    } else if (try_match_word(K_SWITCH)) {
        skip_space();
        
        SourceLocation tok0_loc = srcloc();
        // const TokenExt* tok0 = peek(0);
        ASTExpression* expr = parse_expression(context);
        if (!expr)
            parse_error(tok0_loc, "Expected an expression (if condition).");
        skip_space();
        
        match_rune('{');
        
        CREATE_EXPR(out_expr, ASTExpression_Switch, EXPR_SWITCH, tok0_loc)
        out_expr->selector = expr;

        bool has_default = false;

        while (true) {
            skip_space();
            SourceLocation tok_loc = srcloc();
            Rune tok = peek_rune(0);

            ASTExpression_Switch_Case switch_case = {};

            if (tok == '}') {
                advance();
                break;

            } else if(try_match_word(K_CASE)) {
                skip_space();
                
                while (true) {
                    ASTExpression* expr = parse_expression(context);
                    skip_space();
                    array_push(&switch_case.conditions, &expr);

                    Rune tok = peek_rune(0);
                    if (tok != ',') {
                        break;
                    }
                    advance();
                }
                skip_space();
                
                u32 saved_pos = headpos();
                Rune tok0 = peek_rune(0);
                if (tok0 == '}' || try_match_word(K_CASE) || try_match_word(K_DEFAULT)) {
                    restorepos(saved_pos);
                    // no body
                } else {
                    switch_case.body = (ASTExpression*)parse_block_expression(context, IN_CASE_SCOPE);
                }

            } else if(try_match_word(K_DEFAULT)) {
                skip_space();
                
                if (has_default) {
                    // @TODO Show location of previous default case.
                    parse_error(tok_loc, "Switch may only have one default case.");
                }
                has_default = true;
                
                u32 saved_pos = headpos();
                Rune tok0 = peek_rune(0);
                if (tok0 == '}' || try_match_word(K_CASE) || try_match_word(K_DEFAULT)) {
                    restorepos(saved_pos);
                    // no body
                } else {
                    switch_case.body = (ASTExpression*)parse_block_expression(context, IN_CASE_SCOPE);
                }
                
            } else {
                parse_error(tok_loc, "Expected '}' to close switch or 'case' to define a case and some code to run.");
            }
            array_push(&out_expr->cases, &switch_case);
        }

        ret_expr = (ASTExpression*)out_expr;

    } else if (try_match_word(K_FOR)) {
        skip_space();

        // @TODO Reverse annotation

        // const TokenExt* tok0 = peek(0);
        // const TokenExt* tok1 = peek(1);
        // const TokenExt* tok2 = peek(2);
        // const TokenExt* tok3 = peek(3);

        // for NR,IT in ITEMS BODY
        // for IT in ITEMS BODY
        // for ITEMS BODY

        string index_name = {};
        string item_name = {};

        u32 saved_pos = headpos();

        bool succcess = false;
        cstring name0;
        bool matched_id = try_match_id(&name0);
        if (matched_id) {
            skip_space();
            Rune comma_tok = peek_rune(0);
            if (comma_tok == ',') {
                advance();
                skip_space();
                cstring name1;
                matched_id = try_match_id(&name1);
                if (matched_id) {
                    skip_space();
                    if (try_match_word(K_IN)) {
                        item_name = string_clone_cstr(name0);
                        index_name = string_clone_cstr(name1);
                        succcess = true;
                    }
                }
            }
        }

        if (!succcess) {
            restorepos(saved_pos);
            
            cstring name0;
            matched_id = try_match_id(&name0);
            if (matched_id) {
                skip_space();
                if (try_match_word(K_IN)) {
                    index_name = string_clone_cptr("nr");
                    item_name = string_clone_cstr(name0);
                    succcess = true;
                }
            }
        }
        
        if (!succcess) {
            index_name = string_clone_cptr("nr");
            item_name = string_clone_cptr("it");
        }
        skip_space();

        ASTExpression* cond = parse_expression(context);
        skip_space();
        
        ASTExpression* body = parse_expression(context);

        CREATE_EXPR(expr, ASTExpression_For, EXPR_FOR, tok_loc);
        expr->index_name        = index_name;
        expr->item_name         = item_name;
        expr->condition_expr    = cond;
        expr->body_expr         = body;

        ret_expr = (ASTExpression*)expr;

    } else if (try_match_word(K_WHILE)) {
        skip_space();
        
        ASTExpression* cond = NULL;
        
        Rune tok0 = peek_rune(0);
        if (tok0 == '{') {
            // infinite loop, no condition
        } else {
            cond = parse_expression(context);
        }
        skip_space();

        ASTExpression* body = parse_expression(context);

        CREATE_EXPR(expr, ASTExpression_While, EXPR_WHILE, tok_loc);
        expr->condition_expr   = cond;
        expr->body_expr        = body;
        
        ret_expr = (ASTExpression*)expr;

    // } else if (tok->kind == '#') {
    //     // compile time expression
    //     advance();

    //     if(IS_COMPTIME()) {
    //         parse_error(tok, "Nesting compile time expressions is not allowed.");
    //     }

    //     ComptimeKind compttime_kind = COMPTIME_NORMAL;

    //     tok = peek(0);
    //     if (match_word(K_IDENTIFIER)) {
    //         cstring data = DATA_FROM_TOKEN(tok);
            
    //         if(string_equal_cstr(data, "emit")) {
    //             advance();
    //             compttime_kind = COMPTIME_EMIT;
    //         } else if(string_equal_cstr(data, "eval")) {
    //             advance();
    //             compttime_kind = COMPTIME_EVAL;
    //         }
    //     }

    //     enter_comptime_mode(context, compttime_kind);
    //     ASTExpression* node = parse_expression(context);
    //     exit_comptime_mode(context);

    //     // Find out from current imports which 

    //     // generate code
    } else if (try_match_word(K_CONTINUE)) {
        // skip_space();

        CREATE_EXPR(expr, ASTExpression_Continue, EXPR_CONTINUE, tok_loc);
        
        ret_expr = (ASTExpression*)expr;
    } else if (try_match_word(K_BREAK)) {
        // skip_space();
        
        CREATE_EXPR(expr, ASTExpression_Break, EXPR_BREAK, tok_loc);
        
        ret_expr = (ASTExpression*)expr;

    } else if (try_match_word(K_ENUM)) {
        skip_space();
        
        ASTExpression_Enum* enu = parse_enum(context, tok_loc);
        enu->type = register_type(context->compilation->typeTree, TYPE_ENUM, cstr(enu->name));
        enu->type->enym.enym = enu;
        // array_push(&block_expr->enums, &enu);

        ret_expr = enu;

    } else if (try_match_word(K_STRUCT)) {
        skip_space();
        
        ASTExpression_Struct* struc = parse_struct(context, tok_loc);
        // struc->type = register_type(context->compilation->typeTree, TYPE_STRUCT, cstr(struc->name));
        struc->type = register_type(context->compilation->typeTree, TYPE_STRUCT, (cstring){});
        struc->type->strukt.strukt = struc;
        // array_push(&block_expr->structs, &struc);

        ret_expr = struc;

    } else {
        
        Array_ASTExpressionP exprs;
        array_init(&exprs, 8);

        Array_Operand ops;
        array_init(&ops, 8);

        bool expect_value = true;
        bool end_of_expression = false;

        while (true) {
            skip_space();
            SourceLocation tok0_loc = srcloc();
            Rune tok0 = peek_rune(0);
            Rune tok1 = peek_rune(1);

            if (tok0 == EOF_RUNE) {
                // parse_error(tok0_loc, "End of file when parsing expression.");
                SourceLocation block_loc = context->previous_block->location;
                parse_error(block_loc, "End of file when parsing expression. Is the block closed?");
            }

            cstring id_name;
            
            if (expect_value) {
                i64 int_value;
                double float_value;
                string str_value;
                if (try_match_id(&id_name)) {
                    // advance();

                    // cstring name = DATA_FROM_IDENTIFIER(tok0);
                    if (string_equal_cstr(id_name, "__FUNC__")) {
                        CREATE_EXPR(expr, ASTExpression_Literal, EXPR_LITERAL, tok0_loc);
                        expr->literal_kind = EXPR_LITERAL_STRING;

                        if (context->current_function) {
                            expr->string_value = string_clone_cstr(cstr(context->current_function->name));
                        } else {
                            // @TODO No function means top scope.
                            //    Would empty string be better?
                            expr->string_value = string_clone_cptr("__topexpr__");
                        }

                        array_push(&exprs, (ASTExpression**)&expr);
                    } else if (string_equal_cstr(id_name, "__LINE__")) {
                        CREATE_EXPR(expr, ASTExpression_Literal, EXPR_LITERAL, tok0_loc);
                        expr->literal_kind = EXPR_LITERAL_STRING;

                        // SourceLocation loc = location_from_token(tok0);
                        int line = 0;
                        bool res = compute_source_info(context->import, tok0_loc, &line, NULL, NULL);
                        ASSERT(res);
                        
                        char buffer[13];
                        snprintf(buffer, sizeof(buffer), "%d", line);
                        expr->string_value = string_clone_cptr(buffer);

                        array_push(&exprs, (ASTExpression**)&expr);
                    } else if (string_equal_cstr(id_name, "__COLUMN__")) {
                        CREATE_EXPR(expr, ASTExpression_Literal, EXPR_LITERAL, tok0_loc);
                        expr->literal_kind = EXPR_LITERAL_STRING;

                        // SourceLocation loc = location_from_token(tok0);
                        int column = 0;
                        bool res = compute_source_info(context->import, tok0_loc, NULL, &column, NULL);
                        ASSERT(res);

                        char buffer[13];
                        snprintf(buffer, sizeof(buffer), "%d", column);
                        expr->string_value = string_clone_cptr(buffer);

                        array_push(&exprs, (ASTExpression**)&expr);
                    } else if (string_equal_cstr(id_name, "__FILE__")) {
                        CREATE_EXPR(expr, ASTExpression_Literal, EXPR_LITERAL, tok0_loc);
                        expr->literal_kind = EXPR_LITERAL_STRING;
                        expr->string_value = string_clone_cstr(cstr(context->import->path));

                        array_push(&exprs, (ASTExpression**)&expr);
                    } else {
                        CREATE_EXPR(expr, ASTExpression_Identifier, EXPR_IDENTIFIER, tok0_loc);
                        expr->name = string_clone_cstr(id_name);
                        array_push(&exprs, (ASTExpression**)&expr);
                    }
                } else if (try_match_float(&float_value)) {
                    CREATE_EXPR(expr, ASTExpression_Literal, EXPR_LITERAL, tok0_loc);
                    expr->literal_kind = EXPR_LITERAL_FLOAT;
                    expr->float_value = float_value;

                    array_push(&exprs, (ASTExpression**)&expr);
                } else if (try_match_int(&int_value)) {

                    CREATE_EXPR(expr, ASTExpression_Literal, EXPR_LITERAL, tok0_loc);
                    expr->literal_kind = EXPR_LITERAL_INTEGER;
                    expr->int_value = int_value;

                    array_push(&exprs, (ASTExpression**)&expr);
                } else if (try_match_string(&str_value)) {
                    CREATE_EXPR(expr, ASTExpression_Literal, EXPR_LITERAL, tok0_loc);
                    expr->literal_kind = EXPR_LITERAL_STRING;

                    // cstring text = DATA_FROM_STRING(tok0);
                    // expr->string_value = string_clone_cstr(text);
                    expr->string_value = str_value;

                    array_push(&exprs, (ASTExpression**)&expr);
                } else if (tok0 == '[') {
                    advance();
                    skip_space();
                    
                    CREATE_EXPR(expr, ASTExpression_Initializer, EXPR_INITIALIZER, tok0_loc);

                    while (true) {
                        Rune tok = peek_rune(0);

                        if (tok == ']') {
                            advance();
                            break;
                        }

                        ASTExpression_Initializer_Element element = {};
                        
                        u32 saved_pos = headpos();
                        cstring name;
                        bool matched_id = try_match_id(&name);
                        skip_space();
                        Rune tok1 = peek_rune(0);
                        if (matched_id && tok1 == '=') {
                            advance();
                            skip_space();
                            // advance();
                            // cstring name = DATA_FROM_IDENTIFIER(tok);
                            element.name = string_clone_cstr(name);
                        } else {
                            restorepos(saved_pos);
                        }

                        element.expr = parse_expression(context);
                        array_push(&expr->elements, &element);

                        SourceLocation tok_loc = srcloc();
                        tok = peek_rune(0);
                        if (tok == ']') {
                            continue;
                        } else if (tok == ',') {
                            advance();
                            continue;
                        } else {
                            parse_error(tok_loc, "Expected ',' or ']' to end or continue initializer.");
                        }
                    }

                    array_push(&exprs, (ASTExpression**)&expr);
                } else if (tok0 == '{') {
                    ASTExpression* expr = (ASTExpression*)parse_block_expression(context, 0);

                    array_push(&exprs, &expr);
                } else if (tok0 == '(') {
                    advance();

                    ASTExpression* expr = parse_expression(context);

                    match_rune(')');

                    array_push(&exprs, &expr);
                } else if (tok0 == '-') {
                    advance();

                    Operand newop = {};
                    CREATE_EXPR(expr, ASTExpression_Call, EXPR_CALL, tok0_loc);
                    expr->name = string_clone_cptr("-V");
                    newop.op_kind = EXPR_OP_UNARY_SUB;
                    newop.expr = expr;

                    array_push(&ops, &newop);
                    continue;
                } else {
                    parse_error(tok0_loc, "Not a valid token for expression (primary value)");
                }
                expect_value = false;
                continue;
            } else {
                ASTExpression_Call* unary_call_expr = NULL;
                // @TODO Check if token has whitespace before it.

                if (tok0 == '&') {
                // if (tok0 == '&' && !HAS_PRE_WHITESPACE(tok0)) {
                    SET_EXPR(unary_call_expr, ASTExpression_Call, EXPR_CALL, tok0_loc);
                    unary_call_expr->name = string_clone_cptr("V&");
                // } else if (tok0 == '^' && !HAS_PRE_WHITESPACE(tok0)) {
                } else if (tok0 == '^') {
                // } else if (tok0 == '^' || tok0 == '*') {
                    SET_EXPR(unary_call_expr, ASTExpression_Call, EXPR_CALL, tok0_loc);
                    unary_call_expr->name = string_clone_cptr("V^");
                } else if (tok0 == '~') {
                    SET_EXPR(unary_call_expr, ASTExpression_Call, EXPR_CALL, tok0_loc);
                    unary_call_expr->name = string_clone_cptr("V~");
                } else if (tok0 == '!') {
                    SET_EXPR(unary_call_expr, ASTExpression_Call, EXPR_CALL, tok0_loc);
                    unary_call_expr->name = string_clone_cptr("V!");
                }
                if (unary_call_expr) {
                    advance();
                    
                    ASTExpression_Call_Argument argument = {};
                    argument.expr = exprs.ptr[exprs.len-1];
                    argument.location = tok0_loc;
                    array_push(&unary_call_expr->arguments, &argument);
                    exprs.ptr[exprs.len-1] = (ASTExpression*)unary_call_expr;
                    continue;
                }

                Operand operand = {};
                ASTExpression_Call* binary_call_expr = NULL;

                #define SINGLE_OP(OP_KIND, FN_NAME) \
                    SET_EXPR(binary_call_expr, ASTExpression_Call, EXPR_CALL, tok0_loc); \
                    binary_call_expr->name = string_clone_cptr(FN_NAME); \
                    operand.op_kind = OP_KIND;
                #define DOUBLE_OP(OP_KIND, FN_NAME) \
                    advance(); \
                    SET_EXPR(binary_call_expr, ASTExpression_Call, EXPR_CALL, tok0_loc); \
                    binary_call_expr->name = string_clone_cptr(FN_NAME); \
                    operand.op_kind = OP_KIND;
                
                if (tok0 == '+') {
                    SINGLE_OP(EXPR_OP_ADD, "V+V")
                } else if (tok0 == '-') {
                    SINGLE_OP(EXPR_OP_SUB, "V-V")
                } else if (tok0 == '*') {
                    SINGLE_OP(EXPR_OP_MUL, "V*V")
                } else if (tok0 == '/') {
                    SINGLE_OP(EXPR_OP_DIV, "V/V")
                } else if (tok0 == '%') {
                    SINGLE_OP(EXPR_OP_MODULO, "V%V")
                } else if (tok0 == '&' && tok1 == '&') {
                    DOUBLE_OP(EXPR_OP_LOGICAL_AND, "V&&V")
                } else if (tok0 == '|' && tok1 == '|') {
                    DOUBLE_OP(EXPR_OP_LOGICAL_OR, "V||V")
                } else if (tok0 == '=' && tok1 == '=') {
                    DOUBLE_OP(EXPR_OP_EQUAL, "V==V")
                } else if (tok0 == '!' && tok1 == '=') {
                    DOUBLE_OP(EXPR_OP_NOT_EQUAL, "V!=V")
                } else if (tok0 == '<' && tok1 == '=') {
                    DOUBLE_OP(EXPR_OP_LESS_EQUAL, "V<=V")
                } else if (tok0 == '>' && tok1 == '=') {
                    DOUBLE_OP(EXPR_OP_GREATER_EQUAL, "V>=V")
                } else if (tok0 == '<' && tok1 == '<') {
                    DOUBLE_OP(EXPR_OP_BITWISE_LSHIFT, "V<<V")
                } else if (tok0 == '>' && tok1 == '>') {
                    DOUBLE_OP(EXPR_OP_BITWISE_RSHIFT, "V>>V")
                } else if (tok0 == '<') {
                    DOUBLE_OP(EXPR_OP_LESS, "V<V")
                } else if (tok0 == '>') {
                    DOUBLE_OP(EXPR_OP_GREATER, "V>V")
                } else if (tok0 == '^') {
                    DOUBLE_OP(EXPR_OP_BITWISE_XOR, "V^V")
                } else if (tok0 == '&') {
                    DOUBLE_OP(EXPR_OP_BITWISE_AND, "V&V")
                } else if (tok0 == '|') {
                    DOUBLE_OP(EXPR_OP_BITWISE_OR, "V|V")
                } else if (tok0 == '.') {
                    advance();
                    skip_space();
                    cstring name = match_id();

                    CREATE_EXPR(expr, ASTExpression_Member, EXPR_MEMBER, tok0_loc);
                    expr->name = string_clone_cstr(name);

                    ASTExpression* last_expr = array_last(&exprs);
                    expr->expr = last_expr;
                    exprs.ptr[exprs.len-1] = (ASTExpression*)expr;
                    continue;
                } else if (tok0 == ':') {
                    advance();
                    skip_space();
                    CREATE_EXPR(expr, ASTExpression_Cast, EXPR_CAST, tok0_loc);
                    
                    // @TODO Provide good error message.
                    //   "ERROR: Expected type" is terrible.
                    //   "ERROR: Expected type (detected syntax was <expr> : <type> which is a type cast)" would be better.
                    bool res = parse_type(context, &expr->type_name);
                    ASSERT(res);

                    ASTExpression* last_expr = array_last(&exprs);
                    expr->expr = last_expr;
                    exprs.ptr[exprs.len-1] = (ASTExpression*)expr;
                    continue;
                } else {
                    // Array_ASTExpression_Call_PolyArgument polyargs = {};
                    
                    // bool parsed_poly_args = false;
                    // // @TODO Check white for polymorphic functions?
                    // if (tok0 == '<') {
                    // // if (tok0 == '<' && !HAS_PRE_WHITESPACE(tok0)) {
                    //     advance();
                    //     parsed_poly_args = true;
                        
                    //     while (true) {
                    //         skip_space();
                    //         Rune tok = peek_rune(0);
                    //         if (tok == '>') {
                    //             advance();
                    //             break;
                    //         }
                    //         ASTExpression_Call_PolyArgument arg = {};
                    //         arg.expr = parse_expression(context);
                    //         array_push(&polyargs, &arg);
                    //         skip_space();

                    //         SourceLocation tok_loc = srcloc();
                    //         tok = peek_rune(0);

                    //         if (tok == '>') {
                    //             continue;
                    //         } else if (tok == ',') {
                    //             advance();
                    //             continue;
                    //         } else {
                    //             parse_error(tok_loc, "Expected '>' or ',' to continue or end polymorphic arguments.");
                    //         }
                    //     }
                    // }
                    skip_space();

                    // if (tok0 == '(' || parsed_poly_args) {
                    if (tok0 == '(') {
                        match_rune('(');
                        
                        CREATE_EXPR(expr, ASTExpression_Call, EXPR_CALL, tok0_loc);
                        // expr->polymorphic_args = polyargs;
                        
                        while (true) {
                            skip_space();
                            SourceLocation tok_loc = srcloc();
                            Rune tok = peek_rune(0);
                            if (tok == ')') {
                                advance();
                                break;
                            }
                            
                            ASTExpression_Call_Argument arg = {};
                            arg.location = tok_loc;


                            u32 saved_pos = headpos();
                            SourceLocation name_loc = srcloc();
                            cstring name;
                            bool matched_id = try_match_id(&name);
                            skip_space();
                            Rune tok1 = peek_rune(1);

                            if (name.len > 0 && tok1 == '=') {
                                advance();
                                skip_space();
                                arg.name = string_clone_cstr(name);
                                arg.location = name_loc;
                            } else {
                                restorepos(saved_pos);
                            }

                            arg.expr = parse_expression(context);
                            array_push(&expr->arguments, &arg);
                            skip_space();

                            tok_loc = srcloc();
                            tok = peek_rune(0);

                            if (tok == ')') {
                                continue;
                            } else if (tok == ',') {
                                advance();
                                continue;
                            } else {
                                parse_error(tok_loc, "Expected ')' or ',' to continue or end function arguments.");
                            }
                        }

                        ASTExpression* last_expr = array_last(&exprs);
                        expr->expr = last_expr;
                        exprs.ptr[exprs.len-1] = (ASTExpression*)expr;
                        continue;
                    }

                    end_of_expression = true;
                }
                
                if (binary_call_expr) {
                    advance();
                    operand.expr = binary_call_expr;
                    array_push(&ops, &operand);
                }
                expect_value = true;
            }

            while (true) {
                if (ops.len == 0) {
                    break;
                }

                Operand op_last  = array_get(&ops, ops.len-1);
                Operand op_last2 = ops.len >= 2 ? array_get(&ops, ops.len-2) : (Operand){};

                if (op_last.op_kind == EXPR_OP_UNARY_SUB) {
                    ASTExpression_Call_Argument argument = {};
                    argument.location = op_last.expr->location;
                    argument.expr = exprs.ptr[exprs.len-1];
                    array_push(&op_last.expr->arguments, &argument);
                    exprs.ptr[exprs.len-1] = op_last.expr;
                    array_pop(&ops);
                    continue;
                }

                int op_prec = op_precedence(op_last.op_kind);
                int op_prec2 = ops.len >= 2 ? op_precedence(op_last2.op_kind) : -1;

                if (op_last2.expr && op_prec2 >= op_prec) {
                    // COMBINE OP LAST2
                    ASSERT(exprs.len >= 2);

                    ASTExpression* expr0 = array_get(&exprs, exprs.len-1);
                    ASTExpression* expr1 = array_get(&exprs, exprs.len-2);

                    ASTExpression_Call_Argument argument_left = {};
                    argument_left.location = op_last.expr->location;
                    argument_left.expr = expr1;
                    array_push(&op_last2.expr->arguments, &argument_left);
                    
                    ASTExpression_Call_Argument argument_right = {};
                    argument_right.location = op_last.expr->location;
                    argument_right.expr = expr0;
                    array_push(&op_last2.expr->arguments, &argument_right);

                    exprs.ptr[exprs.len-2] = op_last2.expr;

                    array_pop(&exprs);
                    ops.ptr[ops.len-2] = op_last;
                    array_pop(&ops);

                } else if (end_of_expression) {
                    // COMBINE OP LAST
                    ASSERT(exprs.len >= 2);

                    ASTExpression* expr0 = array_get(&exprs, exprs.len-1);
                    ASTExpression* expr1 = array_get(&exprs, exprs.len-2);

                    ASTExpression_Call_Argument argument_left = {};
                    argument_left.location = op_last.expr->location;
                    argument_left.expr = expr1;
                    array_push(&op_last.expr->arguments, &argument_left);
                    
                    ASTExpression_Call_Argument argument_right = {};
                    argument_right.location = op_last.expr->location;
                    argument_right.expr = expr0;
                    array_push(&op_last.expr->arguments, &argument_right);

                    exprs.ptr[exprs.len-2] = op_last.expr;

                    array_pop(&exprs);
                    array_pop(&ops);
                } else {
                    break;
                }
            }

            if (end_of_expression) {
                ASSERT(exprs.len == 1);
                break;
            }
        }

        ret_expr = exprs.ptr[0];
    }
    PROFILE_END();
    return ret_expr;
}


ASTFunction* parse_function(ParserContext* context) {
    PROFILE_START();

    // match_word(K_FN);

    SourceLocation name_loc = srcloc();
    cstring name = match_id();
    // check_error_ext(tok, "Expected an identifier.");
    
    skip_space();

    ASTFunction* out_function = HEAP_ALLOC_OBJECT(ASTFunction);
    out_function->name      = string_clone_cstr(name);
    out_function->location  = name_loc;

    match_rune('(');

    ASTFunction* prev_func = context->current_function;
    context->current_function = out_function;

    // Parse arguments
    while (true) {
        skip_space();
        // const TokenExt* tok_ident = peek(0);
        if (try_match_rune(')')) {
            // advance();
            break;
        }

        SourceLocation field_name_loc = srcloc();
        cstring field_name;
        bool matched_id = try_match_id(&field_name);
        if (matched_id) {
            skip_space();
            match_rune(':');
            skip_space();

            ASTType type_name = {};
            bool res = parse_type(context, &type_name);
            ASSERT(res);
            skip_space();

            Rune tok = peek_rune(0);
            if (tok == ';') {
                advance();
            }
            skip_space();
            ASTFunction_Parameter parameter;
            // cstring field_name      = DATA_FROM_IDENTIFIER(tok_ident);
            parameter.name          = string_clone_cstr(field_name);
            parameter.location      = field_name_loc;
            parameter.default_value = NULL;
            parameter.type_name     = type_name;

            array_push(&out_function->parameters, &parameter);
        } else {
            parse_error(field_name_loc, "Expected a parameter, 'item : i32;'");
        }

        Rune tok = peek_rune(0);
        if (tok == ',') {
            advance();
            continue;
        } else if(tok == ')') {
            continue;
        } else {
            SourceLocation tok_loc = srcloc();
            parse_error(tok_loc, "Expected a ')' or ','");
        }
    }
    skip_space();

    // Parse return values
    Rune tok0 = peek_rune(0);
    Rune tok1 = peek_rune(1);
    if (tok0 == '-' && tok1 == '>') {
        advance();
        advance();
        while (true) {
            skip_space();
            SourceLocation tok0_loc = srcloc();
            // const TokenExt* tok0 = peek(0);
            // const TokenExt* tok1 = peek(1);

            ASTFunction_Parameter parameter = {};
            parameter.location = tok0_loc;

            u32 saved_pos = headpos();

            cstring field_name;
            bool matched_id = try_match_id(&field_name);
            skip_space();
            if (matched_id && try_match_rune(':')) {
                // cstring field_name     = DATA_FROM_IDENTIFIER(tok0);
                parameter.name         = string_clone_cstr(field_name);
                skip_space();
            } else {
                restorepos(saved_pos);
            }
            
            bool res = parse_type(context, &parameter.type_name);
            ASSERT(res);
            skip_space();

            array_push(&out_function->return_values, &parameter);
            
            Rune tok = peek_rune(0);
            if (tok == ';') {
                advance();
                break;
            } else if (tok == '{') {
                break;
            } else if (tok == ',') {
                advance();
                continue;
            } else {
                /* @TODO It is questionable whether we allow an "implicit" semicolon
                     to end an external function declaration.

                    This syntax error:

                        @external(glfw) context(fd: i32) -> i32,
                        
                        error(23)

                    May be confused with this where we return i32 and error type
                    and on the next line we have (23) which is valid expression but
                    it does nothing, this is where user expects the function error(23) to
                    be called but isn't because they accidently put a comma on the declaration.

                        @external(glfw) context(fd: i32) -> i32, error
                        
                        (23) // does nothing, not an allowed expression

                    In this case it's likely fine, we may not allow expression that does nothing
                    to detect such syntax mistakes.
                    The error identifier is either a type or a function, it can't be both and therefore we will get an error either "ERROR: 'error' is not a valid type (return values)" or "ERROR: 'error' in 'error(23)' is not a function."

                    I want to experiment with a clean language with few semi-colons, commas.
                    Perhaps it's a bad idea but that's exactly what i want to find out for myself.

                */
                // parse_error(tok, "Expected a return value, '-> i32, i32'");
                break;
            }
        }
    }
    skip_space();

    Rune tok_body = peek_rune(0);
    if (tok_body == '{') {
        ASTExpression* body = (ASTExpression*)parse_block_expression(context, 0);
        out_function->body = body;
    }
    
    IRFunction empty_func = {};

    IRFunction_id func_id = atomic_array_push(&context->compilation->program->functions, &empty_func);
    IRFunction* ir_func = atomic_array_getptr(&context->compilation->program->functions, func_id);

    ir_func->id = func_id;
    ir_func->name = string_clone_cstr(cstr(out_function->name));
    out_function->ir_function_id = func_id;

    context->current_function = prev_func;
    
    PROFILE_END();
    return out_function;
}

ASTExpression_Enum* parse_enum(ParserContext* context, SourceLocation enum_loc) {
    PROFILE_START();
    // match_word(T_ENUM);

    // advance();

    // SourceLocation name_loc = srcloc();
    // cstring name = match_id();
    skip_space();
    // check_error_ext(tok, "Expected an identifier.");
    
    // cstring name = DATA_FROM_IDENTIFIER(tok);
    
    CREATE_EXPR(out_enum, ASTExpression_Enum, EXPR_ENUM, enum_loc);
    // out_enum->name      = string_clone_cstr(name);
    // out_enum->location  = enum_loc;

    Rune tok = peek_rune(0);
    if (tok == ':') {
        advance();
        skip_space();
        bool res = parse_type(context, &out_enum->baseTypeName);
        ASSERT(res);
        skip_space();
    }

    match_rune('{');

    while (true) {
        skip_space();
        SourceLocation tok_loc = srcloc();
        Rune tok = peek_rune(0);

        cstring member_name;
        bool matched_id = try_match_id(&member_name);
        if (matched_id) {
            skip_space();

            ASTEnum_Member member = {};

            member.name          = string_clone_cstr(member_name);
            member.location      = tok_loc;
            
            Rune tok = peek_rune(0);
            if (tok == '=') {
                advance();
                skip_space();
                member.default_value = parse_expression(context);
                skip_space();
            }

            tok = peek_rune(0);
            if (tok == ',') {
                advance();
            }

            array_push(&out_enum->members, &member);
        } else if (tok == '}') {
            advance();
            break;
        } else {
            parse_error(tok_loc, "Expected a field, 'item = 5,'");
        }
    }
    PROFILE_END();
    return out_enum;
}


ASTExpression_Struct* parse_struct(ParserContext* context, SourceLocation struct_loc) {
    PROFILE_START();
    // match(T_STRUCT);

    // SourceLocation name_loc = srcloc();
    // cstring name = match_id();
    skip_space();

    CREATE_EXPR(out_struct, ASTExpression_Struct, EXPR_STRUCT, struct_loc);
    // out_struct->name      = string_clone_cstr(name);
    // out_struct->location  = struct_loc;

    match_rune('{');

    while (true) {
        skip_space();
        // const TokenExt* tok = peek(0);

        SourceLocation tok_loc = srcloc();
        Rune tok = peek_rune(0);

        cstring field_name;
        bool matched_id = try_match_id(&field_name);

        if (matched_id) {
            // advance();
            skip_space();
            match_rune(':');
            skip_space();

            ASTStruct_Field field = {};
            // cstring field_name = DATA_FROM_IDENTIFIER(tok);
            field.name         = string_clone_cstr(field_name);
            field.location     = tok_loc;
            parse_type(context, &field.type_name);
            
            skip_space();

            array_push(&out_struct->fields, &field);

            Rune tok = peek_rune(0);
            if (tok == ';') {
                advance();
            }

        } else if (tok == '}') {
            advance();
            break;
        } else {
            parse_error(tok_loc, "Expected a field, 'item : i32;'");
        }
        // @TODO Parse function
    }
    PROFILE_END();
    return out_struct;
}


bool parse_type(ParserContext* context, ASTType* typename) {
    PROFILE_START();
    string acc = {};
    // @TODO Disallow 'text: char*int'
    while (true) {
        // skip_space();
        SourceLocation tok_loc = srcloc();
        Rune tok = peek_rune(0);

        cstring type_name;
        bool matched_id = try_match_id(&type_name);
        if (matched_id) {
            // advance();
            // cstring str = DATA_FROM_IDENTIFIER(tok);
            string_append_cstr(&acc, type_name);
        } else if (tok == '*' || tok == '^') {
            advance();
            string_append_char(&acc, '*');
        } else if (tok == '[') {
            Rune tok1 = peek_rune(1);
            if (tok1 == ']') {
                advance();
                advance();
                string_append_cstr(&acc, cstr_cptr("[]"));
            }
            // @TODO not complete here.
        } else {
            if (acc.len == 0)
                parse_error(tok_loc, "Invalid type.");
            break;
        }
    }
    *typename = acc;
    PROFILE_END();
    return true;
}



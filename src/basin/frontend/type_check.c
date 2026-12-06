
#include "basin/frontend/type_check.h"

#include "basin/frontend/ast.h"
#include "basin/frontend/parser.h"
#include "basin/util/bitset.h"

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

    ASTExpression_Block* current_block;

    bool   anyFailedTypeCheck;
    Bitset visitedImportBitset;

    jmp_buf jump_state;
    SourceLocation bad_location;
    CLocation c_location;
    char error_message[512];
    
    // Zones for tracy are cleaned up when long jumping.
    int zones_cap;
    int zones_len;
    TracyCZoneCtx* zones;
} TypeCheckContext;

typedef struct {
    SourceLocation location;
    int importLevel;
} ResolveInfo;

#define DEFAULT_RESOLVE_INFO(LOC) (ResolveInfo){ .location = (LOC) }
// #define DEFAULT_RESOLVE_INFO() (ResolveInfo){ .importId = context->ast->import->import_id, .minId = context->ast->import->import_id }

TypeInstance* resolve_type(TypeCheckContext* context, ASTExpression_Block* block, cstring typeName, ResolveInfo resolveInfo);
TypeInstance* resolve_type_inner(TypeCheckContext* context, ASTExpression_Block* block, cstring typeName, ResolveInfo resolveInfo);
static void walk(TypeCheckContext* context, ASTExpression* _expr);
void type_check_struct(TypeCheckContext* context, ASTStruct* strukt);

void declare_any_failed_type(TypeCheckContext* context) {
    context->anyFailedTypeCheck = true;
}

void declare_any_type_progress(TypeCheckContext* context) {
    context->ast->typeCheckPasses = 0;
}



#define type_error(TOK, FMT, ...) do { (context->c_location.path = __FILE__, context->c_location.line = __LINE__, _type_error(context, false, TOK, FMT __VA_OPT__(,)  __VA_ARGS__)); } while (0)

#define hard_type_error(TOK, FMT, ...) do { (context->c_location.path = __FILE__, context->c_location.line = __LINE__, _type_error(context, true, TOK, FMT __VA_OPT__(,)  __VA_ARGS__)); } while (0)


void _type_error(TypeCheckContext* context, bool hardFailure, SourceLocation loc, char* fmt, ...) {
    if (context->error_message[0] != 0 && !hardFailure) {
        // Already have error.
        // We provide one at a time per import.
        return;
    }

    context->bad_location = loc;
    
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(context->error_message, sizeof(context->error_message), fmt, ap);
    va_end(ap);

    if (hardFailure) {
        longjmp(context->jump_state, 1);
    }
}


Result type_check(Compilation* compilation, AST* ast) {
    TracyCZone(zone, 1);

    Result result = {};
    result.kind = SUCCESS;
    result.message.ptr = NULL;
    result.message.max = 0;
    result.message.len = 0;

    TypeCheckContext context = {0};
    context.compilation = compilation;
    context.driver = compilation->driver;
    context.ast = ast;

    ast->totalTypeCheckPasses++;
    // @TODO  ast->typeCheckPasses = 0; // reset if something changed

    int res = setjmp(context.jump_state);

    // These values (256, 64) have not been chosen for any reason.
    // However, it seems unlikely we will have more than 256 imports.
    int aligned_count = MAX(256, barray_count(&compilation->driver->imports));
    aligned_count = ((aligned_count + 63) & ~(int)63);
    bitset_init(&context.visitedImportBitset, aligned_count);

    // @TODO Resuse bitset allocation. It should exist per thread.

    int prevTypeCheckPasses = ast->typeCheckPasses;

    if (res == 0) {

        walk(&context, (ASTExpression*)ast->global_block);

        if (!context.anyFailedTypeCheck) {
            result.kind = SUCCESS;
        } else if (ast->typeCheckPasses > 0) {
            // error set later
        } else {
            result.kind = RETRY_TYPE_CHECK;
            ast->typeCheckPasses++;
        }
    }

    if (res != 0 || prevTypeCheckPasses > 0) {
        int line, column;
        string code;
        bool yes = compute_source_info(ast->import, context.bad_location, &line, &column, &code);

        char buffer[1024];
        int len = 0;
        len += snprintf(buffer + len, sizeof(buffer) - len, "\033[0;30m%s:%d\033[0m\n", context.c_location.path, context.c_location.line);
        len += snprintf(buffer + len, sizeof(buffer) - len, "\033[31m%s:%d:%d:\033[0m %s\n%s", ast->import->path.ptr, line, column, context.error_message, code.ptr);
        result.kind = FAILURE;
        result.message = string_clone_cptr(buffer);
        ast->typeCheckPasses++;
    }

    bitset_cleanup(&context.visitedImportBitset);

    TracyCZoneEnd(zone);
    return result;
}


void walk(TypeCheckContext* context, ASTExpression* _expr) {

    ASTExpression_Block* prev_block = context->current_block;

    switch (_expr->kind) {
        case EXPR_BLOCK: {
            ASTExpression_Block* expr = (ASTExpression_Block*) _expr;
            context->current_block = expr;

            for (int i=0;i<expr->structs.len;i++) {
                ASTStruct* strukt = expr->structs.ptr[i];
                type_check_struct(context, strukt);
            }
        }
        default: break;
    }
    context->current_block = prev_block;
}

void type_check_enum(TypeCheckContext* context, ASTEnum* enym) {
    
    if (enym->baseType) {
        return;
    }
    TypeInstance* typeInstance = resolve_type(context, context->current_block, cstr(enym->baseTypeName), DEFAULT_RESOLVE_INFO(enym->location));
    if (typeInstance) {
        enym->baseType = typeInstance;
        declare_any_type_progress(context);
    } else {
        declare_any_failed_type(context);
        type_error(enym->location, "Cannot find '%s'", enym->baseTypeName.ptr);
    }
}

void type_check_struct(TypeCheckContext* context, ASTStruct* strukt) {
    
    for (int i=0;i<array_size(&strukt->fields);i++) {
        ASTStruct_Field* field = array_getptr(&strukt->fields, i);
        if (field->type) {
            continue;
        }

        TypeInstance* typeInstance = resolve_type(context, context->current_block, cstr(field->type_name), DEFAULT_RESOLVE_INFO(field->location));
        if (!typeInstance) {
            declare_any_failed_type(context);
            type_error(field->location, "Cannot find '%s'", field->type_name.ptr);
            break;
        }
        field->type = typeInstance;
        declare_any_type_progress(context);
    }

}


TypeInstance* resolve_type(TypeCheckContext* context, ASTExpression_Block* block, cstring typeName, ResolveInfo resolveInfo) {
    TypeInstance* type = NULL;
    bitset_clear(&context->visitedImportBitset);
    type = resolve_type_inner(context, block, typeName, resolveInfo);
    return type;
}

TypeInstance* resolve_type_inner(TypeCheckContext* context, ASTExpression_Block* block, cstring typeName, ResolveInfo resolveInfo) {

    if (resolveInfo.importLevel > 20) {
        // I have noticed looping around 40000 times before segfault and running out of stack.
        // But realistically a program will rarely have more than 20 levels of imports to look through.
        // AND that is with @share annotation which is not meant to be used often.
        // We may set a higher limit in case we want to stress test the compiler.
        hard_type_error(resolveInfo.location, "INTERNAL BUG, Suspicious looping when solving type '%s'.", typeName.ptr);
        return NULL;
    }

    // @TODO Desugar typeName
    
    int originalLength = typeName.len;
    int typeNameLength = typeName.len;
    while (typeNameLength > 0) {
        if (typeName.ptr[typeNameLength-1] == '*') {
            typeNameLength--;
        } else {
            break;
        }
    }
    typeName.len = typeNameLength;

    TypeInstance* type = NULL;

    for (int i=0;i<context->compilation->typeTree->builtinTypeCount;i++) {
        TypeInstance* builtinType = atomic_array_getptr(&context->compilation->typeTree->typeInstances, i);
        if (string_equal(cstr(builtinType->name), typeName)) {
            type = builtinType;
            break;
        }
    }


    // @TODO This functions finds the first identifier.
    //    This would allow duplicates which is bad.
    //    We need to search all scopes and if we find two items
    //    with the same name return an error.
    //    It might be more efficient to perform this duplicate check
    //    in an earlier stage instead of each instance of an identifier
    //    in expression performing this check.

    if (!type) {
        for (int i=0;i<block->enums.len;i++) {
            ASTEnum* v = block->enums.ptr[i];
            if (string_equal(typeName, cstr(v->name))) {
                type = v->type;
                break;
            }
        }
    }
    if (!type) {
        for (int i=0;i<block->structs.len;i++) {
            ASTStruct* v = block->structs.ptr[i];
            if (string_equal(typeName, cstr(v->name))) {
                type = v->type;
                break;
            }
        }
    }


    if (block->parent && !type) {
        type = resolve_type_inner(context, block->parent, typeName, resolveInfo);
    }

    if (!type) {
        for (int i=0;i<block->imports.len;i++) {
            ASTImport* v = &block->imports.ptr[i];

            if (!v->shared && resolveInfo.importLevel > 0) {
                continue;
            }

            // Driver, task system has a bug if AST isn't available.
            // lex_and_parse needs to run for all imports that find_identifier
            // can reach on the provided ast and block.
            ASSERT(v->import->ast);

            ImportID next_id = v->import->import_id;
            ResolveInfo newInfo = resolveInfo;
            newInfo.importLevel++;

            if (next_id >= bitset_cap(&context->visitedImportBitset)) {
                int newCap = 2 * context->visitedImportBitset.cap;
                while ((int)next_id >= newCap) {
                    newCap = 2 * newCap;
                }
                bitset_resize(&context->visitedImportBitset, newCap);
            } else {
                bool visited = bitset_get(&context->visitedImportBitset, next_id);
                if (visited) {
                    continue;
                }
            }
            bitset_set(&context->visitedImportBitset, next_id);

            type = resolve_type_inner(context, v->import->ast->global_block, typeName, newInfo);
            if (type) {
                break;
            }
        }
    }

    return type;

}


void create_builtin_types(Compilation* compilation) {

    const char* integerNames[] = {
        "s8", "s16", "s32", "s64",
        "u8", "u16", "u32", "u64",
        "uword", "sword",
    };

    for (int i=0;i<(int)ARRAY_LENGTH(integerNames);i++) {
        const char* name = integerNames[i];

        TypeInstance type = {};
        type.kind = name[0] == 'u' ? TYPE_UNSIGNED_INTEGER : TYPE_SIGNED_INTEGER;
        type.integer.endian = ENDIAN_HOST;
        type.name = string_clone_cptr(name);
        switch (name[1]) {
            case '8': type.bitSize = 8; break;
            case '1': type.bitSize = 16; break;
            case '3': type.bitSize = 32; break;
            case '6': type.bitSize = 64; break;
            case 'w': {
                switch (compilation->target_arch) {
                    case BASIN_TARGET_ARCH_i386:
                    case BASIN_TARGET_ARCH_arm:
                        type.bitSize = 32; break;
                    case BASIN_TARGET_ARCH_x86_64:
                    case BASIN_TARGET_ARCH_aarch64:
                        type.bitSize = 64; break;
                    case BASIN_TARGET_ARCH_host:
                    case BASIN_TARGET_ARCH_COUNT:
                        ASSERT(false); break;
                }
            } break;
            default: ASSERT(false);
        }
        atomic_array_push(&compilation->typeTree->typeInstances, &type);
    }

    compilation->typeTree->builtinTypeCount = atomic_array_size(&compilation->typeTree->typeInstances);
}


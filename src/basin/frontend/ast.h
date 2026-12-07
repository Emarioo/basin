#pragma once

#include "basin/common.h"
// #include "basin/frontend/lexer.h" // SourceLocation
#include "basin/frontend/ir.h"
#include "basin/util/array.h"
#include "basin/core/driver.h"

#include "basin/frontend/typetree.h"

typedef enum {
    EXPR_BLOCK,
    EXPR_FOR,
    EXPR_WHILE,
    EXPR_IF,
    EXPR_SWITCH,
    EXPR_RETURN,
    EXPR_CONTINUE,
    EXPR_BREAK,

    EXPR_STRUCT,
    EXPR_ENUM,
    EXPR_FUNCTION,

    EXPR_ASSIGN,
    EXPR_MEMBER,
    EXPR_CAST,
    EXPR_CALL,

    EXPR_IDENTIFIER,
    EXPR_INITIALIZER,
    EXPR_LITERAL,
    EXPR_ASSEMBLY,

    // EXPR_UNARY,
    // EXPR_BINARY,
} _ExpressionKind;

typedef enum {
    EXPR_OP_NONE,
    EXPR_OP_ADD,
    EXPR_OP_SUB,
    EXPR_OP_MUL,
    EXPR_OP_DIV,
    EXPR_OP_MODULO,
    EXPR_OP_UNARY_SUB,

    EXPR_OP_LESS,
    EXPR_OP_GREATER,
    EXPR_OP_LESS_EQUAL,
    EXPR_OP_GREATER_EQUAL,
    EXPR_OP_EQUAL,
    EXPR_OP_NOT_EQUAL,

    EXPR_OP_BITWISE_OR,
    EXPR_OP_BITWISE_AND,
    EXPR_OP_BITWISE_XOR,
    EXPR_OP_BITWISE_LSHIFT,
    EXPR_OP_BITWISE_RSHIFT,
    EXPR_OP_BITWISE_NEGATE,

    EXPR_OP_LOGICAL_NOT,
    EXPR_OP_LOGICAL_AND,
    EXPR_OP_LOGICAL_OR,
    
    EXPR_OP_ADDRESS_OF,
    EXPR_OP_DEREF,
} _OperatorKind;

typedef enum {
    EXPR_LITERAL_INTEGER,
    EXPR_LITERAL_FLOAT,
    EXPR_LITERAL_STRING,
} _LiteralKind;


#ifdef DEBUG_BUILD
    typedef _ExpressionKind ExpressionKind;
    typedef _OperatorKind OperatorKind;
    typedef _LiteralKind LiteralKind;
#else
    typedef u8 ExpressionKind;
    typedef u8 OperatorKind;
    typedef u8 LiteralKind;
#endif

typedef string ASTType;

#define NODE_BASE   SourceLocation location;  \
                    ExpressionKind kind; \
                    TypeInstance*  type;




typedef struct ASTExpression ASTExpression;

typedef ASTExpression* ASTExpressionP;

typedef ASTExpression* ASTExpressionP;
DEF_ARRAY(ASTExpressionP)



typedef struct ASTFunction ASTFunction;
typedef struct ASTStruct   ASTStruct;
typedef struct ASTEnum     ASTEnum;
typedef struct ASTVariable ASTVariable;
typedef struct ASTConstant ASTConstant;
typedef struct ASTGlobal   ASTGlobal;

typedef ASTFunction* ASTFunctionP;
typedef ASTStruct*   ASTStructP;
typedef ASTEnum*     ASTEnumP;
typedef ASTVariable* ASTVariableP;
typedef ASTConstant* ASTConstantP;
typedef ASTGlobal*   ASTGlobalP;
// typedef ASTImport*   ASTImportP;
// typedef ASTLibrary*  ASTLibraryP;

typedef struct {
    SourceLocation location;
    string         name; // may be empty otherwise name comes from 'import "util" as name'
    bool           shared;
    Import*        import;
} ASTImport;


typedef struct {
    SourceLocation location;
    string name;         // as name
    string library_name;
} ASTLibrary;


DEF_ARRAY(ASTFunctionP)
DEF_ARRAY(ASTStructP)
DEF_ARRAY(ASTEnumP)
DEF_ARRAY(ASTVariableP)
DEF_ARRAY(ASTConstantP)
DEF_ARRAY(ASTGlobalP)
DEF_ARRAY(ASTImport)
DEF_ARRAY(ASTLibrary)


typedef struct {
    string name;
    ASTExpression* expr;
} ASTExpression_Initializer_Element;

DEF_ARRAY(ASTExpression_Initializer_Element);


typedef struct {
    Array_ASTExpressionP conditions; // empty for default case
    ASTExpression* body;
} ASTExpression_Switch_Case;

DEF_ARRAY(ASTExpression_Switch_Case)

typedef struct {
    SourceLocation location; // points at name if exists, otherwise expr
    string name; // named argument
    ASTExpression* expr;
} ASTExpression_Call_Argument;

DEF_ARRAY(ASTExpression_Call_Argument);

typedef struct {
    // For now just expression, we may add more like named polymorphic arguments
    // call<Key=int,Val=string>()
    ASTExpression* expr; // type name, number or whatever
} ASTExpression_Call_PolyArgument;

DEF_ARRAY(ASTExpression_Call_PolyArgument);


typedef struct {
    SourceLocation location;
    string         name;
    ASTType        type_name;
    ASTExpression* default_value;
    u32            bitOffset;
    TypeInstance*  type;
} ASTStruct_Field;

DEF_ARRAY(ASTStruct_Field);

typedef struct {
    SourceLocation location;
    string name;
    ASTExpression* default_value;
} ASTEnum_Member;

DEF_ARRAY(ASTEnum_Member);


typedef struct {
    string         name;
    ASTExpression* expr;
} ASTBinding;

typedef ASTBinding* ASTBindingP;

DEF_ARRAY(ASTBindingP);

#ifdef DEBUG_BUILD

typedef struct ASTExpression ASTExpression_Block;
typedef struct ASTExpression ASTExpression_Member;
typedef struct ASTExpression ASTExpression_Cast;
typedef struct ASTExpression ASTExpression_Unary;
typedef struct ASTExpression ASTExpression_Binary;
typedef struct ASTExpression ASTExpression_Literal;
typedef struct ASTExpression ASTExpression_Initializer;
typedef struct ASTExpression ASTExpression_Identifier;
typedef struct ASTExpression ASTExpression_Call;
typedef struct ASTExpression ASTExpression_For;
typedef struct ASTExpression ASTExpression_Assign;
typedef struct ASTExpression ASTExpression_While;
typedef struct ASTExpression ASTExpression_If;
typedef struct ASTExpression ASTExpression_Switch;
typedef struct ASTExpression ASTExpression_Return;
typedef struct ASTExpression ASTExpression_Struct;
typedef struct ASTExpression ASTExpression_Enum;
typedef struct ASTExpression ASTExpression_Function;
typedef struct ASTExpression ASTExpression;

struct ASTExpression {
    NODE_BASE
    
    // ASTExpression_Member
    ASTExpression* expr;
    string name;

    // ASTExpression_Cast
    // ASTExpression* expr;
    ASTType type_name;

    // ASTExpression_Unary
    OperatorKind op_kind;
    // ASTExpression* expr;

    // ASTExpression_Binary
    // OperatorKind op_kind;
    ASTExpression* left;
    ASTExpression* right;

    // ASTExpression_Literal
    LiteralKind literal_kind;
    union {
        int64_t int_value;
        double  float_value;
        string  string_value;
    };

    // ASTExpression_Initializer
    Array_ASTExpression_Initializer_Element elements;

    // ASTExpression_Identifier
    // string name;
    
    // ASTExpression_Call
    // ASTExpression* expr;
    Array_ASTExpression_Call_PolyArgument polymorphic_args;
    Array_ASTExpression_Call_Argument arguments;

    // ASTExpression_For
    string index_name;
    string item_name;
    ASTExpression* condition_expr;
    ASTExpression* body_expr;
    
    // ASTExpression_Assign
    ASTExpression* ref;
    ASTExpression* value;

    // ASTExpression_While
    // ASTExpression* condition_expr;
    // ASTExpression* body_expr;

    // ASTExpression_If
    // ASTExpression* condition_expr;
    // ASTExpression* body_expr;
    ASTExpression* else_expr;

    // ASTExpression_Switch
    ASTExpression* selector;
    Array_ASTExpression_Switch_Case cases;
    
    // ASTExpression_Return
    Array_ASTExpressionP exprs;

    // ASTExpressionBlock
    ASTExpression_Block* parent; // NULL means file level block
    Array_ASTImport      imports;
    Array_ASTLibrary     libraries;

    // Unordered list of functions, structs, enums, globals, constants
    // Consider not making these pointers?
    // Consider using small and large blocks.
    // Large blocks for the global import scope
    // small for all else.
    // large blocks use bucket arrays?
    Array_ASTVariableP   variables;
    Array_ASTGlobalP     globals;
    Array_ASTConstantP   constants;
    Array_ASTFunctionP   functions;
    Array_ASTBindingP     bindings;
    // Array_ASTEnumP       enums;
    // Array_ASTStructP     structs;

    // list of expressions
    Array_ASTExpressionP expressions;
    
    // ASTExpression_Struct
        // SourceLocation location;
    // string name;
    Array_ASTStruct_Field fields;
    // TypeInstance*  type;
    bool typeChecked;

    // SourceLocation location;
    // string         name;
    ASTType        baseTypeName;
    TypeInstance*  baseType;
    Array_ASTEnum_Member members;
    // TypeInstance*  type;
    // bool           typeChecked;
};


#else

typedef struct ASTExpression_Block ASTExpression_Block;

typedef struct ASTExpression_Enum ASTExpression_Enum;
typedef struct ASTExpression_Struct ASTExpression_Struct;

typedef struct ASTExpression {
    NODE_BASE
} ASTExpression;

typedef struct {
    NODE_BASE

    ASTExpression* expr;
    string name;
} ASTExpression_Member;

typedef struct {
    NODE_BASE

    ASTExpression* expr;
    ASTType type_name;
} ASTExpression_Cast;

// typedef struct {
//     NODE_BASE

//     OperatorKind op_kind;
//     ASTExpression* expr;
// } ASTExpression_Unary;

// typedef struct {
//     NODE_BASE

//     OperatorKind op_kind;
//     ASTExpression* left;
//     ASTExpression* right;
// } ASTExpression_Binary;


struct ASTExpression_Struct {
    NODE_BASE

    // string name;
    Array_ASTStruct_Field fields;
    TypeInstance*  type;
    bool typeChecked;
};


struct ASTExpression_Enum {
    NODE_BASE

    string         name;
    ASTType        baseTypeName;
    TypeInstance*  baseType;
    Array_ASTEnum_Member members;
    TypeInstance*  type;
    bool           typeChecked;
};

typedef struct {
    NODE_BASE

    LiteralKind literal_kind;
    union {
        int64_t int_value;
        double  float_value;
        string  string_value;
    };
} ASTExpression_Literal;

typedef struct {
    NODE_BASE

    Array_ASTExpression_Initializer_Element elements;
} ASTExpression_Initializer;


typedef struct {
    NODE_BASE

    string name;
} ASTExpression_Identifier;


typedef struct {
    NODE_BASE

    string name; // if empty look at expr
    ASTExpression* expr; // identifier or expr that evaluates to function pointer
    Array_ASTExpression_Call_PolyArgument polymorphic_args;
    Array_ASTExpression_Call_Argument arguments;
} ASTExpression_Call;


typedef struct {
    NODE_BASE

    string index_name;
    string item_name;

    ASTExpression* condition_expr;
    ASTExpression* body_expr;
} ASTExpression_For;

typedef struct {
    NODE_BASE

    ASTExpression* ref;
    ASTExpression* value;
} ASTExpression_Assign;

typedef struct {
    NODE_BASE

    ASTExpression* condition_expr;
    ASTExpression* body_expr;
} ASTExpression_While;

typedef struct {
    NODE_BASE

    ASTExpression* condition_expr;
    ASTExpression* body_expr;
    ASTExpression* else_expr;
} ASTExpression_If;

typedef struct {
    NODE_BASE

    ASTExpression* selector;
    Array_ASTExpression_Switch_Case cases; // only last case may be the default case, default case is optional
} ASTExpression_Switch;

typedef struct {
    NODE_BASE

    Array_ASTExpressionP exprs;
} ASTExpression_Return;


struct ASTExpression_Block {
    NODE_BASE

    ASTExpression_Block* parent; // NULL means file level block
    Array_ASTImport      imports;
    Array_ASTLibrary     libraries;

    // Unordered list of functions, structs, enums, globals, constants
    // Consider not making these pointers?
    // Consider using small and large blocks.
    // Large blocks for the global import scope
    // small for all else.
    // large blocks use bucket arrays?
    Array_ASTVariableP   variables;
    Array_ASTGlobalP     globals;
    Array_ASTConstantP   constants;
    Array_ASTFunctionP   functions;
    Array_ASTBindingP     bindings;
    // Array_ASTEnumP       enums;
    // Array_ASTStructP     structs;

    // list of expressions
    Array_ASTExpressionP expressions;
};

#endif


typedef ASTExpression ASTExpression_Continue;
typedef ASTExpression ASTExpression_Break;



// Memory owner
typedef struct AST {
    Import* import;
    ASTExpression_Block* global_block;
    Array_TaskP tasks;

    int typeCheckPasses; // high number of this indicates unsolvable recursive structs
    int totalTypeCheckPasses; // for diagnostics
} AST;

typedef struct ASTAnnotation {
    string name;
    string content;
} ASTAnnotation;




typedef struct {
    string name;
} TypeInfo;

typedef TypeInfo* TypeInfoP;

DEF_ARRAY(TypeInfoP)

typedef struct {
    Array_TypeInfoP arguments;
    Array_TypeInfoP return_types;
} FunctionSignature;

typedef struct {
    SourceLocation location;
    string name;
    ASTType type_name;
    ASTExpression* default_value;
} ASTFunction_Parameter;

DEF_ARRAY(ASTFunction_Parameter);

struct ASTFunction {
    SourceLocation location;
    string name;
    FunctionSignature signature;
    Array_ASTFunction_Parameter parameters;
    Array_ASTFunction_Parameter return_values;
    ASTExpression* body;

    IRFunction_id ir_function_id;
};

struct ASTGlobal {
    SourceLocation location;
    string         name;
    ASTType        type_name;
    TypeInstance*  type;
    ASTExpression* value;
};

struct ASTConstant {
    SourceLocation location;
    string         name;
    ASTType        type_name;
    TypeInstance*  type;
    ASTExpression* value;
};

struct ASTVariable {
    SourceLocation location;
    string         name;
    ASTType        type_name;
    TypeInstance*  type;
    int            frame_offset;
};


typedef enum {
    FOUND_NONE = 0,
    FOUND_VARIABLE,
    FOUND_GLOBAL,
    FOUND_CONSTANT,
    FOUND_FUNCTION,
    FOUND_IMPORT,
    FOUND_LIBRARY,
    FOUND_STRUCT,
    FOUND_ENUM,
    FOUND_ENUM_MEMBER,
} FoundKind;

typedef struct {
    FoundKind        kind;
    ASTVariable*     f_variable;
    ASTGlobal*       f_global;
    ASTConstant*     f_constant;
    ASTFunction*     f_function;
    ASTImport*       f_import;
    ASTLibrary*      f_library;
    ASTStruct*       f_struct;
    ASTEnum*         f_enum;
    ASTEnum_Member*  f_enum_member;

    ASTExpression_Block* block;
} FindResult;

bool find_identifier(cstring name, AST* ast, ASTExpression_Block* block, FindResult* result);

// returns index of parameter
// -1 if not found
int find_function_parameter(cstring name, ASTFunction* func);


void print_ast(AST* ast);
void print_expression(ASTExpression* expr, int depth);
void print_import(ASTImport* imp, int depth);
void print_function(ASTFunction* func, int depth);
void print_struct(ASTStruct* struc, int depth);
void print_enum(ASTEnum* enu, int depth);
void print_global(ASTGlobal* object, int depth);
void print_constant(ASTConstant* object, int depth);
void print_variable(ASTVariable* object, int depth);

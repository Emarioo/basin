#pragma once

#include "basin/common.h"
#include "basin/frontend/ir.h"
#include "basin/util/array.h"
#include "basin/util/atomic_array.h"

#include "basin/core/driver.h"


typedef enum {
    TYPE_UNSIGNED_INTEGER,
    TYPE_SIGNED_INTEGER,
    TYPE_DECIMAL,
    TYPE_RANGE,
    TYPE_SLICE,
    TYPE_ARRAY,
    TYPE_ENUM,
    TYPE_STRUCT,
    TYPE_FUNCTION,
    TYPE_POINTER,
} PrimitiveKind;

typedef enum {
    ENDIAN_HOST,
    ENDIAN_LITTLE,
    ENDIAN_BIG,
} EndianKind;

typedef struct TypeInstance  TypeInstance;
typedef struct ASTEnum  ASTEnum;
typedef struct ASTStruct  ASTStruct;
typedef struct ASTFunction  ASTFunction;
// typedef struct TypeInstance* TypeInstanceP;

// typedef struct {
//     string        name;
//     u32           bitOffset;
//     TypeInstance* fieldType;
// } StructField;

// typedef struct {
//     string        name;
//     TypeInstance* parameterType;
// } FunctionParameter;

// DEF_ARRAY(StructField)
// DEF_ARRAY(FunctionParameter)
DEF_ATOMIC_ARRAY(TypeInstance)

struct TypeInstance {
    string        name;
    PrimitiveKind kind;
    u32           bitSize;
    u32           bitAlignment;
    TypeInstance* nextPointerLevelType;

    union {
        struct {
            EndianKind endian;
        } integer;
        struct {
            EndianKind endian;
        } decimal;
        struct {
            
        } range;
        struct {
            TypeInstance* elementType;
        } slice;
        struct {
            TypeInstance* elementType;
            // count is computed from: elementType.bitSize / bitSize
        } array;
        struct {
            EndianKind endian;
            ASTEnum* enym;
        } enym;
        struct {
            ASTStruct* strukt;
        } strukt;
        struct {
            ASTFunction* function;
            // Array_FunctionParameter parameters;
            // Array_FunctionParameter returnValues;
            // @TODO Calling convention
        } function;
        struct {
            EndianKind    endian;
            TypeInstance* baseType;
        } pointer;
    };
};

// Owns memory and handles lifetime for all types
struct TypeTree {

    AtomicArray_TypeInstance typeInstances;

    int builtinTypeCount;

};


TypeInstance* register_type(TypeTree* typeTree, PrimitiveKind kind, cstring name);


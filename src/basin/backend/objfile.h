#pragma once

#include "basin/common.h"



typedef enum {
    OBJREL_FUNCTION_CALL,
    OBJREL_DATA_OBJECT,
} ObjectRelocationType;

typedef struct {
    ObjectRelocationType type;
    int                  symbolId;
    int                  offset;
    int                  addend;
} ObjectRelocation;

DEF_ARRAY(ObjectRelocation)

typedef enum {
    OBJSEC_INITIALIZED = 0x1,
    OBJSEC_WRITEABLE   = 0x2,
    OBJSEC_EXECUTABLE  = 0x4,
} ObjectSectionFlags;

typedef struct {
    string                 name;
    u8*                    data;
    u32                    data_len;
    u32                    data_max;
    ObjectSectionFlags     flags;
    u32                    alignment;
    Array_ObjectRelocation relocations;
} ObjectSection;

typedef enum {
    SYMBOL_PUBLIC_FUNCTION,
    SYMBOL_SECTION,
    SYMBOL_UNDEFINED,
} ObjectSymbolType;

typedef struct {
    string           name;
    int              sectionId;
    int              sectionOffset;
    ObjectSymbolType type;
    int              size; // Optional but good to provide if possible. GDB and disassemblers can now the size of the function and how much to disassemble. (if debug info is available then that can be used instead BUT IF NOT, size is quite nice)
} ObjectSymbol;


DEF_ARRAY(ObjectSection)
DEF_ARRAY(ObjectSymbol)


struct ObjectFile {
    Array_ObjectSection     sections;
    Array_ObjectSymbol      symbols;
};
typedef struct ObjectFile ObjectFile;


bool generate_object_file(Compilation* compilation);

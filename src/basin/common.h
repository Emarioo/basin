#pragma once

#include "basin/basin.h"

#include "basin/util/string.h"
#include "basin/util/array.h"
#include "basin/util/bucket_array.h"
#include "basin/util/atomic_array.h"

/*

*/

// Enables some code and changes struct layout for better debugging.
// For example adding path and line to SourceLocation struct.
// Or using a universal ASTExpression struct for all kinds.
// This should be turned off when measuring performance.
// DEBUG_BUILD

/*

*/


DEF_ARRAY(string)

typedef u16 ImportID;

#define INVALID_IMPORT_ID 0xFFFFu


typedef struct Driver Driver;
typedef struct AST AST;
typedef struct TypeTree TypeTree;

typedef struct BasinCompileOptions BasinCompileOptions;
typedef struct IRProgram IRProgram;
typedef struct IRSection IRSection;
typedef u8 IRSectionID;
typedef u32 IRFunction_id;
typedef struct ObjectFile ObjectFile;



typedef enum {
    RELOCATION_TYPE_FUNCTION,
    RELOCATION_TYPE_DATA_OBJECT,
} _MachineRelocationType;
typedef u8 MachineRelocationType;

typedef struct {
    int code_offset;
    MachineRelocationType type;
    union {
        IRFunction_id function_id;
        struct {
            IRSectionID section_id;
            int         value_offset;
        };
    };
} MachineRelocation;

DEF_ARRAY(MachineRelocation)

typedef struct {
    IRFunction_id function_id;
    
    u8* code;
    u32 code_len;
    u32 code_max;

    Array_MachineRelocation relocations;

    // TODO: Debug information
} MachineFunction;

DEF_ATOMIC_ARRAY(MachineFunction);

typedef struct {
    AtomicArray_MachineFunction functions;
    
} MachineProgram;

typedef struct {
    ImportID import_id;
    string path; // sometimes we don't have path, for small code created through metaprogramming for example.
    string text; // text may be empty, in this case the driver needs to look at path and read the file
    AST* ast;
    
    Array_int line_positions;
} Import;

typedef Import* ImportP;

typedef struct {
    ImportID  import_id;
    u16       _reserved;
    u32       position;

    #ifdef DEBUG_BUILD
    const char* path;
    int         line;
    #endif
} SourceLocation;

#define NULL_SOURCE_LOCATION ((SourceLocation){})

DEF_BUCKET_ARRAY(Import)
DEF_ARRAY(ImportP)

/*
    A compilation with build options and internal structures.
    A driver normally has one but user can have a build script
    that submits multiple compilations.

    This also scales well with the API.

    Each normal compilation produces an object file.
    A non-normal compilation can:
      - run code JIT-style
      - link object file into executable
*/
typedef struct Compilation {
    const BasinCompileOptions* options;
    // build options
    //    output paths
    //    import paths
    //    optimization level
    //    debug level
    // initital source file or text
    
    // internal structures, AST, IR, Machine programs
    // indexes and IDs are relative to this struct

    IRProgram* program;
    // Cache them here so we don't have to look for them
    IRSection* section_rodata;
    IRSection* section_data;
    IRSection* section_bss;
    IRSectionID sectionid_rodata;
    IRSectionID sectionid_data;
    IRSectionID sectionid_bss;

    MachineProgram* machine_program;

    ObjectFile*  objectFile;
    
    TypeTree*    typeTree;
    Array_string import_dirs;
    Array_string library_dirs;

    volatile u32 pending_tasks;
    volatile u32 active_tasks;

    // Keeping driver here lets us pass around Compilation to functions
    // without also specifying the driver.
    Driver* driver;

    Mutex         import_mutex;
    Array_ImportP imports;

    // These are fully resolved and never host or default.
    BasinTargetArch    target_arch;
    BasinTargetOS      target_os;
    BasinTargetABI     target_abi;
    BasinTargetFormat  target_format;
    BasinDebugFormat   debug_format;
} Compilation;

typedef enum {
    SUCCESS,
    FAILURE,
    RETRY_TYPE_CHECK,
} ResultKind;

typedef struct {
    ResultKind kind;
    string message;
} Result;

typedef struct {
    const char* path;
    int line;
} CLocation;

#define CLOCATION { __FILE__, __LINE__ }

#define ARRAY_LENGTH(A) (sizeof(A)/sizeof(*(A)))

#define MAX(a,b)            (((a) > (b)) ? (a) : (b))
#define MIN(a,b)            (((a) < (b)) ? (a) : (b))

#define ALIGNED_VAL(X, Y) ((((X)+(Y)-1)/(Y))*(Y))


#ifdef _WIN32
    #define FL "%ll"
#else
    #define FL "%l"
#endif


static inline BasinTargetArch determine_arch(const BasinCompileOptions* options) {
    if (options->target_arch != BASIN_TARGET_ARCH_host)
        return options->target_arch;
    
    BasinTargetArch table[] = {
        BASIN_TARGET_ARCH_i386,
        BASIN_TARGET_ARCH_x86_64,
        BASIN_TARGET_ARCH_arm,
        BASIN_TARGET_ARCH_aarch64,
    };
    #if defined(__i386__) || defined(__M_IX86)
        return table[0];
    #elif defined(__x86_64__) || defined(_M_X64)
        return table[1];
    #elif defined(__arm__) || defined(__M_ARM)
        return table[2];
    #elif defined(__aarch64__) || defined(__M_ARM64)
        return table[3];
    #else
        MACRO FOR HOST ARCHITECTURE IS MISSING
        // We need an architecture because we are limited
        // to IR instructions otherwise and this compiler
        // is not meant to provide that representation outwards.
        // (may change a lot between compiler versions)
    #endif
}

static inline BasinTargetOS determine_os(const BasinCompileOptions* options) {
    if (options->target_os != BASIN_TARGET_OS_host)
        return options->target_os;

    BasinTargetOS table[] = {
        BASIN_TARGET_OS_windows,
        BASIN_TARGET_OS_linux,
        BASIN_TARGET_OS_none,
    };

    #if defined(OS_WINDOWS)
        return table[0];
    #elif defined(OS_LINUX)
        return table[1];
    #else
        return table[2];
    #endif
}

static inline BasinTargetABI determine_abi(const BasinCompileOptions* options) {
    if (options->target_abi != BASIN_TARGET_ABI_host)
        return options->target_abi;
    
    BasinTargetArch arch = determine_arch(options);
    BasinTargetOS   os   = determine_os(options);

    switch (os) {
        case BASIN_TARGET_OS_windows: {
            switch (arch) {
                case BASIN_TARGET_ARCH_x86_64: return BASIN_TARGET_ABI_msx64;
                default: ASSERT(false); // @TODO error message or something
            }
        } break;
        case BASIN_TARGET_OS_linux: {
            switch (arch) {
                case BASIN_TARGET_ARCH_x86_64: return BASIN_TARGET_ABI_sysv;
                case BASIN_TARGET_ARCH_arm: return BASIN_TARGET_ABI_eabi; // what if arm-32 and linux uses eabihf?
                case BASIN_TARGET_ARCH_aarch64: return BASIN_TARGET_ABI_eabihf; // Not right on ARM 64? aapcs64 instead?
                default: ASSERT(false); // @TODO error message or something
            }
        } break;
        default: ASSERT(false); // @TODO error message or something
    }

    return BASIN_TARGET_ABI_INVALID;
}

static inline BasinTargetFormat determine_target_format(const BasinCompileOptions* options) {
    if (options->target_format != BASIN_TARGET_FORMAT_host)
        return options->target_format;
    
    BasinTargetOS os = determine_os(options);

    if (os == BASIN_TARGET_OS_windows)
        return BASIN_TARGET_FORMAT_coff;
    else
        return BASIN_TARGET_FORMAT_elf;
}

static inline BasinDebugFormat determine_debug_format(const BasinCompileOptions* options) {
    if (options->debug_format != BASIN_DEBUG_FORMAT_host)
        return options->debug_format;
    
    BasinTargetOS     os           = determine_os(options);
    BasinTargetFormat targetFormat = determine_target_format(options);

    if (os == BASIN_TARGET_OS_windows && targetFormat == BASIN_TARGET_FORMAT_coff)
        return BASIN_DEBUG_FORMAT_pdb;
    else
        return BASIN_DEBUG_FORMAT_dwarf;
}


static inline int determine_bitwitdh(BasinTargetArch arch) {
    switch (arch) {
        case BASIN_TARGET_ARCH_i386:
        case BASIN_TARGET_ARCH_arm:
            return 32;
        case BASIN_TARGET_ARCH_x86_64:
        case BASIN_TARGET_ARCH_aarch64:
            return 64;
        case BASIN_TARGET_ARCH_host:
        case BASIN_TARGET_ARCH_COUNT:
            ASSERT(false); break;
    }
    return 0;
}

/*
    Public interface for the Basin Compiler Library
*/

#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#if defined(BASIN_DLL) || defined(BASIN_DLL_EXPORT)
    #define BASIN_API extern __attribute__((visibility("default")))
#else
    #define BASIN_API extern
#endif

#ifdef __cplusplus
extern "C" {
#endif

//##########################
//    TYPES AND OPTIONS
//##########################

typedef enum {
    BASIN_SUCCESS,
    BASIN_INVALID_COMPILE_OPTIONS,
    BASIN_COMPILE_ERROR,
    BASIN_FILE_NOT_FOUND,
    BASIN_OUT_OF_MEMORY,
    // TODO: BASIN_VM_ERROR,
} BasinError;

typedef enum {
    BASIN_TARGET_ARCH_host, // chosen based on the computer that does the compiling
    BASIN_TARGET_ARCH_i386,
    BASIN_TARGET_ARCH_x86_64,
    BASIN_TARGET_ARCH_arm,
    BASIN_TARGET_ARCH_aarch64,
    BASIN_TARGET_ARCH_COUNT,
} BasinTargetArch;

typedef enum {
    BASIN_TARGET_FORMAT_host, // chsone based on OS
    BASIN_TARGET_FORMAT_elf,
    BASIN_TARGET_FORMAT_coff,
    BASIN_TARGET_FORMAT_COUNT,
} BasinTargetFormat;

typedef enum {
    BASIN_TARGET_OS_host, // chosen based on the computer that does the compiling
    BASIN_TARGET_OS_none,
    BASIN_TARGET_OS_windows,
    BASIN_TARGET_OS_linux,
    BASIN_TARGET_OS_COUNT,
} BasinTargetOS;

typedef enum {
    BASIN_TARGET_ABI_host, // chosen based on OS
    BASIN_TARGET_ABI_msx64, // Microsoft x64 calling convention
    BASIN_TARGET_ABI_sysv,
    BASIN_TARGET_ABI_eabi,
    BASIN_TARGET_ABI_eabihf, // hard float
    BASIN_TARGET_ABI_COUNT,
    BASIN_TARGET_ABI_INVALID,
} BasinTargetABI;

typedef enum {
    BASIN_BINARY_none, // indicates not specified
    BASIN_BINARY_object_file,
    BASIN_BINARY_executable,
    BASIN_BINARY_static_library,
    BASIN_BINARY_dynamic_library,
    BASIN_BINARY_COUNT,
} BasinBinaryType;

typedef enum {
    BASIN_OPTIMIZE_FLAG_none,
    BASIN_OPTIMIZE_FLAG_all = 0xFFFFFFFF,
} BasinOptimizeFlags;

typedef enum {
    BASIN_DEBUG_FLAG_none  = 0x0,
    // BASIN_DEBUG_FLAG_lines = 0x1,
    BASIN_DEBUG_FLAG_full  = 0xFFFFFFFF,
} BasinDebugFlags;

typedef enum {
    BASIN_DEBUG_FORMAT_host,
    BASIN_DEBUG_FORMAT_dwarf,
    BASIN_DEBUG_FORMAT_pdb,
    BASIN_DEBUG_FORMAT_COUNT,
} BasinDebugFormat;

// Returned from functions and its contents can
// be freed with basin_free_result.
typedef struct {
    BasinError  error_type;
    char* error_message;        // free with basin_allocate(0, error_message, options)

    char** compile_errors;      // free with basin_allocate(...), the two dimensional array is allocated contiguously in memory, do not free each individual error
    int    compile_errors_len;
} BasinResult;

/*
    The input path in compile options will show up in error messages and __file__. Can be NULL.
*/
typedef struct BasinCompileOptions {
    // @TODO Architecture features AVX-512 for example.
    BasinTargetArch    target_arch;
    BasinTargetOS      target_os;
    BasinTargetABI     target_abi;
    BasinTargetFormat  target_format;
    BasinBinaryType    binary_output_type;
    BasinOptimizeFlags optimize_flags;
    BasinDebugFlags    debug_flags;
    BasinDebugFormat   debug_format;
    bool               run_output;
    bool               disable_default_import_dirs;
    bool               disable_default_library_dirs;
    bool               silent;
    bool               debug_verbose; // -z flag
    
    const char* const* import_dirs;
    int                import_dirs_len;

    const char* const* library_dirs;
    int                library_dirs_len;

    const char*        input_text;
    uint32_t           input_text_len;
    const char*        input_file;
    const char*        output_file;

    const char**       run_output_argv; // args passed to program/comp time execution
    int                run_output_argc;
} BasinCompileOptions;




//#########################################
//         HIGH LEVEL FUNCTIONS
//   (similar to command line arguments)
//#########################################


/*
    Perform a compilation out of the specified options.

    @param options Compile options which configure architecture, debug, optimizations.
    @return Result of compilation. Contains error messages or SUCCESS status.
*/
BASIN_API BasinResult basin_compile(const BasinCompileOptions* options);

/*
    Frees result.

    @param result To be freed.
*/
BASIN_API void        basin_free_result(BasinResult* result);


//#########################################
//            EXTRA FUNCTIONS
//#########################################



// Returned pointer is static, do not free it
BASIN_API const char* basin_version(int out_version[3]);
BASIN_API const char* basin_commit();
BASIN_API const char* basin_date();

BASIN_API const char* basin_target_arch_string(BasinTargetArch arch);
BASIN_API const char* basin_target_os_string(BasinTargetOS os);

/*
    Creates compile options from a string of arguments

    @param arguments String of command line arguments (each argument is separated by space)
    @param options Pointer to options to fill with options
    @return Result of compilation. Contains error messages or SUCCESS status.
*/
BASIN_API BasinResult basin_parse_arguments(const char* arguments, BasinCompileOptions* out_options);

/*
    Creates compile options from argv/argc from main function

    @param argv Array of arguments
    @param argc Number of arguments, if -1 then argv is assumed to be terminated by a NULL pointer.
    @return Result of compilation. Contains error messages or SUCCESS status.
*/
BASIN_API BasinResult basin_parse_argv(int argc, const char** argv, BasinCompileOptions* out_options);


// ###########################################
//            WORK IN PROGRESS
//  below functions should give more control
//  and better utilization of all threads
//  by submitting multiple compile options.
// ###########################################

// typedef void BasinDriver;

// /*
//     Creates an instance of the compiler. It owns memory,
//     keeps track of compilations, tasks, dependencies,
//     file imports, and compile options.

//     The name driver reflects the pool of threads which picks
//     compile tasks to execute.

//     @TODO Add BasinDriverOptions for file system and malloc override capabilities?

//     @returns An opaque handle to the driver instance.
// */
// BASIN_API BasinDriver* basin_driver_initialize();

// /*
//     Frees memory associated with the driver.

//     @param driver The instance to cleanup.
// */
// BASIN_API void basin_driver_cleanup(BasinDriver* driver);

// /*
//     Add a compilation task to the driver.

//     @TODO Allow submitting tasks while the basin driver is running?

//     @param options Configures the target and compile options.
//     @return Result of compilation. Contains error messages or SUCCESS status.
// */
// BASIN_API BasinResult basin_driver_submit(BasinDriver* driver, const BasinCompileOptions* options);

// /*
//     Processes all submitted compilations. It returns when all tasks have completed.
//     Some may give errors, others may be completed.

//     @return Result of compilation. Contains error messages or SUCCESS status.
// */
// BASIN_API BasinResult basin_driver_run(BasinDriver* driver);

// /*
//     Frees result (allocated error messages) from driver.

//     @param driver The object (driver) owning the memory.
//     @param result The result to free.
// */
// BASIN_API void basin_free_result(BasinDriver* driver, BasinResult* result);



#ifdef __cplusplus
}
#endif
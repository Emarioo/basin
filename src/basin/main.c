/*
    Entry point and command line parsing for the compiler CLI executable

    Implementation for Basin API can be found in src/basin/basin.c
*/

#include "basin/basin.h"
#include "basin/util/assert.h"
#include "platform/platform.h"

void print_help();

void print_version() {
    printf("basin  \033[32m%s\033[0m\n", basin_version(NULL));
    printf("commit \033[33m%s\033[0m\n", basin_commit());
    printf("date   \033[34m%s\033[0m\n", basin_date());
}

int main(int argc, char** argv) {
    if(argc < 2) {
        print_version();
        return 1;
    }

    for (int i=0;i<argc;i++) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-help") || !strcmp(argv[i], "-h")) {
            print_help();
            return 0;
        } else if (!strcmp(argv[i], "--version") || !strcmp(argv[i], "-version")) {
            print_version();
            return 0;
        }
    }


    #ifdef TRACY_ENABLE
        // Sleep a little or tracy won't show advanced CPU stats
        // when running program as sudo/administrator
        thread__sleep_ns(100000000);
    #endif

    BasinCompileOptions options = {};

    BasinResult result;
    result = basin_parse_argv(argc, (const char**)argv, &options);

    if (result.error_type != BASIN_SUCCESS) {
        fprintf(stderr, "%s", result.error_message);
        return 1;
    }

    // @TEMP
    if (!options.output_file)
        options.output_file = "dev.o";

    // TODO: Measure compile time.
    //   Maybe put in result?

    result = basin_compile(&options);
    if (result.error_type == BASIN_SUCCESS) {
        // printf("Success");
    } else if(result.error_type == BASIN_FILE_NOT_FOUND) {
        fprintf(stderr, "Cannot read '%s'\n", options.input_file);
    } else {
        fprintf(stderr, "Errors:");
        for(int i=0;i<result.compile_errors_len;i++) {
            fprintf(stderr, "%s", result.compile_errors[i]);
        }
        fprintf(stderr, "\n");
    }

    basin_free_result(&result);

    #ifdef TRACY_ENABLE
        // sleep so tracy has time to communicate the profiler data,
        // won't happen if we exit too quickly
        thread__sleep_ns(300000000);
    #endif

    return 0;
}

void print_help() {
    printf(
        "Usage: basin [OPTIONS...] <input_file>\n"
        "  Cross compiler for Basin programming language.\n"
        "  Guide can be found here: https://github.com/Emarioo/basin\n"
        "  Options that take an argument supports ? for additional information.\n"
        "\n"
        "Options:\n"
        "  --run         Run program\n"
        "  --silent      Silence success and compile time info\n"
        "  -h,--help     Show this help message\n"
        "  -v,--version  Print version\n"
        "\n"
        " Compile options:\n"
        "  -o <path>               Path to output file\n"
        "  -O <N>                  Optimization level\n"
        "  -I <path>               Add import directory\n"
        "  --no-default-imports    Do not use default import directories\n"
        "\n"
        " Target options:\n"
        "  --otype <arg>      File code type. object, static library, executable...\n"
        "  --debug            Enable debug info (default)\n"
        "  --no-debug         Disable debug info\n"
        "  --dformat <arg>    Debug format\n"
        "  --mos <arg>        Target operating system\n"
        "  --march <arg>      Target architecture\n"
        "  --mabi <arg>       Target ABI\n"
        "  --mformat <arg>    Target file format\n"
        "  --mfeature <arg>   CPU extension features. Comma separated list or multiple flags are allowed.\n"
        "\n"
        " Diagnostic options:\n"
        "  -z              Maximum verbosity\n"
        "  --dump-internal Dump internal data representations\n"
        "  --dump-parse    Dump parsing\n"
        "  --dump-genir    Dump IR generation\n"
        "  --dump-objfile  Dump object file generation\n"
        "  --dump-driver   Dump compiler task scheduling\n"
        "\n"
        " Examples:\n"
        "  basin main.bsn -o main.exe\n"
        "  basin --mos ?   (lists options)\n"
        "  basin main.bsn -o main.elf --march arm --mabi eabihf --debug --mos linux\n"
        "\n"
    );
    printf("Version %s\n", basin_version(NULL));
    printf("\n");
}

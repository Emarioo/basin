#define _GNU_SOURCE

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Filesystem

typedef struct {
    char *name;
    bool is_directory;
} Platform_DirectoryEntry;

typedef struct {
    Platform_DirectoryEntry *entries;
    size_t count;
} Platform_Directory;

bool platform_list_directory(
    const char *path,
    Platform_Directory *out_directory
);

void platform_free_directory(
    Platform_Directory *directory
);

// Processes

typedef struct {
    int exit_code;
    bool success;
} Platform_ProcessResult;

Platform_ProcessResult platform_run(const char *command);

// Paths

bool platform_path_join(
    char *out,
    size_t capacity,
    const char *a,
    const char *b
);

bool platform_file_exists(const char *path);


char* platform_get_parent_directory(char* path);
char* platform_get_exe_path();


#define PATH_CAPACITY 300

typedef struct TargetConfiguration {
    const char* name;

    const char* basin_flags;
    const char* compiler_flags;
    const char* compiler;

    const char* runner;
    const char* runner_flags;

    const char* testutil_object;

} TargetConfiguration;

TargetConfiguration targetConfigurations[] = {
    {
        // This assumes we are on x86_64 computer. On an arm linux machine we would need something like gcc-x86_64
        .name = "x86_64",
        .basin_flags = "--march x86_64",
        .compiler_flags = "",
        .compiler = "gcc",
        .runner = NULL, // assume target can be run on host.
    },
    {
        .name = "arm",
        .basin_flags = "--march arm",
        .compiler_flags = "-marm", // tell compiler to not use thumb encodings
        .compiler = "arm-linux-gnueabihf-gcc", // We would have one on Linux and a different one on Windows and for ELOS we might use TCC or chibic (if they support ARM?)
        .runner = "qemu-arm",
        .runner_flags = "-L /usr/arm-linux-gnueabihf",
    },
    {
        .name = "arm-nixos",
        .basin_flags = "--march arm",
        .compiler_flags = "-marm", // tell compiler to not use thumb encodings
        .compiler = "armv7l-unknown-linux-gnueabihf-gcc", // We would have one on Linux and a different one on Windows and for ELOS we might use TCC or chibic (if they support ARM?), on Ubuntu we can use arm-linux-gnueabihf but on NixOS we have armv7l-unknown... instead. SO we provide a list of compilers and check if they exist. Alternatively provide compilers with a table for each OS?
        .runner = "qemu-arm",
        .runner_flags = "-L /usr/arm-linux-gnueabihf",
    },
    
};

typedef struct {
    const char* name;
    unsigned total;
    unsigned passed;
    const char* objdir;
    bool verbose;


    TargetConfiguration* configuration;
} TestSet;


static bool has_extension(const char *filename, const char *extension) {
    size_t a = strlen(filename);
    size_t b = strlen(extension);

    return a >= b && strcmp(filename + a - b, extension) == 0;
}

bool platform_make_directory(const char* path);

char* basin_root;
char* basin_import_dir;
char* basin_test_dir;
const char* objdir = "obj";

static void run_tests(TestSet* testSet, const char *directory) {
    Platform_Directory listing;

    if (!platform_list_directory(directory, &listing)) {
        printf("ERROR: Could not list directory: %s\n", directory);
        testSet->total++;
        return;
    }

    for (size_t i = 0; i < listing.count; i++) {
        Platform_DirectoryEntry *entry = &listing.entries[i];

        if (entry->name[0] == '_') {
            continue;
        }

        char path[PATH_CAPACITY];
        char opath[PATH_CAPACITY];
        char xpath[PATH_CAPACITY];

        if (!platform_path_join(
                path, sizeof(path), directory, entry->name)) {
            printf("ERROR: Path too long: %s\n", entry->name);
            testSet->total++;
            continue;
        }

        if (entry->is_directory) {
            run_tests(testSet, path);
            continue;
        }



        if (!has_extension(entry->name, ".bsn")) continue;

        // Pass a path relative to the tests directory when possible.
        // This keeps output readable and avoids absolute paths.

        snprintf(opath, sizeof(opath), "%s/%s.o", testSet->objdir, entry->name);
        snprintf(xpath, sizeof(xpath), "%s/%s.exe", testSet->objdir, entry->name);

        char command_cc[4096];
        int command_cc_len = 0;
        command_cc_len += snprintf(command_cc + command_cc_len, sizeof(command_cc) - command_cc_len, "%s -o %s %s %s", testSet->configuration->compiler, xpath, opath, testSet->configuration->testutil_object);

        char command_basin[4096];
        int command_basin_len = 0;
        command_basin_len += snprintf(command_basin + command_basin_len, sizeof(command_basin) - command_basin_len, "basin -o %s %s -I %s -I %s %s", opath, path, basin_import_dir, basin_test_dir, testSet->configuration->basin_flags);

        // if (testSet->verbose) {
        //     command_basin_len += snprintf(command_basin + command_basin_len, sizeof(command_basin) - command_basin_len, " -z");
        // } else {
        // }
        command_basin_len += snprintf(command_basin + command_basin_len, sizeof(command_basin) - command_basin_len, " --silent");

        // printf("\nRUNNING %s\n", path);
        // fflush(stdout);
        
        Platform_ProcessResult result;

        #define PLATFORM_RUN(CMD) do {          \
            if (testSet->verbose) {                   \
                printf("%s\n", CMD);                   \
            }                                         \
            result = platform_run(CMD);         \
        } while(0);

        PLATFORM_RUN(command_basin);
        if (result.exit_code == 0) {
            PLATFORM_RUN(command_cc);
        }
        if (result.exit_code == 0) {
            if (testSet->configuration->runner) {
                char command[4096];
                snprintf(command, sizeof(command), "%s %s %s", testSet->configuration->runner, testSet->configuration->runner_flags, xpath);
                PLATFORM_RUN(command);
            } else {
                PLATFORM_RUN(xpath);
            }
        }

        bool passed = result.exit_code == 0;

        if (passed) {
            printf("[PASS] %s %s\n", testSet->configuration->name, path);
            testSet->total++;
            testSet->passed++;
        } else {
            printf("[FAIL] %s %s", testSet->configuration->name, path);

            if (!result.success) {
                printf(" (could not execute)");
            } else {
                printf(" (exit code: %d)", result.exit_code);
            }

            printf("\n");
            testSet->total++;
        }
    }

    platform_free_directory(&listing);
}


bool compile_testutil(TargetConfiguration* config, const char* opath, const char* src_file, bool verbose) {

    #undef PLATFORM_RUN
    #define PLATFORM_RUN(CMD) do {            \
            if (verbose) {                    \
                printf("%s\n", CMD);          \
            }                                 \
            result = platform_run(CMD); \
        } while(0);

    char command[4096];
    snprintf(command, sizeof(command), "%s -c -o %s %s %s", config->compiler, opath, src_file, config->compiler_flags);

    Platform_ProcessResult result;
    PLATFORM_RUN(command);
    if (result.exit_code != 0) {
        printf("ERROR: runner, could not compile %s for %s\n", src_file, config->name);
        // exit(1);
        return false;
    }
    return true;
}

int main(int argc, char **argv) {

    bool verbose = false;

    int argi = 1;
    while (argi < argc) {
        char* arg = argv[argi];
        argi++;

        if (!strcmp(arg, "--objdir")) {
            objdir = argv[argi];
            argi++;
        } else if (!strcmp(arg, "--verbose")) {
            verbose = true;
        } else {
            printf("ERROR: runner, unknown arg '%s'\n", arg);
            return 1;
        }
    }

    // $(OBJDIR)/testutil.o: $(TEST_ROOT)/testutil.c | $(OBJDIR)
    // #	$(SILENT) $(CC) -c $(CFLAGS) -o $@ $^
    //     $(SILENT) arm-linux-gnueabihf-gcc -marm -c $(CFLAGS) -o $@ $^

    if (!objdir) {
        printf("ERROR: runner, -objdir was not specified\n");
        return 1;
    }

    bool createdObjdir = platform_make_directory(objdir);
    if (!createdObjdir) {
        printf("ERROR: runner, cannot make directory %s\n", objdir);
        return 1;
    }


    char* exe_path = platform_get_exe_path();
    if (!exe_path) {
        printf("ERROR: runner, cannot find exe path\n");
        return 1;
    }

    char* bin_dir = platform_get_parent_directory(exe_path);
    if (!bin_dir) {
        printf("ERROR: runner, cannot get parent of %s\n", exe_path);
        return 1;
    }
    // printf("Hi\n");
    // return 0;
    basin_root = platform_get_parent_directory(bin_dir);
    if (!basin_root) {
        printf("ERROR: runner, cannot get basin root (parent of %s)\n", bin_dir);
        return 1;
    }
    free(exe_path);
    free(bin_dir);
    int buffer_size = 4096;
    basin_import_dir = malloc(buffer_size);
    basin_test_dir = malloc(buffer_size);
    snprintf(basin_import_dir, buffer_size, "%s/%s", basin_root, "import");
    snprintf(basin_test_dir, buffer_size, "%s/%s", basin_root, "tests");

    int testSets_max = 50;
    int testSets_len = 0;
    TestSet* testSets = malloc(testSets_max * sizeof(TestSet));
    memset(testSets, 0, testSets_max * sizeof(TestSet));
    

    const char* dirs[] = {
        "runtime",
        // "errors",
        // "todo",
    };

    for (int i = 0; i < sizeof(targetConfigurations)/sizeof(*targetConfigurations);i++) {
        TargetConfiguration* config = &targetConfigurations[i];
        
        int buffer_size = 4096;
        char* src_file = malloc(buffer_size);
        snprintf(src_file, buffer_size, "%s/testutil.c", basin_test_dir);
        char* config_objdir = malloc(buffer_size);
        snprintf(config_objdir, buffer_size, "%s/%s", objdir, config->name);
        char* opath = malloc(buffer_size);
        snprintf(opath, buffer_size, "%s/%s/testutil.o", objdir, config->name);

        platform_make_directory(config_objdir);

        bool success = compile_testutil(config, opath, src_file, verbose);
        if (!success) {
            continue;
        }
        config->testutil_object = opath;

        for (int j = 0; j < sizeof(dirs)/sizeof(*dirs);j++) {
            TestSet* testSet = &testSets[testSets_len];
            testSets_len++;

            testSet->name = dirs[j];
            testSet->configuration = config;
            testSet->objdir = config_objdir;
            testSet->verbose = verbose;

        }
    }

    printf("================================\n");
    printf("       BASIN LANGUAGE TESTS\n");
    printf("================================\n");

    unsigned total = 0;
    unsigned passed = 0;
    for (int i = 0; i < testSets_len; i++) {
        TestSet* testSet = &testSets[i];
        run_tests(testSet, testSet->name);
        total += testSet->total;
        passed += testSet->passed;
    }

    printf("\n================================\n");
    printf("              SUMMARY\n");
    printf("================================\n");

  for (int i = 0; i < testSets_len; i++) {
        TestSet* testSet = &testSets[i];
        printf("%10s %10s: %u/%u passed\n",
            testSet->name, testSet->configuration->name, testSet->passed, testSet->total);
    }
    
    printf("--------------------------------\n");
    printf("Total:   %u/%u passed\n",
           passed, total);

    return passed == total ? 0 : 1;
}








bool platform_path_join(
    char *out,
    size_t capacity,
    const char *a,
    const char *b
) {
    if (!out || !a || !b || capacity == 0) return false;

    size_t a_len = strlen(a);
    size_t b_len = strlen(b);

#ifdef _WIN32
    const char separator = '\\';
#else
    const char separator = '/';
#endif

    bool needs_separator =
        a_len > 0 &&
        a[a_len - 1] != '/' &&
        a[a_len - 1] != '\\';

    size_t required = a_len + b_len + (needs_separator ? 1 : 0) + 1;

    if (required > capacity) return false;

    memcpy(out, a, a_len);

    size_t offset = a_len;

    if (needs_separator) {
        out[offset++] = separator;
    }

    memcpy(out + offset, b, b_len);
    out[offset + b_len] = '\0';

    return true;
}





#ifdef __linux__


#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static bool directory_add(
    Platform_Directory *directory,
    const char *name,
    bool is_directory
) {
    size_t count = directory->count + 1;

    void *memory = realloc(
        directory->entries,
        count * sizeof(Platform_DirectoryEntry)
    );

    if (!memory) return false;

    directory->entries = memory;

    Platform_DirectoryEntry *entry =
        &directory->entries[directory->count];

    entry->name = strdup(name);
    if (!entry->name) return false;

    entry->is_directory = is_directory;
    directory->count = count;

    return true;
}

bool platform_list_directory(
    const char *path,
    Platform_Directory *out_directory
) {
    memset(out_directory, 0, sizeof(*out_directory));

    DIR *dir = opendir(path);
    if (!dir) return false;

    struct dirent *item;
    bool result = true;

    while ((item = readdir(dir))) {
        if (strcmp(item->d_name, ".") == 0 ||
            strcmp(item->d_name, "..") == 0) {
            continue;
        }

        char full_path[4096];

        if (!platform_path_join(
                full_path, sizeof(full_path), path, item->d_name)) {
            result = false;
            break;
        }

        struct stat info;

        if (stat(full_path, &info) != 0) {
            result = false;
            break;
        }

        if (!directory_add(
                out_directory,
                item->d_name,
                S_ISDIR(info.st_mode))) {
            result = false;
            break;
        }
    }

    closedir(dir);

    if (!result) {
        platform_free_directory(out_directory);
    }

    return result;
}

void platform_free_directory(Platform_Directory *directory) {
    for (size_t i = 0; i < directory->count; i++) {
        free(directory->entries[i].name);
    }

    free(directory->entries);
    memset(directory, 0, sizeof(*directory));
}

// Platform_ProcessResult platform_run(const char *command) {
//     Platform_ProcessResult result = { .exit_code = -1 };

//     size_t count = 0;
//     while (arguments && arguments[count]) count++;

//     char **argv = calloc(count + 2, sizeof(char *));
//     if (!argv) return result;

//     argv[0] = (char *)program;

//     for (size_t i = 0; i < count; i++) {
//         argv[i + 1] = (char *)arguments[i];
//     }

//     pid_t pid = fork();

//     if (pid == 0) {
//         execvp(program, argv);
//         _exit(127);
//     }

//     free(argv);

//     if (pid < 0) return result;

//     int status;
//     if (waitpid(pid, &status, 0) < 0) return result;

//     if (WIFEXITED(status)) {
//         result.exit_code = WEXITSTATUS(status);
//         result.success = true;
//     } else if (WIFSIGNALED(status)) {
//         result.exit_code = 128 + WTERMSIG(status);
//         result.success = true;
//     }

//     return result;
// }
Platform_ProcessResult platform_run(const char *command) {
    Platform_ProcessResult result = { .exit_code = -1 };

    if (!command || !command[0]) {
        return result;
    }

    pid_t pid = fork();

    if (pid < 0) {
        return result;
    }

    if (pid == 0) {
        execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        _exit(127);
    }

    int status;
    if (waitpid(pid, &status, 0) < 0) {
        return result;
    }

    if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
        result.success = true;
    } else if (WIFSIGNALED(status)) {
        result.exit_code = 128 + WTERMSIG(status);
        result.success = true;
    }

    return result;
}

bool platform_file_exists(const char *path) {
    struct stat info;
    return stat(path, &info) == 0 && S_ISREG(info.st_mode);
}


#endif





#ifdef _WIN32


#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool directory_add(
    Platform_Directory *directory,
    const char *name,
    bool is_directory
) {
    size_t count = directory->count + 1;

    void *memory = realloc(
        directory->entries,
        count * sizeof(Platform_DirectoryEntry)
    );

    if (!memory) return false;

    directory->entries = memory;

    Platform_DirectoryEntry *entry =
        &directory->entries[directory->count];

    size_t len = strlen(name) + 1;
    entry->name = malloc(len);

    if (!entry->name) return false;

    memcpy(entry->name, name, len);
    entry->is_directory = is_directory;
    directory->count = count;

    return true;
}

bool platform_list_directory(
    const char *path,
    Platform_Directory *out_directory
) {
    memset(out_directory, 0, sizeof(*out_directory));

    char pattern[4096];

    if (!platform_path_join(
            pattern, sizeof(pattern), path, "*")) {
        return false;
    }

    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA(pattern, &data);

    if (handle == INVALID_HANDLE_VALUE) return false;

    bool result = true;

    do {
        if (strcmp(data.cFileName, ".") == 0 ||
            strcmp(data.cFileName, "..") == 0) {
            continue;
        }

        bool is_directory =
            (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

        if (!directory_add(
                out_directory, data.cFileName, is_directory)) {
            result = false;
            break;
        }

    } while (FindNextFileA(handle, &data));

    FindClose(handle);

    if (!result) {
        platform_free_directory(out_directory);
    }

    return result;
}

void platform_free_directory(Platform_Directory *directory) {
    for (size_t i = 0; i < directory->count; i++) {
        free(directory->entries[i].name);
    }

    free(directory->entries);
    memset(directory, 0, sizeof(*directory));
}


Platform_ProcessResult platform_run(const char *command) {
    Platform_ProcessResult result = { .exit_code = -1 };

    STARTUPINFOA startup = {0};
    startup.cb = sizeof(startup);

    PROCESS_INFORMATION process = {0};

    if (!CreateProcessA(
            NULL,
            (char*)command,
            NULL,
            NULL,
            FALSE,
            0,
            NULL,
            NULL,
            &startup,
            &process)) {
        return result;
    }

    WaitForSingleObject(process.hProcess, INFINITE);

    DWORD exit_code = 0;

    if (GetExitCodeProcess(process.hProcess, &exit_code)) {
        result.exit_code = (int)exit_code;
        // result.success = true;
    }
    // printf("RES %d %d\n", result.success, exit_code);

    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    return result;
}

bool platform_file_exists(const char *path) {
    DWORD attributes = GetFileAttributesA(path);

    return attributes != INVALID_FILE_ATTRIBUTES &&
           !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

#endif


static bool _platform_is_directory(const char* path) {
#ifdef _WIN32
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES
        && (attributes & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static bool _platform_create_directory(const char* path) {
#ifdef _WIN32
    if (CreateDirectoryA(path, NULL)) {
        return true;
    }

    return GetLastError() == ERROR_ALREADY_EXISTS
        && _platform_is_directory(path);
#else
    if (mkdir(path, 0777) == 0) {
        return true;
    }

    return errno == EEXIST && _platform_is_directory(path);
#endif
}

static bool _platform_is_separator(char c) {
    return c == '/' || c == '\\';
}

bool platform_make_directory(const char* path) {
    if (!path || !path[0]) {
        return false;
    }

    char buffer[4096];
    size_t len = strlen(path);

    if (len >= sizeof(buffer)) {
        return false;
    }

    memcpy(buffer, path, len + 1);

    // Determine the root length so we don't attempt to create it.
    size_t root_len = 0;

#ifdef _WIN32
    if (len >= 2 && _platform_is_separator(buffer[0])
                 && _platform_is_separator(buffer[1])) {
        // UNC path: \\server\share\directory
        size_t i = 2;

        // Skip server name.
        while (i < len && !_platform_is_separator(buffer[i])) {
            i++;
        }

        // Skip separator.
        if (i < len) {
            i++;
        }

        // Skip share name.
        while (i < len && !_platform_is_separator(buffer[i])) {
            i++;
        }

        root_len = i;
    }
    else if (len >= 2 && buffer[1] == ':') {
        root_len = 2;

        if (len >= 3 && _platform_is_separator(buffer[2])) {
            root_len = 3;
        }
    }
    else if (len >= 1 && _platform_is_separator(buffer[0])) {
        root_len = 1;
    }
#else
    if (_platform_is_separator(buffer[0])) {
        root_len = 1;
    }
#endif

    // Create each parent directory.
    for (size_t i = root_len; i < len; i++) {
        if (!_platform_is_separator(buffer[i])) {
            continue;
        }

        char previous = buffer[i];
        buffer[i] = '\0';

        if (buffer[0] && !_platform_create_directory(buffer)) {
            return false;
        }

        buffer[i] = previous;
    }

    // Create the final directory.
    while (len > root_len && _platform_is_separator(buffer[len - 1])) {
        buffer[--len] = '\0';
    }

    if (len == 0 || (len == root_len && root_len != 0)) {
        return true;
    }

    return _platform_create_directory(buffer);
}

char* platform_get_parent_directory(char* path) {

    int buffer_size = 4096;
    char* buffer = malloc(buffer_size);

    // Find the executable's containing directory.
    char* separator = strrchr(path, '/');

    if (!separator) {
        return NULL;
    }

    int new_len = (size_t)separator - (size_t)path;

    memcpy(buffer, path, new_len);
    buffer[new_len] = '\0';

    return buffer;
}

char* platform_get_exe_path() {

    int buffer_size = 4096;
    char* buffer = malloc(buffer_size);

    if (!buffer || buffer_size == 0) {
        return false;
    }

    int len = 0;

#ifdef _WIN32
    len = (int)GetModuleFileNameA(NULL, buffer, (DWORD)buffer_size);

    if (len == 0 || len >= buffer_size) {
        return NULL;
    }
#else
    len = (int)readlink("/proc/self/exe", buffer, buffer_size - 1);

    if (len <= 0 || (size_t)len >= buffer_size - 1) {
        return NULL;
    }

#endif

    buffer[len] = '\0';

    for (int i=0;i<len;i++) {
        if (buffer[i] == '\\') {
            buffer[i] = '/';
        }
    }

    return buffer;
}

Basin compiler



Possibly useful (incomplete):
- [Basin Language Specification](./docs/spec/Basin%20Language%20Specification.md)
- [Basin Compiler Specification](./docs/spec/Basin%20Language%20Specification.md)


# Building

## Dependencies
- GNU Make 4.3 (much older should work, only basic features are used)
- Compiler that supports C99 (gcc is currently assumed to exist in PATH)

Only GCC and Mingw GCC has been tested. MSVC, clang, TinyCC may be supported/tested in the future.

### Optional dependencies
- Tracy profiling requires tracy client library. `tracy/0.12.2` is included in the project. It is currently compiled and included by default. `ENABLE_TRACY= make` when building to disable tracy. Tracy needs C++11.

@WARNING Tracy has not been tested on Linux.

@TODO Some more options around leaving out tracy, using different version etc.

## Commands

```bash
# Cloning and building
git clone https://github.com/Emarioo/basin
cd basin
make -j

# Setup on Linux
source env.sh
which basin
/mnt/e/dev/basin/bin/basin

# Setup on Windows
env.bat
where basin
E:\dev\basin\bin\basin.exe

# Dev example (latest feature being worked on)
basin dev.bsn
```

# Some sample output

Source code
```c
import "testutil.bsn"

fn test_main() {
    test_begin(__FILE__.ptr)

    test_int(1 + 2, 3)
    test_int(10 - 5, 5)
    test_int(4 * 5, 20)
    test_int(20 / 4, 5)
    test_int(10 % 3, 1)

    test_end()
}
```

Output
```bash
> basin dev.bsn -z

[?] Add task TASK_PARSE
[?] Ready task TASK_PARSE
[0] Started
[0] waiting
[0] pick TASK_PARSE (0 left)
[?] Add task TASK_PARSE
[?] Ready task TASK_PARSE
root: BLOCK
  IMPORT (null) (shared: 0)
  FUNCTION test_main
    BLOCK
      CALL IDENTIFIER test_begin
        arg0: MEMBER ptr
          LITERAL "runtime/operations/math_ops.bsn"
      CALL IDENTIFIER test_int
        arg0: CALL V+V
          arg0: LITERAL 1
          arg1: LITERAL 2
        arg1: LITERAL 3
      CALL IDENTIFIER test_int
        arg0: CALL V-V
          arg0: LITERAL 10
          arg1: LITERAL 5
        arg1: LITERAL 5
      CALL IDENTIFIER test_int
        arg0: CALL V*V
          arg0: LITERAL 4
          arg1: LITERAL 5
        arg1: LITERAL 20
      CALL IDENTIFIER test_int
        arg0: CALL V/V
          arg0: LITERAL 20
          arg1: LITERAL 4
        arg1: LITERAL 5
      CALL IDENTIFIER test_int
        arg0: CALL V%V
          arg0: LITERAL 10
          arg1: LITERAL 3
        arg1: LITERAL 1
      CALL IDENTIFIER test_end
[?] Add task TASK_TYPE_CHECK
[?] Tried mark ready TASK_TYPE_CHECK
[0] waiting
[0] pick TASK_PARSE (0 left)
ANOT public ''
ANOT public ''
ANOT public ''
ANOT public ''
root: BLOCK
  FUNCTION test_begin
  FUNCTION test_end
  FUNCTION test_int
  FUNCTION test_string
[?] Add task TASK_TYPE_CHECK
[?] Ready task TASK_TYPE_CHECK
[?] Ready task TASK_TYPE_CHECK
[0] waiting
[0] pick TASK_TYPE_CHECK (1 left)
TYPECHECK runtime/operations/math_ops.bsn
Gen ir success
[?] Add task TASK_GEN_IR
[?] Ready task TASK_GEN_IR
[0] waiting
[0] pick TASK_GEN_IR (1 left)
Gen Func test_main
  var_addr r0, [.rodata + 0]
  call test_begin, r0 ->
  imm r1, 1
  imm r2, 2
  add r0, r1, r2
  imm r1, 3
  call test_int, r0, r1 ->
  imm r1, 10
  imm r2, 5
  sub r0, r1, r2
  imm r1, 5
  call test_int, r0, r1 ->
  imm r1, 4
  imm r2, 5
  mul r0, r1, r2
  imm r1, 20
  call test_int, r0, r1 ->
  imm r1, 20
  imm r2, 4
  div r0, r1, r2
  imm r1, 5
  call test_int, r0, r1 ->
  imm r1, 10
  imm r2, 3
  mod r0, r1, r2
  imm r1, 1
  call test_int, r0, r1 ->
  call test_end ->
[?] Add task TASK_GEN_MACHINE
[?] Ready task TASK_GEN_MACHINE
Gen ir success
[0] waiting
[0] pick TASK_GEN_MACHINE (1 left)
hexdump 0x6258aa099da0 + 0xe8:
55 48 81 ec 40 00 00 00 48 8b ec 4c
8d 3d 00 00 00 00 49 8b ff e8 00 00
00 00 49 c7 c7 01 00 00 00 49 c7 c6
02 00 00 00 4d 03 fe 49 c7 c6 03 00
00 00 49 8b f6 49 8b ff e8 00 00 00
00 49 c7 c7 0a 00 00 00 49 c7 c6 05
00 00 00 4d 2b fe 49 c7 c6 05 00 00
00 49 8b f6 49 8b ff e8 00 00 00 00
49 c7 c7 04 00 00 00 49 c7 c6 05 00
00 00 4d 0f af fe 49 c7 c6 14 00 00
00 49 8b f6 49 8b ff e8 00 00 00 00
49 c7 c7 14 00 00 00 49 c7 c6 04 00
00 00 49 8b c7 48 99 49 f7 fe 4c 8b
f8 49 c7 c6 05 00 00 00 49 8b f6 49
8b ff e8 00 00 00 00 49 c7 c7 0a 00
00 00 49 c7 c6 03 00 00 00 49 8b c7
48 99 49 f7 fe 4c 8b fa 49 c7 c6 01
00 00 00 49 8b f6 49 8b ff e8 00 00
00 00 e8 00 00 00 00 48 81 c4 40 00
00 00 5d c3
Gen machine success
[0] waiting
[0] pick TASK_TYPE_CHECK (0 left)
TYPECHECK /mnt/e/dev/basin/tests/testutil.bsn
Gen ir success
[?] Add task TASK_GEN_IR
[?] Ready task TASK_GEN_IR
[0] waiting
[0] pick TASK_GEN_IR (0 left)
Gen Func test_begin
 skip no body test_begin
Gen Func test_end
 skip no body test_end
Gen Func test_int
 skip no body test_int
Gen Func test_string
 skip no body test_string
Gen ir success
[0] waiting
Gen object file /mnt/e/dev/basin/obj/linux/x86_64/math_ops.bsn.o
Sections [4]
  .stack, 0 bytes
  .rodata, 32 bytes
  .data, 0 bytes
  .bss, 0 bytes
Functions [1]
  test_main, 232 bytes
Data Objects [0]
[0] Stopped
Threads finished
```

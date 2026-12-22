#pragma once

/*
    This file is forcefully included everywhere
*/

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>

#include "tracy/TracyC.h"

// @TODO Move these elsewhere.
//   common.h perhaps?
#include "basin/util/assert.h"
#include "basin/logger.h"

typedef uint64_t u64;
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;

typedef int64_t i64;
typedef int32_t i32;
typedef int16_t i16;
typedef int8_t i8;


#ifdef _WIN32
    #define OS_WINDOWS
#endif
#ifdef __linux__
    #define OS_LINUX
#endif



#pragma once

#include "basin/common.h"

#define K_STRUCT   "struct"
#define K_FN       "fn"
#define K_ENUM     "enum"
#define K_GLOBAL   "global"
#define K_IMPORT   "import"
#define K_LIBRARY  "library"
#define K_AS       "as"
#define K_FROM     "from"
#define K_CONST    "const"
#define K_VAR      "var"
#define K_FOR      "for"
#define K_WHILE    "while"
#define K_IF       "if"
#define K_ELSE     "else"
#define K_SWITCH   "switch"
#define K_CASE     "case"
#define K_DEFAULT  "default"
#define K_IN       "in"
#define K_RETURN   "return"
#define K_CONTINUE "continue"
#define K_BREAK    "break"
#define K_DEFER    "defer"

#define EOF_RUNE 0
typedef u32 Rune;

typedef struct {
    Compilation* compilation;
    Driver*      driver;
    Import*      import;
    u32          head; // token head
    
    cstring temp_cstring;
    string temp_string;

    SourceLocation bad_location;
    jmp_buf jump_state;
    CLocation c_location; // token causing bad syntax
    char error_message[512];

    // Zones for tracy are cleaned up when long jumping.
    int zones_cap;
    int zones_len;
    TracyCZoneCtx* zones;
} ParserUtilContext;

void init_parser_util(ParserUtilContext* ctx, Compilation* compilation, Import* import);

void cleanup_profile_zones(ParserUtilContext* ctx);
void push_profile_zone(ParserUtilContext* ctx, TracyCZoneCtx zone);
void pop_profile_zone(ParserUtilContext* ctx);

bool compute_source_info(Import* import, SourceLocation location, int* out_line, int* out_column, string* out_code);
void import_init_line_positions(Import* import);

void _parse_error(ParserUtilContext* context, SourceLocation loc, char* fmt, ...);

SourceLocation _srcloc(ParserUtilContext* context);
u32 _headpos(ParserUtilContext* context);
void _restorepos(ParserUtilContext* context, int pos);

void _advance(ParserUtilContext* context);
int _peek_rune(ParserUtilContext* context, int n);

bool _skip_space(ParserUtilContext* context);
bool _skip_non_newline_space(ParserUtilContext* context);

// @TODO Peek operation is a bad name. We don't peek. We try to match and if we fail
//   don't throw an error because we expect to try parse other characters.
bool _match_rune(ParserUtilContext* context, int rune, bool peek_operation);
bool _match_newline(ParserUtilContext* context, bool peek_operation);
bool _match_word(ParserUtilContext* context, const char* word, bool peek_operation);
bool _match_string(ParserUtilContext* context, string* outstring, bool peek_operation);
bool _match_int(ParserUtilContext* context, i64* out_value, bool peek_operation);
bool _match_float(ParserUtilContext* context, double* out_value, bool peek_operation);
bool _match_id(ParserUtilContext* context, cstring* outstring, bool peek_operation);
bool _match_symbol(ParserUtilContext* context, cstring* outstring, bool peek_operation);



#include "basin/frontend/parser_util.h"


void init_parser_util(ParserUtilContext* ctx, Compilation* compilation, Import* import) {
    ctx->import = import;
    ctx->compilation = compilation;
    ctx->driver = compilation->driver;
    ctx->head = 0;
}

void cleanup_profile_zones(ParserUtilContext* ctx) {
    while (ctx->zones_len) {
        ctx->zones_len--;
        TracyCZoneEnd(ctx->zones[ctx->zones_len]);
    }
}

void push_profile_zone(ParserUtilContext* ctx, TracyCZoneCtx zone) {
    if (ctx->zones_len + 1 >= ctx->zones_cap) {
        int new_cap = ctx->zones_cap * 2 + 100;
        void* new_zones = mem__allocate(new_cap, ctx->zones);
        ctx->zones = new_zones;
        ctx->zones_cap = new_cap;
    }
    ctx->zones[ctx->zones_len] = zone;
    ctx->zones_len++;
}
void pop_profile_zone(ParserUtilContext* ctx) {
    ASSERT(ctx->zones_len > 0);
    ctx->zones_len--;
}

void import_init_line_positions(Import* import) {
    u32 head = 0;

    array_init(&import->line_positions, import->text.len / 40);

    array_push(&import->line_positions, &head);
    
    while(head < import->text.len) {
        int cur_head = head;
        char chr = import->text.ptr[head];
        head++;

        if(chr == '\n') {
            array_push(&import->line_positions, &head);
        }
    }
}

static int pos_to_line_index(Import* import, int position) {
    TracyCZone(zone, 1);
    int* data = import->line_positions.ptr;
    int  len  = import->line_positions.len;
    int  high = len-1;
    int  low  = 0;
    int  mid, val;

    while (true) {
        mid = (high+low)/2;
        val = data[mid];
        if (position < val) {
            high = mid-1;
            if (position >= data[mid-1]) {
                mid = mid-1;
                break;
            }
        } else if(position > val) {
            low = mid+1;
            if (position < data[mid+1]) {
                break;
            }
        } else if (high == low || position == val) {
            break;
        }
    }
    TracyCZoneEnd(zone);
    return mid;
}

bool compute_source_info(Import* import, SourceLocation location, int* out_line, int* out_column, string* out_code) {
    TracyCZone(zone, 1);

    bool result = false;

    if(out_line) {
        *out_line = 0;
    }
    if(out_column) {
        *out_column = 0;
    }
    if(out_code) {
        out_code->ptr = NULL;
        out_code->len = 0;
        out_code->max = 0;
    }
    if(location.import_id == INVALID_IMPORT_ID) {
        goto end;
    }
    
    string text = {};
    text.ptr = import->text.ptr;
    text.len = import->text.len;

    if(!text.ptr) {
        goto end;
    }

    int nr_tabs = 0;
    int line_index = pos_to_line_index(import, location.position);
    int line = line_index + 1;
    int column = 1;
    int head_at_line_start = import->line_positions.ptr[line_index];
    u32 head = head_at_line_start;

    while(head < text.len) {
        char chr = text.ptr[head];
        head++;

        if(chr == '\n') {
            head--;
            break;
        }
        if(head <= location.position) {
            column+=1;
            if(chr == '\t') {
                nr_tabs++;
            }
        }
    }
    
    if(out_line) {
        *out_line = line;
    }
    if(out_column) {
        *out_column = column;
    }
    if(out_code) {
        char* code = text.ptr + head_at_line_start;
        int len = head - head_at_line_start;
        // Create code string like this:
        //     value = call_func(1, x, 5)
        //             ^

        out_code->len = len + 1 // length of characters on the line + newline
            + (column-1) + 1 + 1; // amount of spaces + arrow + newline
        out_code->max = out_code->len;
        out_code->ptr = mem__alloc(out_code->max + 1); // +1 for null character
        // @TODO If we parse strange characters or bytes then
        //   those characters will be nothing when printed.
        //   (not even whitespace). We should convert them
        //   to \0 and \x15 with perhaps gray ANSI coloring.
        memcpy(out_code->ptr, code, len);
        out_code->ptr[len] = '\n';
        out_code->ptr[out_code->len] = '\0';

        char* arrow_code = out_code->ptr + len + 1;

        int arrow_head = 0;
        while(arrow_head < nr_tabs) {
            arrow_code[arrow_head++] = '\t';
        }
        while(arrow_head < column-1) {
            arrow_code[arrow_head++] = ' ';
        }
        arrow_code[arrow_head] = '^';
        arrow_code[arrow_head+1] = '\n';
    }

    result = true;

end:
    TracyCZoneEnd(zone);
    return result;
}


void _parse_error(ParserUtilContext* context, SourceLocation loc, char* fmt, ...) {
    context->bad_location = loc;

    va_list ap;
    va_start(ap, fmt);
    vsnprintf(context->error_message, sizeof(context->error_message), fmt, ap);
    va_end(ap);

    longjmp(context->jump_state, 1);
}

SourceLocation _srcloc(ParserUtilContext* context) {
    // @TODO Handle out of bounds
    SourceLocation loc = {};
    loc.import_id = context->import->import_id;
    loc.position = context->head;

    #ifdef DEBUG_BUILD
    loc.path = context->import->path.ptr;
    compute_source_info(context->import, loc, &loc.line, NULL, NULL);
    #endif

    return loc;
}

bool _skip_space(ParserUtilContext* context) {
    u32 head_start = context->head;
    while (context->head < context->import->text.len) {
        char rune = context->import->text.ptr[context->head];
        char rune2 = 0;
        if (context->head+1 < context->import->text.len) {
            rune2 = context->import->text.ptr[context->head+1];
        }
        if (rune == '/' && rune2 == '/') {
            context->head += 2;
            while(context->head < context->import->text.len) {
                char rune = context->import->text.ptr[context->head];
                context->head += 1;
                if(rune == '\n') {
                    break;
                }
            }
        } else if (rune == '/' && rune2 == '*') {
            context->head += 2;
            u32 depth = 1;
            while(context->head < context->import->text.len) {
                char rune = context->import->text.ptr[context->head];
                char rune2 = 0;
                if (context->head + 1 < context->import->text.len) {
                    rune2 = context->import->text.ptr[context->head+1];
                }
                context->head += 1;
                if(rune == '/' && rune2 == '*') {
                    context->head += 1;
                    depth++;
                    continue;
                }
                if(rune == '*' && rune2 == '/') {
                    context->head += 1;
                    depth--;
                    if(depth == 0)
                        break;
                }
            }
        } else if (rune == '\t' || rune == ' ' || rune == '\n' || rune == '\r' || rune == '\f') {
            context->head++;
        } else {
            break;
        }
    }

    return head_start != context->head;
}

bool _skip_non_newline_space(ParserUtilContext* context) {
    u32 head_start = context->head;
    while (context->head < context->import->text.len) {
        char rune = context->import->text.ptr[context->head];
        char rune2 = 0;
        char rune3 = 0;
        if (context->head+1 < context->import->text.len) {
            rune2 = context->import->text.ptr[context->head+1];
        }
        if (context->head+2 < context->import->text.len) {
            rune3 = context->import->text.ptr[context->head+2];
        }
        if (rune == '/' && rune2 == '/') {
            context->head += 2;
            while(context->head < context->import->text.len) {
                char rune = context->import->text.ptr[context->head];
                if(rune == '\n') {
                    break;
                }
                context->head += 1;
            }
        } else if (rune == '/' && rune2 == '*') {
            context->head += 2;
            u32 depth = 1;
            while(context->head < context->import->text.len) {
                char rune = context->import->text.ptr[context->head];
                char rune2 = 0;
                if (context->head + 1 < context->import->text.len) {
                    rune2 = context->import->text.ptr[context->head+1];
                }
                context->head += 1;
                if(rune == '/' && rune2 == '*') {
                    context->head += 1;
                    depth++;
                    continue;
                }
                if(rune == '*' && rune2 == '/') {
                    context->head += 1;
                    depth--;
                    if(depth == 0)
                        break;
                }
            }
        } else if (rune == '\t' || rune == ' ' || rune == '\r' || rune == '\f') {
            context->head++;
        } else if (rune == '\\' && (rune2 == '\n' || (rune2 == '\r' && rune3 == '\n'))) {
            if (rune2 == '\r') {
                context->head+3;
            } else {
                context->head+2;
            }
        } else {
            break;
        }
    }

    return head_start != context->head;
}

int _peek_rune(ParserUtilContext* context, int n) {
    if (context->head + n >= context->import->text.len) {
        // _parse_error(context, (const TokenExt*)&context->stream->tokens[context->head], "Unexpected token, wanted '%s'", name_from_token(kind));
        return EOF_RUNE;
    }
    // @TODO Handle out of bounds
    char current_rune = context->import->text.ptr[context->head + n];
    return current_rune;
}

u32 _headpos(ParserUtilContext* context) {
    // if (context->head >= context->import->text.len) {
    //     SourceLocation loc = srcloc();
    //     // @TODO Fix this. does it happen?
    //     _parse_error(context, loc, "End of file, internal failure.");
    //     return -1;
    // }
    return context->head;
}

void _restorepos(ParserUtilContext* context, int pos) {
    context->head = pos;
}

bool _match_rune(ParserUtilContext* context, int rune, bool peek_operation) {
    if (context->head >= context->import->text.len) {
        if (rune == EOF_RUNE) {
            return true;
        }
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected end of file, wanted '%c'", rune);
        }
        return false;
    }
    char current_rune = context->import->text.ptr[context->head];
    if (current_rune != rune) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected token, wanted '%c'", rune);
        }
        return false;
    }
    context->head++;
    return true;
}

bool _match_newline(ParserUtilContext* context, bool peek_operation) {
    if (context->head >= context->import->text.len) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected end of file, wanted newline");
        }
        return false;
    }
    char current_rune = context->import->text.ptr[context->head];
    if (current_rune != '\n' && current_rune != '\r') {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected token, wanted newline");
        }
        return false;
    }
    context->head++;
    
    // Carriage return root of all evil?
    if (current_rune == '\r') {
        if (context->head < context->import->text.len) {
            char current_rune = context->import->text.ptr[context->head];
            if (current_rune == '\n') {
                context->head++;
            }
        }
    }

    return true;
}

bool _match_word(ParserUtilContext* context, const char* word, bool peek_operation) {
    if (context->head >= context->import->text.len) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected end of file, wanted '%s'", word);
        }
        return false;
    }

    u32 word_len = strlen(word);
    u32 index = 0;
    while (index < context->import->text.len) {
        char chr = context->import->text.ptr[context->head + index];
        if (chr != word[index]) {
            if (!peek_operation) {
                SourceLocation loc = _srcloc(context);
                _parse_error(context, loc, "Unexpected token, wanted '%s'", word);
            }
            return false;
        }
        index++;
        if (index == word_len) {
            break;
        }
    }

    context->head += index;

    return true;
}

bool _match_string(ParserUtilContext* context, string* outstring, bool peek_operation) {
    if (context->head >= context->import->text.len) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected token, wanted literal string.");
        }
        return false;
    }

    char rune = context->import->text.ptr[context->head];
    if (rune != '"') {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected token, wanted literal string.");
        }
        return false;
    }
    u32 head = context->head + 1;

    string text = context->import->text;
    
    u32 head_start = head;
    while(head < text.len) {
        // Handle UTF-8 encoding here? or maybe nothing special is needed?
        char chr = text.ptr[head];
        head++;
        if(chr == '"' && text.ptr[head-2] != '\\') {
            break;
        }
    }
    // @TODO Handle if we broke out of loop because of EOF without ending quote.
    u32 head_end = head - 1;

    u32 str_length = head_end - head_start;
    string outstr = string_create(str_length);

    char* ptr = outstr.ptr;
    u32 index = 0;
    int real_count = 0;
    while (index < str_length) {
        char chr = text.ptr[head_start + index];
        index++;
        if (chr == '\\') {
            if (index < str_length) {
                char chr2 = text.ptr[head_start + index];
                if (chr2 == 'n') {
                    index++;
                    ptr[real_count] = '\n';
                    real_count++;
                    continue;
                } else if (chr2 == 't') {
                    index++;
                    ptr[real_count] = '\t';
                    real_count++;
                    continue;
                } else if (chr2 == 'r') {
                    index++;
                    ptr[real_count] = '\r';
                    real_count++;
                    continue;
                } else if (chr2 == 'e') {
                    index++;
                    ptr[real_count] = '\033';
                    real_count++;
                    continue;
                }  else if (chr2 == '"') {
                    index++;
                    ptr[real_count] = '"';
                    real_count++;
                    continue;
                }  else if (chr2 == '\'') {
                    index++;
                    ptr[real_count] = '\'';
                    real_count++;
                    continue;
                } else if (chr2 == '0') {
                    index++;
                    ptr[real_count] = '\0';
                    real_count++;
                    continue;
                } else if (chr2 == '\\') {
                    index++;
                    ptr[real_count] = '\\';
                    real_count++;
                    continue;
                } else if (chr2 == 'x') {
                    index++;
                    char c0 = text.ptr[head_start + index];
                    char c1 = text.ptr[head_start + index+1];
                    index+=2;
                    if (!is_hex(c0) || !is_hex(c1)) {
                        char* bad_text     = text.ptr + head_start + index - 4;
                        int   bad_text_len = (index) - (index - 4);
                        // @TODO Add location of error.
                        fprintf(stderr, "ERROR: Invalid escape sequence '%.*s'. (\\xXX)\n", bad_text_len, bad_text);
                        ASSERT(false);
                    }
                    ptr[real_count] = (hex_to_byte(c0) << 4) | hex_to_byte(c1);
                    real_count++;
                    continue;
                } else {
                    u32 codepoint;
                    if (chr2 == 'u') {
                        index++;
                        char c0 = text.ptr[head_start + index];
                        char c1 = text.ptr[head_start + index+1];
                        char c2 = text.ptr[head_start + index+2];
                        char c3 = text.ptr[head_start + index+3];
                        index += 4;
                        if (!is_hex(c0) || !is_hex(c1)|| !is_hex(c2) || !is_hex(c3)) {
                            char* bad_text     = text.ptr + head_start + index - 6;
                            int   bad_text_len = (index) - (index - 6);
                            // @TODO Add location of error.
                            fprintf(stderr, "ERROR: Invalid escape sequence '%.*s'. (\\uXXXX)\n", bad_text_len, bad_text);
                            ASSERT(false);
                        }
                        // @TODO Error check, c0,c1,c2,c3 should be [0-9a-fA-F]
                        codepoint = (hex_to_byte(c0) << 12) | (hex_to_byte(c1) << 8) | (hex_to_byte(c2) << 4) | (hex_to_byte(c3));
                        goto emit_codepoint;
                    } else if (chr2 == 'U') {
                        index++;
                        char c0 = text.ptr[head_start + index];
                        char c1 = text.ptr[head_start + index+1];
                        char c2 = text.ptr[head_start + index+2];
                        char c3 = text.ptr[head_start + index+3];
                        char c4 = text.ptr[head_start + index+4];
                        char c5 = text.ptr[head_start + index+5];
                        char c6 = text.ptr[head_start + index+6];
                        char c7 = text.ptr[head_start + index+7];
                        index += 8;
                        if (!is_hex(c0) || !is_hex(c1)|| !is_hex(c2) || !is_hex(c3)||
                        !is_hex(c4) || !is_hex(c5)|| !is_hex(c6) || !is_hex(c7)) {
                            char* bad_text     = text.ptr + head_start + index - 10;
                            int   bad_text_len = (index) - (index - 10);
                            // @TODO Add location of error.
                            fprintf(stderr, "ERROR: Invalid escape sequence '%.*s'. (\\uXXXX)\n", bad_text_len, bad_text);
                            ASSERT(false);
                        }
                        goto emit_codepoint;
                    }
                    if (false) {
                    emit_codepoint:
                        if (codepoint <= 0x7F) {
                            ptr[real_count] = codepoint;
                            real_count+=1;
                        } else if (codepoint <= 0x7FF) {
                            ptr[real_count]   = 0b11000000 | (codepoint >> 6);
                            ptr[real_count+1] = 0b10000000 | (codepoint & 0b111111);
                            real_count+=2;
                        } else if (codepoint <= 0xFFFF) {
                            ptr[real_count]   = 0b11100000 | (codepoint >> 12);
                            ptr[real_count+1] = 0b10000000 | ((codepoint >> 6) & 0b111111);
                            ptr[real_count+2] = 0b10000000 | (codepoint & 0b111111);
                            real_count+=3;
                        } else if (codepoint <= 0x10FFFF) {
                            ptr[real_count]   = 0b11100000 | (codepoint >> 18);
                            ptr[real_count+1] = 0b10000000 | ((codepoint >> 12) & 0b111111);
                            ptr[real_count+2] = 0b10000000 | ((codepoint >> 6) & 0b111111);
                            ptr[real_count+3] = 0b10000000 | (codepoint & 0b111111);
                            real_count+=4;
                        }
                        continue;
                    }
                }
            } else {
                fprintf(stderr, "ERROR: Strings cannot be larger than 65536 characters (token was %d chars.)\n", head_start);
                ASSERT(false);
            }
        }
        ptr[real_count] = chr;
        real_count++;
    }
    // @TODO Detect missing ending quote
    outstr.len = real_count;
    outstr.ptr[outstr.len] = '\0';
    context->head = head;
    *outstring = outstr;
    return true;
}

bool _match_int(ParserUtilContext* context, i64* out_value, bool peek_operation) {
    if (context->head >= context->import->text.len) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected end of file, wanted literal int");
        }
        return false;
    }

    // @TODO match keyword
    
    string text = context->import->text;
    i64 accumulator = 0;
    u32 head = context->head;

    char rune = text.ptr[head];
    char rune2 = 0;
    if (head + 1 < text.len) {
        rune2 = text.ptr[head+1];
    }
    if (rune == '0' && rune2 == 'x') {
        head += 2;
        while(head < text.len) {
            char chr = text.ptr[head];
            if((chr >= '0' && chr <= '9')) {
                // @TODO Error for overflow
                accumulator = accumulator * 16 + chr - '0';
            } else if ((chr|32) >= 'a' && (chr|32) <= 'f') {
                accumulator = accumulator * 16 + (chr|32) - 'a' + 10;
            } else if (chr == '_') {
                // skip, _ is used for nice formatting in big numbers
            } else {
                break;
            }
            head++;
        }
    } else if (rune == '0' && rune2 == 'o') {
        head += 2;
        while(head < text.len) {
            char chr = text.ptr[head];
            if(chr >= '0' && chr <= '7') {
                accumulator = accumulator * 8 + chr - '0';
            } else if (chr == '_') {
                // skip
            } else {
                break;
            }
            head++;
        }
    } else if (rune == '0' && rune2 == 'b') {
        head += 2;
        while(head < text.len) {
            char chr = text.ptr[head];
            if(chr >= '0' && chr <= '1') {
                accumulator = accumulator * 2 + chr - '0';
            } else if (chr == '_') {
                // skip
            } else {
                break;
            }
            head++;
        }
    } else if(rune >= '0' && rune <= '9') {
        while(head < text.len) {
            char chr = text.ptr[head];
            if(chr >= '0' && chr <= '9') {
                accumulator = accumulator * 10 + chr - '0';
            } else if (chr == '_') {
                // skip
            } else {
                break;
            }
            head++;
        }
    } else {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected token, wanted literal integer.");
        }
        return false;
    }

    context->head = head;
    *out_value = accumulator;
    return true;
}


static bool _consume_float_digits(
    string text,
    u32* head,
    double* value,
    bool fractional,
    u32* out_count
) {
    u32 count = 0;
    double place = 0.1;

    while (*head < text.len) {
        char chr = text.ptr[*head];

        if (chr >= '0' && chr <= '9') {
            i32 digit = chr - '0';

            if (fractional) {
                *value += digit * place;
                place *= 0.1;
            } else {
                *value = *value * 10.0 + digit;
            }

            count++;
            (*head)++;
        } else if (chr == '_') {
            // Underscores must separate digits.
            if (count == 0 ||
                *head + 1 >= text.len ||
                text.ptr[*head + 1] < '0' ||
                text.ptr[*head + 1] > '9') {
                return false;
            }

            (*head)++;
        } else {
            break;
        }
    }

    *out_count = count;
    return count > 0;
}


bool _match_float(ParserUtilContext* context, double* out_value, bool peek_operation) {
    string text = context->import->text;

    // @TODO There may be rounding issues if we want to follow IEEE-754.

    if (context->head >= text.len) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected end of file, wanted literal float.");
        }
        return false;
    }

    u32 head = context->head;
    double value = 0.0;
    u32 count = 0;

    // Integer part.
    if (!_consume_float_digits(text, &head, &value, false, &count)) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected token, wanted literal float.");
        }
        return false;
    }

    bool is_float = false;

    // Fractional part.
    if (head < text.len && text.ptr[head] == '.') {
        is_float = true;
        head++;

        if (!_consume_float_digits(text, &head, &value, true, &count)) {
            goto invalid_float;
        }
    }

    // Scientific notation.
    if (head < text.len &&
        (text.ptr[head] == 'e' || text.ptr[head] == 'E')) {

        is_float = true;
        head++;

        bool negative_exponent = false;

        if (head < text.len &&
            (text.ptr[head] == '+' || text.ptr[head] == '-')) {
            negative_exponent = text.ptr[head] == '-';
            head++;
        }

        if (head >= text.len ||
            text.ptr[head] < '0' ||
            text.ptr[head] > '9') {
            goto invalid_float;
        }

        i32 exponent = 0;

        while (head < text.len) {
            char chr = text.ptr[head];

            if (chr >= '0' && chr <= '9') {
                // Prevent integer overflow on enormous exponents.
                if (exponent < 100000) {
                    exponent = exponent * 10 + chr - '0';

                    if (exponent > 100000) {
                        exponent = 100000;
                    }
                }
                head++;
            } else if (chr == '_') {
                if (head + 1 >= text.len ||
                    text.ptr[head + 1] < '0' ||
                    text.ptr[head + 1] > '9') {
                    goto invalid_float;
                }
                head++;
            } else {
                break;
            }
        }

        // Apply exponent using exponentiation by squaring.
        double scale = 10.0;
        double factor = 1.0;

        while (exponent > 0) {
            if (exponent & 1) {
                factor *= scale;
            }

            scale *= scale;
            exponent >>= 1;
        }

        if (negative_exponent) {
            value /= factor;
        } else {
            value *= factor;
        }
    }

    // Plain integers are not float literals.
    if (!is_float) {
        goto invalid_float;
    }

    context->head = head;
    *out_value = value;
    return true;

invalid_float:
    if (!peek_operation) {
        SourceLocation loc = _srcloc(context);
        _parse_error(context, loc, "Invalid literal float.");
    }

/*
Test data to try
123.456	123.456
0.5	0.5
12.244e5	1224400
12e5	1200000
12e-5	0.00012
1_000.25	1000.25
1.5E+2	150
123	Not a float
12.	Invalid
12.abc	Invalid
12e	Invalid
12e+	Invalid
1__2.3	Invalid
*/

    return false;
}

bool _match_id(ParserUtilContext* context, cstring* outstring, bool peek_operation) {
    if (context->head >= context->import->text.len) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "EOF, wanted identifier");
        }
        return false;
    }
  
    string text = context->import->text;
    u32 head_start = context->head;
    u32 head = context->head;

    char rune = text.ptr[head];
    if(! (((rune|32) >= 'a' && (rune|32) <= 'z') || rune == '_' || (unsigned)rune > 128)) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected token, wanted identifier.");
        }
        return false;
    }

    cstring outstr = {};
    outstr.ptr = text.ptr + head_start;

    while(head < text.len) {
        char rune = text.ptr[head];
        if(((rune|32) >= 'a' && (rune|32) <= 'z') || rune == '_' || (rune >= '0' && rune <= '9') || (unsigned)rune > 128) {
            head++;
        } else {
            break;
        }
    }
    outstr.len = head - head_start;
    context->head = head;

    *outstring = outstr;
    return true;
}


bool _match_symbol(ParserUtilContext* context, cstring* outstring, bool peek_operation) {
    if (context->head >= context->import->text.len) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "EOF, wanted symbol");
        }
        return false;
    }

  
    string text = context->import->text;
    u32 head_start = context->head;
    u32 head = context->head;

    char rune = text.ptr[head];
    if(! (((rune|32) >= 'a' && (rune|32) <= 'z') || rune == '_' || rune == '.' || rune == '$' || (unsigned)rune > 128)) {
        if (!peek_operation) {
            SourceLocation loc = _srcloc(context);
            _parse_error(context, loc, "Unexpected token, wanted symbol.");
        }
        return false;
    }

    cstring outstr = {};
    outstr.ptr = text.ptr + head_start;

    // @TODO For compatibility with GNU Assembler backslash followed by newline should be ignored even in the middle of symbol names.

    while(head < text.len) {
        char rune = text.ptr[head];
        if(((rune|32) >= 'a' && (rune|32) <= 'z') || rune == '_' || rune == '.' || rune == '$' || (rune >= '0' && rune <= '9') || (unsigned)rune > 128) {
            head++;
        } else {
            break;
        }
    }
    outstr.len = head - head_start;
    context->head = head;

    *outstring = outstr;
    return true;
}

void _advance(ParserUtilContext* context) {
    if (context->head >= context->import->text.len)
        return;
    // @TODO Advance more than one byte if unicode character.
    context->head += 1;
}






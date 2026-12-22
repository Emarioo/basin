#pragma once

#include "basin/util/assert.h"

typedef struct string {
    // YOU CANNOT REARRANGE THESE FIELDS.
    // CODE DEPENDS ON IT BEING THIS BECAUSE OF INITIALIZER
    char* ptr;
    u32 len;
    u32 max;
} string;

typedef struct cstring {
    // YOU CANNOT REARRANGE THESE FIELDS.
    // CODE DEPENDS ON IT BEING THIS BECAUSE OF INITIALIZER
    const char* ptr;
    u32 len;
} cstring;

static inline cstring cstr(string s) {
    return (cstring) { s.ptr, s.len };
}
static inline cstring cstr_cptr(const char* s) {
    if (s == NULL)
        return (cstring){};
    return (cstring) { s, strlen(s) };
}

// text null terminated
int string_find(const char* text, int pos, const char* pattern);
int string_rfind(const char* text, int pos, const char* pattern);

bool string_equal_cstr(cstring str, char* ptr);
bool string_equal(cstring a, cstring b);
bool string_endswith(cstring text, cstring pattern);

string string_create(int cap);
string string_clone_cstr(cstring text);
string string_clone_cptr(const char* text);
string string_clone(const char* text, int len);
void   string_cleanup(string* str);

void string_good_slashes(string* str);
void string_good_slashes_cptr(char* str);

void   string_append_cstr(string* str, cstring cstr);
void   string_append_cptr(string* str, const char* cptr);
void   string_append_char(string* str, char c);
void   string_append(string* str, const char* text, int len);


static inline bool is_hex(char letter) {
    return (letter >= '0' && letter <= '9') || ((letter|32) >= 'a' && (letter|32) <= 'f');
}
static inline int hex_to_byte(char letter) {
    return letter <= '9' ? letter - '0' : (letter|32) - 'a' + 10;
} 

#ifdef IMPL_PLATFORM

#include "platform/platform.h"

bool string_equal_cstr(cstring str, char* ptr) {
    u32 len = strlen(ptr);
    return str.len == len && !memcmp(str.ptr, ptr, len);
}

bool string_equal(cstring a, cstring b) {
    return a.len == b.len && !memcmp(a.ptr, b.ptr, a.len);
}
bool string_endswith(cstring text, cstring pattern) {
    return text.len >= pattern.len && !memcmp(text.ptr + text.len - pattern.len, pattern.ptr, pattern.len);
}

int string_find(const char* text, int pos, const char* pattern) {
    char* ptr = strstr(text + pos, pattern);
    if (!ptr) {
        return -1;
    }
    return (int)(ptr - text);
}
int string_rfind(const char* text, int pos, const char* pattern) {
    int pattern_len = strlen(pattern);
    if (pattern_len == 1) {
        char c = pattern[0];
        while (pos >= 0 && text[pos] != c) pos--;
        return pos;
    }

    ASSERT(false);
    return 0;
}

string string_create(int cap) {
    string s = {};
    s.max = cap;
    s.ptr = mem__alloc(s.max + 1);
    ASSERT(s.ptr);
    return s;
}
string string_clone_cstr(cstring text) {
    return string_clone(text.ptr, text.len);
}

string string_clone_cptr(const char* text) {
    return string_clone(text, strlen(text));
}

string string_clone(const char* text, int len) {
    string out;
    out.len = len;
    out.max = out.len;
    out.ptr = mem__alloc(out.max + 1);
    if(out.len) {
        memcpy(out.ptr, text, out.len);
    }
    out.ptr[out.len] = '\0';
    return out;
}
void string_cleanup(string* str) {
    mem__free(str->ptr);
    memset(str, 0, sizeof(*str));
}


void string_append_cstr(string* str, cstring cstr) {
    string_append(str, cstr.ptr, cstr.len);
}
void string_append_cptr(string* str, const char* cptr) {
    string_append(str, cptr, strlen(cptr));
}
void string_append_char(string* str, char c) {
    string_append(str, &c, 1);
}
void string_append(string* str, const char* text, int len) {
    if (str->len + len > str->max) {
        int new_max = str->max*2 + 10 + len;
        str->ptr = mem__realloc(new_max + 1, str->ptr);
        str->max = new_max;
    }
    memcpy(str->ptr + str->len, text, len);
    str->len += len;
    str->ptr[str->len] = '\0';
}


void string_good_slashes(string* str) {
    if (!str)
        return;
    for (size_t i=0;i<str->len;i++) {
        if (str->ptr[i] == '\\') {
            str->ptr[i] = '/';
        }
    }
}
void string_good_slashes_cptr(char* str) {
    if (!str)
        return;
    size_t len = strlen(str);
    for (size_t i=0;i<len;i++) {
        if (str[i] == '\\') {
            str[i] = '/';
        }
    }
}


#endif // IMPL_PLATFORM

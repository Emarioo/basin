
#pragma once

#include "platform/platform.h"
#include "basin/util/assert.h"

typedef struct {
    u8* ptr;
    int cap; // Capacity in bits
} Bitset;

void bitset_init(Bitset* bitset, int initial_cap);
void bitset_cleanup(Bitset* bitset);
void bitset_resize(Bitset* bitset, int new_cap);
void bitset_clear(Bitset* bitset);

void bitset_set(Bitset* bitset, int index);
void bitset_unset(Bitset* bitset, int index);
bool bitset_get(Bitset* bitset, int index);
#define bitset_cap(BITSET) ((BITSET)->cap)


#ifdef IMPL_PLATFORM

void bitset_init(Bitset* bitset, int initial_cap) {
    ASSERT_INDEX(initial_cap >= 0);

    memset(bitset, 0, sizeof(*bitset));

    if (initial_cap > 0) {
        int byte_count = (initial_cap + 7) / 8;

        bitset->ptr = mem__alloc(byte_count);
        memset(bitset->ptr, 0, byte_count);
        bitset->cap = initial_cap;
    }
}

void bitset_cleanup(Bitset* bitset) {
    mem__free(bitset->ptr);

    bitset->ptr = NULL;
    bitset->cap = 0;
}

void bitset_resize(Bitset* bitset, int new_cap) {
    ASSERT_INDEX(new_cap >= 0);

    if (new_cap <= bitset->cap) {
        return;
    }

    int old_byte_count = (bitset->cap + 7) / 8;
    int new_byte_count = (new_cap + 7) / 8;

    bitset->ptr = mem__realloc(new_byte_count, bitset->ptr);

    memset(
        bitset->ptr + old_byte_count,
        0,
        new_byte_count - old_byte_count
    );

    bitset->cap = new_cap;
}

void bitset_clear(Bitset* bitset) {
    int byte_count = (bitset->cap + 7) / 8;
    memset(bitset->ptr, 0, byte_count);
}

void bitset_set(Bitset* bitset, int index) {
    ASSERT_INDEX(index >= 0 && index < bitset->cap);

    bitset->ptr[index / 8] |= (u8)(1u << (index % 8));
}

void bitset_unset(Bitset* bitset, int index) {
    ASSERT_INDEX(index >= 0 && index < bitset->cap);

    bitset->ptr[index / 8] &= (u8)~(1u << (index % 8));
}

bool bitset_get(Bitset* bitset, int index) {
    ASSERT_INDEX(index >= 0 && index < bitset->cap);

    return (bitset->ptr[index / 8] & (u8)(1u << (index % 8))) != 0;
}

#endif // IMPL_PLATFORM

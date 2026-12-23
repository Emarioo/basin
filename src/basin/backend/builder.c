
#include "basin/backend/builder.h"


void builder_attach_buffer(MachineBuilder* builder, u8* data, u32 size, u32 capacity) {
    ASSERT(!data);
    ASSERT(!size);
    ASSERT(!capacity);
    builder->buffer = data;
    builder->buffer_len = size;
    builder->buffer_max = capacity;
}

void builder_detach_buffer(MachineBuilder* builder, u8** data, u32* size, u32* capacity) {
    // We do not assert to check if buffer exists because it is
    // acceptable to add no bytes to the buffer. (empty section)
    *data     = builder->buffer;
    *size     = builder->buffer_len;
    *capacity = builder->buffer_max;
    builder->buffer = 0;
    builder->buffer_len = 0;
    builder->buffer_max = 0;
}

void builder_reserve_bytes(MachineBuilder* builder, int size) {
    if (!(builder->buffer_len + size >= builder->buffer_max)) {
        return;
    }
    int new_max = builder->buffer_max * 2 + size;
    builder->buffer = mem__allocate(new_max, builder->buffer);
    builder->buffer_max = new_max;
}


void builder_emit_bytes(MachineBuilder* builder, void* data, int size) {
    builder_reserve_bytes(builder, size);
    memcpy(builder->buffer + builder->buffer_len, data, size);
    builder->buffer_len += size;
}


u32 builder_buffer_size(MachineBuilder* builder) {
    return builder->buffer_len;
}
void builder_emit1(MachineBuilder* builder, u8 value) {
    builder->buffer[builder->buffer_len++] = value;
}
void builder_emit2(MachineBuilder* builder, u16 value) {
    *(u16*)&builder->buffer[builder->buffer_len] = value;
    builder->buffer_len += 2;
}
void builder_emit4(MachineBuilder* builder, u32 value) {
    *(u32*)&builder->buffer[builder->buffer_len] = value;
    builder->buffer_len += 4;
}
void builder_emit8(MachineBuilder* builder, u64 value) {
    *(u64*)&builder->buffer[builder->buffer_len] = value;
    builder->buffer_len += 8;
}

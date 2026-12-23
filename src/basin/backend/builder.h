#pragma once


#include "basin/backend/codegen.h"

typedef struct MachineBuilder {

    // MachineFunction* function;

    u8* buffer;
    u32 buffer_len;
    u32 buffer_max;

    int pointer_size;

} MachineBuilder;


void builder_attach_buffer(MachineBuilder* builder, u8* data, u32 size, u32 capacity);
void builder_detach_buffer(MachineBuilder* builder, u8** data, u32* size, u32* capacity);

static inline void builder_attach_function(MachineBuilder* builder, MachineFunction* function) {
    builder_attach_buffer(builder,
        function->code,
        function->code_len,
        function->code_max);
}
static inline void builder_detach_function(MachineBuilder* builder, MachineFunction* function) {
    builder_detach_buffer(builder,
        &function->code,
        &function->code_len,
        &function->code_max);
}

void builder_reserve_bytes(MachineBuilder* builder, int size);
void builder_emit_bytes(MachineBuilder* builder, void* data, int size);

u32  builder_buffer_size(MachineBuilder* builder);
void builder_emit1(MachineBuilder* builder, u8 value);
void builder_emit2(MachineBuilder* builder, u16 value);
void builder_emit4(MachineBuilder* builder, u32 value);
void builder_emit8(MachineBuilder* builder, u64 value);

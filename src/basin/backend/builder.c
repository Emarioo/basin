
#include "basin/backend/builder.h"

void builder_reserve_bytes(MachineBuilder* builder, int size) {
    if (!(builder->function->code_len + size >= builder->function->code_max)) {
        return;
    }
    int new_max = builder->function->code_max * 2 + size;
    builder->function->code = mem__allocate(new_max, builder->function->code);
    builder->function->code_max = new_max;
}


void builder_emit_bytes(MachineBuilder* builder, void* data, int size) {
    builder_reserve_bytes(builder, size);
    memcpy(builder->function->code + builder->function->code_len, data, size);
    builder->function->code_len += size;
}

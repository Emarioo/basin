#pragma once


#include "basin/backend/codegen.h"

typedef struct MachineBuilder {

    MachineFunction* function;

    int pointer_size;

} MachineBuilder;




void builder_emit_bytes(MachineBuilder* builder, void* data, int size);


void builder_reserve_bytes(MachineBuilder* builder, int size);


#include "basin/frontend/typetree.h"


TypeInstance* register_type(TypeTree* typeTree, PrimitiveKind kind, cstring name) {
    TypeInstance type = {
        .kind = kind,
        .name = string_clone_cstr(name),
    };
    int index = atomic_array_push(&typeTree->typeInstances, &type);
    ASSERT(index != -1);
    TypeInstance* out = atomic_array_getptr(&typeTree->typeInstances, index);
    ASSERT(out);
    return out;
}



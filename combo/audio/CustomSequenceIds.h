#pragma once

#include <stddef.h>
#include <stdint.h>

static inline int AudioCollection_NextCustomSequenceId(int id, int reservedId) {
    while (id < UINT16_MAX && (id == reservedId || AudioCollection_HasSequenceNum((uint16_t)id))) {
        ++id;
    }
    return id;
}

static inline size_t AudioCollection_CustomSequenceMapSize(int start, int count, int reservedId) {
    int end = start;
    for (int i = 0; i < count && end < UINT16_MAX; ++i) {
        end = AudioCollection_NextCustomSequenceId(end, reservedId);
        if (end < UINT16_MAX) {
            ++end;
        }
    }
    return (size_t)end;
}

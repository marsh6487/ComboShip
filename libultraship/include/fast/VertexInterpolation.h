#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace Fast {

struct VertexInterpolationRange {
    const void* source;
    const void* replacement;
    size_t sizeBytes;
};

inline const void* ResolveInterpolatedVertices(const void* source, std::span<const VertexInterpolationRange> ranges) {
    const auto address = reinterpret_cast<uintptr_t>(source);
    for (const auto& range : ranges) {
        const auto offset = address - reinterpret_cast<uintptr_t>(range.source);
        if (offset < range.sizeBytes) {
            return static_cast<const std::byte*>(range.replacement) + offset;
        }
    }
    return source;
}

} // namespace Fast

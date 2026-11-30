#pragma once

#include "PlayerFlexSkinPolicy.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <span>
#include <string>

namespace PlayerSkinSource {
using Matrix = PlayerFlexSkin::Matrix;
using Vec = std::array<float, 3>;
using Quat = std::array<float, 4>;
inline constexpr unsigned MaxBones = 32;
inline constexpr unsigned MaxVertices = 18000;
inline constexpr unsigned MaxBuffers = 64;
inline constexpr unsigned MaxDrawVertices = 100000;
inline constexpr unsigned BlobPadding = 16;

struct Influence {
    unsigned bone;
    float weight;
};
struct SourceVertex {
    Vec point;
    unsigned first, end, dominant;
};
struct Buffer {
    std::string name;
    unsigned count;
};
struct Binding {
    uint8_t spring = 0, amount = 0;
};
struct Plan {
    std::vector<SourceVertex> vertices;
    std::vector<Influence> influences;
    std::vector<Buffer> buffers;
};
struct Reader {
    std::span<const uint8_t> bytes;
    bool valid = true;

    uint32_t ReadU32() {
        if (bytes.size() < 4) {
            valid = false;
            return 0;
        }
        uint32_t result =
            uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8) | (uint32_t(bytes[2]) << 16) | (uint32_t(bytes[3]) << 24);
        bytes = bytes.subspan(4);
        return result;
    }
    float ReadFloat() {
        return std::bit_cast<float>(ReadU32());
    }
    std::string ReadName(size_t size) {
        if (size > bytes.size()) {
            valid = false;
            return {};
        }
        std::string result(reinterpret_cast<const char*>(bytes.data()), size);
        bytes = bytes.subspan(size);
        return result;
    }
};

inline std::span<const uint8_t> Payload(std::span<const uint8_t> blob) {
    // FactoryBinaryBlobV0 appends its standard native-audio overread padding.
    if (blob.size() < BlobPadding)
        return {};
    return blob.first(blob.size() - BlobPadding);
}

inline std::optional<Plan> Decode(std::span<const uint8_t> bytes, const std::vector<Matrix>& inverse,
                                  std::string_view prefix) {
    constexpr std::array<uint8_t, 8> magic{ 'R', 'I', 'G', 'V', '1', 0, 0, 0 };
    if (bytes.size() < magic.size() || !std::equal(magic.begin(), magic.end(), bytes.begin()))
        return {};
    Reader input{ bytes.subspan(magic.size()) };
    const unsigned count = input.ReadU32(), bones = input.ReadU32(), buffers = input.ReadU32();
    if (!input.valid || !count || count > MaxVertices || !bones || bones > MaxBones || bones != inverse.size() ||
        !buffers || buffers > MaxBuffers ||
        input.bytes.size() < bones * 64ull + count * (12 + 4ull * bones) + buffers * 8ull)
        return {};

    // The native float inverse binds are identical to the validated palette.
    for (const Matrix& matrix : inverse)
        for (float component : matrix)
            if (input.ReadFloat() != component)
                return {};

    Plan plan;
    plan.vertices.resize(count);
    for (auto& vertex : plan.vertices) {
        for (float& component : vertex.point) {
            component = input.ReadFloat();
            if (!PlayerFlexSkin::Finite(component) || std::abs(component) > 32767.f)
                return {};
        }
    }
    for (auto& vertex : plan.vertices) {
        vertex.first = plan.influences.size();
        float largest = 0.f, total = 0.f;
        for (unsigned bone = 0; bone < bones; ++bone) {
            const float value = input.ReadFloat();
            if (!PlayerFlexSkin::Finite(value) || value < 0.f || value > 1.f)
                return {};
            if (value > 0.f)
                plan.influences.push_back({ bone, value });
            if (value > largest) {
                largest = value;
                vertex.dominant = bone;
            }
            total += value;
        }
        if (std::abs(total - 1.f) > .00001f)
            return {};
        vertex.end = plan.influences.size();
    }
    unsigned allVertices = 0;
    for (unsigned i = 0; i < buffers; ++i) {
        const auto length = input.ReadU32(), vertices = input.ReadU32();
        if (!length || length > 240 || !vertices || vertices > MaxDrawVertices - allVertices)
            return {};
        const auto name = input.ReadName(length);
        if (!input.valid || !name.starts_with(prefix) || !name.ends_with("/Vertices") ||
            name.find("..") != std::string::npos || name.find('\\') != std::string::npos ||
            name.find('\0') != std::string::npos ||
            std::any_of(plan.buffers.begin(), plan.buffers.end(),
                        [&](const Buffer& buffer) { return buffer.name == name; }))
            return {};
        allVertices += vertices;
        plan.buffers.push_back({ name, vertices });
    }
    if (!input.valid || !input.bytes.empty())
        return {};
    return plan;
}

inline float Dot(const Quat& a, const Quat& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
}
inline Quat Multiply(const Quat& a, const Quat& b) {
    return { a[0] * b[0] - a[1] * b[1] - a[2] * b[2] - a[3] * b[3],
             a[0] * b[1] + a[1] * b[0] + a[2] * b[3] - a[3] * b[2],
             a[0] * b[2] - a[1] * b[3] + a[2] * b[0] + a[3] * b[1],
             a[0] * b[3] + a[1] * b[2] - a[2] * b[1] + a[3] * b[0] };
}
inline Quat Conjugate(const Quat& a) {
    return { a[0], -a[1], -a[2], -a[3] };
}
inline Quat Scale(Quat a, float scale) {
    for (float& value : a)
        value *= scale;
    return a;
}
inline Vec Rotate(const Quat& q, const Vec& vec) {
    auto out = Multiply(Multiply(q, { 0.f, vec[0], vec[1], vec[2] }), Conjugate(q));
    return { out[1], out[2], out[3] };
}
inline Vec VectorTransform(const Matrix& matrix, const Vec& vector) {
    Vec out;
    for (unsigned row = 0; row < 3; ++row)
        out[row] = matrix[row] * vector[0] + matrix[4 + row] * vector[1] + matrix[8 + row] * vector[2];
    return out;
}
inline Matrix Compose(const Matrix& a, const Matrix& b) {
    Matrix out{};
    for (unsigned col = 0; col < 4; ++col)
        for (unsigned row = 0; row < 4; ++row)
            for (unsigned i = 0; i < 4; ++i)
                out[col * 4 + row] += a[i * 4 + row] * b[col * 4 + i];
    return out;
}
inline float BasisDot(const Matrix& m, unsigned a, unsigned b) {
    return m[a] * m[b] + m[a + 1] * m[b + 1] + m[a + 2] * m[b + 2];
}
inline bool Uniform(const Matrix& m, float squareScale) {
    const float tolerance = squareScale * .035f;
    for (float v : m)
        if (!PlayerFlexSkin::Finite(v))
            return false;
    return std::abs(BasisDot(m, 0, 0) - squareScale) < tolerance &&
           std::abs(BasisDot(m, 4, 4) - squareScale) < tolerance &&
           std::abs(BasisDot(m, 8, 8) - squareScale) < tolerance && std::abs(BasisDot(m, 0, 4)) < tolerance &&
           std::abs(BasisDot(m, 0, 8)) < tolerance && std::abs(BasisDot(m, 4, 8)) < tolerance &&
           (m[0] * (m[5] * m[10] - m[9] * m[6]) - m[4] * (m[1] * m[10] - m[9] * m[2]) +
            m[8] * (m[1] * m[6] - m[5] * m[2])) > 0.f;
}
inline std::optional<Matrix> WaistInverse(const Matrix& waist) {
    const float scale2 = BasisDot(waist, 0, 0);
    if (!(scale2 > 1.e-10f && scale2 < 100.f) || !Uniform(waist, scale2))
        return {};
    Matrix inverse{};
    inverse[15] = 1.f;
    for (unsigned r = 0; r < 3; ++r) {
        for (unsigned c = 0; c < 3; ++c) {
            inverse[c * 4 + r] = waist[r * 4 + c] / scale2;
            inverse[12 + r] -= inverse[c * 4 + r] * waist[12 + c];
        }
    }
    return inverse;
}

struct Dual {
    Quat real, dual;
};
inline Quat MatrixToQuat(const Matrix& m) {
    const float trace = m[0] + m[5] + m[10];
    Quat q;
    if (trace > 0.f) {
        const float s = 2.f * std::sqrt(1.f + trace);
        q = { s * .25f, (m[6] - m[9]) / s, (m[8] - m[2]) / s, (m[1] - m[4]) / s };
    } else if (m[0] >= m[5] && m[0] >= m[10]) {
        const float s = 2.f * std::sqrt(1.f + m[0] - m[5] - m[10]);
        q = { (m[6] - m[9]) / s, s * .25f, (m[4] + m[1]) / s, (m[8] + m[2]) / s };
    } else if (m[5] >= m[10]) {
        const float s = 2.f * std::sqrt(1.f + m[5] - m[0] - m[10]);
        q = { (m[8] - m[2]) / s, (m[4] + m[1]) / s, s * .25f, (m[9] + m[6]) / s };
    } else {
        const float s = 2.f * std::sqrt(1.f + m[10] - m[0] - m[5]);
        q = { (m[1] - m[4]) / s, (m[8] + m[2]) / s, (m[9] + m[6]) / s, s * .25f };
    }
    return Scale(q, 1.f / std::sqrt(Dot(q, q)));
}
inline Dual Transform(const Matrix& m) {
    const Quat rotation = MatrixToQuat(m);
    return { rotation, Scale(Multiply({ 0.f, m[12], m[13], m[14] }, rotation), .5f) };
}
inline Dual Blend(const std::array<Dual, MaxBones>& transform, const std::vector<Influence>& weights,
                  const SourceVertex& vertex) {
    Dual sum{};
    const auto& dominant = transform[vertex.dominant].real;
    for (unsigned i = vertex.first; i < vertex.end; ++i) {
        const auto [bone, value] = weights[i];
        const auto& [real, dual] = transform[bone];
        const float w = Dot(real, dominant) < 0.f ? -value : value;
        for (unsigned component = 0; component < 4; ++component) {
            sum.real[component] += w * real[component];
            sum.dual[component] += w * dual[component];
        }
    }
    const float norm = 1.f / std::sqrt(Dot(sum.real, sum.real));
    return { Scale(sum.real, norm), Scale(sum.dual, norm) };
}
inline Vec Position(const Dual& q, const Vec& point) {
    auto rotated = Rotate(q.real, point);
    const auto offset = Multiply(q.dual, Conjugate(q.real));
    for (unsigned axis = 0; axis < 3; ++axis)
        rotated[axis] += 2.f * offset[axis + 1];
    return rotated;
}
} // namespace PlayerSkinSource

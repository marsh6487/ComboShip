#pragma once

#include <string>
#include <string_view>
#include <tinyxml2.h>

namespace SOH::Unbound {

// These six geometry lists use split calls around hand-authored triangles. Some parts carry
// real work, including restoring the vertex cache. Never infer emptiness from a part number.
inline bool IsSplitChamberGeometry(std::string_view path) {
    if (path.starts_with("alt/")) {
        path.remove_prefix(4);
    }
    constexpr std::string_view prefix = "custom/temple_sages/chamber/kenjyanoma_room_0DL_";
    if (!path.starts_with(prefix)) {
        return false;
    }
    path.remove_prefix(prefix.size());
    return path == "001608_tri_0" ||
           (path.size() == 12 && path.starts_with("010CD8_tri_") && path.back() >= '0' && path.back() <= '4');
}

template <typename Archives> bool IsEmptyChamberPart(Archives& archives, std::string_view path) {
    constexpr std::string_view prefix = "custom/temple_sages/chamber/part_";
    if (!path.starts_with(prefix)) {
        return false;
    }
    const auto number = path.substr(prefix.size());
    if (number.empty() || number.size() > 3 || number.find_first_not_of("0123456789") != std::string_view::npos) {
        return false;
    }

    // Compare the exact bytes from the winning mounted archive. No nested ResourceManager jobs
    // or future waits inside a loader worker. Aliases, missing files and unknown encodings stay live.
    constexpr std::string_view empty = "<DisplayList Version=\"0\">\n  <EndDisplayList />\n</DisplayList>";
    const std::string normal(path);
    const std::string alt = "alt/" + normal;
    if (archives.HasFile(normal + ".meta") || archives.HasFile(alt + ".meta") || !archives.HasFile(normal)) {
        return false;
    }
    const auto matches = [&](const std::string& name) {
        const auto file = archives.LoadFile(name);
        return file && file->Buffer && file->BufferOffset == 0 && file->Buffer->size() == empty.size() &&
               std::string_view(file->Buffer->data(), file->Buffer->size()) == empty;
    };
    // A normal parent can be reused after an Alt toggle. Preserve calls with work on either side.
    return matches(normal) && (!archives.HasFile(alt) || matches(alt));
}

template <typename Archives>
void TrimEmptyChamberParts(Archives& archives, std::string_view path, tinyxml2::XMLDocument& document) {
    if (!IsSplitChamberGeometry(path)) {
        return;
    }
    auto* root = document.FirstChildElement("DisplayList");
    if (!root || root->IntAttribute("Version", -1) != 0) {
        return;
    }

    // Restrict to the original straight-line mesh format. Branches or list-relative addressing
    // in a replacement must retain their original command offsets.
    size_t calls = 0;
    for (auto* child = root->FirstChildElement(); child; child = child->NextSiblingElement()) {
        const std::string_view tag(child->Name());
        if (tag == "CallDisplayList") {
            if (!child->Attribute("Path") || ++calls > 300) {
                return;
            }
        } else if (tag != "LoadVertices" && tag != "Triangle1" && tag != "Triangles2" && tag != "EndDisplayList") {
            return;
        }
    }
    for (auto* call = root->FirstChildElement("CallDisplayList"); call;) {
        auto* next = call->NextSiblingElement("CallDisplayList");
        if (IsEmptyChamberPart(archives, call->Attribute("Path"))) {
            root->DeleteChild(call);
        }
        call = next;
    }
}

} // namespace SOH::Unbound

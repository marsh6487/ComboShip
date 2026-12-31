#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "../soh/unbound/TempleSagesDisplayLists.h"

namespace {
using namespace SOH::Unbound;
struct File {
    std::shared_ptr<std::vector<char>> Buffer;
    size_t BufferOffset = 0;
};
struct Archives {
    std::map<std::string, std::string> files;
    bool HasFile(const std::string& name) const {
        return files.contains(name);
    }
    auto LoadFile(const std::string& name) const {
        auto file = std::make_shared<File>();
        const auto& data = files.at(name);
        file->Buffer = std::make_shared<std::vector<char>>(data.begin(), data.end());
        return file;
    }
};
const std::string base = "custom/temple_sages/chamber/";
const std::string parent = base + "kenjyanoma_room_0DL_010CD8_tri_2";
const std::string part = base + "part_17";
const std::string empty = "<DisplayList Version=\"0\">\n  <EndDisplayList />\n</DisplayList>";
const std::string triangle = "<DisplayList Version=\"0\"><Triangle1/><EndDisplayList/></DisplayList>";
void TestOverrides() {
    Archives packs;
    const auto calls = [&](const std::string& root, const std::string& before) {
        const auto xml = "<DisplayList Version=\"0\">" + before + "<CallDisplayList Path=\"" + part +
                         "\"/><EndDisplayList/></DisplayList>";
        tinyxml2::XMLDocument doc;
        assert(doc.Parse(xml.c_str()) == tinyxml2::XML_SUCCESS);
        TrimEmptyChamberParts(packs, root, doc);
        return doc.RootElement()->FirstChildElement("CallDisplayList") != nullptr;
    };
    assert(calls(parent, ""));
    packs.files[part] = empty;
    assert(!calls(parent, "") && !calls("alt/" + parent, ""));
    assert(calls(parent + "0", "") && calls("other", "") && calls(parent, "<BranchList/>"));
    packs.files["alt/" + part] = triangle;
    assert(calls(parent, ""));
    packs.files["alt/" + part] = empty;
    assert(!calls(parent, ""));
    packs.files[part] = triangle;
    assert(calls("alt/" + parent, ""));
    packs.files[part] = empty;
    packs.files[part + ".meta"] = "{}";
    assert(calls(parent, ""));
    packs.files.erase(part + ".meta");
    packs.files["alt/" + part + ".meta"] = "{}";
    assert(calls("alt/" + parent, ""));
    assert(!IsEmptyChamberPart(packs, base + "part_1_vtx"));
}
std::string Read(const std::filesystem::path& p) {
    std::ifstream file(p, std::ios::binary);
    assert(file.good());
    return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
}
std::vector<std::string> Commands(const tinyxml2::XMLDocument& doc, const Archives& packs, const std::string& variant,
                                  size_t& calls) {
    std::vector<std::string> result;
    for (auto* node = doc.RootElement()->FirstChildElement(); node; node = node->NextSiblingElement()) {
        if (std::string_view(node->Name()) == "CallDisplayList") {
            ++calls;
            // Independently expand each part, preserving every non-return command in order.
            tinyxml2::XMLDocument child;
            assert(child.Parse(packs.files.at(variant + node->Attribute("Path")).c_str()) == tinyxml2::XML_SUCCESS);
            for (auto* step = child.RootElement()->FirstChildElement(); step; step = step->NextSiblingElement()) {
                if (std::string_view(step->Name()) != "EndDisplayList") {
                    tinyxml2::XMLPrinter printer;
                    step->Accept(&printer);
                    result.emplace_back(printer.CStr());
                }
            }
        } else {
            tinyxml2::XMLPrinter printer;
            node->Accept(&printer);
            result.emplace_back(printer.CStr());
        }
    }
    return result;
}
void TestPackagedChamber(const std::filesystem::path& root) {
    Archives packs;
    for (const auto* variant : { "", "alt/" }) {
        for (const auto& file : std::filesystem::directory_iterator(root / variant / base)) {
            const auto name = file.path().filename().string();
            if (name.starts_with("part_") && !name.ends_with("_vtx")) {
                packs.files.emplace(variant + base + name, Read(file.path()));
            }
        }
    }
    for (const std::string variant : { "", "alt/" }) {
        size_t before = 0;
        size_t after = 0;
        for (const char* mesh :
             { "001608_tri_0", "010CD8_tri_0", "010CD8_tri_1", "010CD8_tri_2", "010CD8_tri_3", "010CD8_tri_4" }) {
            const auto name = variant + base + "kenjyanoma_room_0DL_" + mesh;
            tinyxml2::XMLDocument doc;
            assert(doc.Parse(Read(root / name).c_str()) == tinyxml2::XML_SUCCESS);
            const auto expected = Commands(doc, packs, variant, before);
            TrimEmptyChamberParts(packs, name, doc);
            assert(Commands(doc, packs, variant, after) == expected);
        }
        assert(before == 842 && after == 4);
        std::cout << "PASS " << (variant.empty() ? "base" : "Alt") << " Chamber split calls " << before << " -> "
                  << after << " with identical expanded geometry commands\n";
    }
}
} // namespace

int main(int argc, char** argv) {
    assert(argc == 2);
    TestOverrides();
    TestPackagedChamber(argv[1]);
}

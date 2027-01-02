#pragma once

#include "TempleSagesDisplayLists.h"
#include <fast/resource/factory/DisplayListFactory.h>
#include <ship/resource/archive/ArchiveManager.h>
#include <utility>
#include <variant>

namespace SOH::Unbound {

// The normal XML decoder still owns every command. Only prune proven empty calls from
// the per-import XML tree, before any pointers to its decoded instructions are published.
class TempleSagesDisplayListFactory final : public Ship::ResourceFactoryXML {
  public:
    explicit TempleSagesDisplayListFactory(std::shared_ptr<Ship::ArchiveManager> archives)
        : archives(std::move(archives)) {
    }

    std::shared_ptr<Ship::IResource> ReadResource(std::shared_ptr<Ship::File> file,
                                                  std::shared_ptr<Ship::ResourceInitData> initData) override {
        if (archives && file && initData && !initData->Parent && IsSplitChamberGeometry(initData->Path)) {
            const auto* xml = std::get_if<std::shared_ptr<tinyxml2::XMLDocument>>(&file->Reader);
            if (xml && *xml) {
                try {
                    TrimEmptyChamberParts(*archives, initData->Path, **xml);
                } catch (...) {
                    // A failed optional read leaves that call and all remaining calls in place.
                }
            }
        }
        return decoder.ReadResource(std::move(file), std::move(initData));
    }

  private:
    std::shared_ptr<Ship::ArchiveManager> archives;
    Fast::ResourceFactoryXMLDisplayListV0 decoder;
};

} // namespace SOH::Unbound

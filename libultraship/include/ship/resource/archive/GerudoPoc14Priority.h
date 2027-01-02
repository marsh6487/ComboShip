#pragma once

#include <string_view>

namespace Ship::GerudoPoc14Priority {
template <typename ArchivePtr>
bool Approved(const ArchivePtr& archive) {
    return archive &&
           archive->HasFile("objects/forms/gerudo/object_link_boy/POC14/FreeRun") &&
           archive->HasFile("objects/forms/gerudo/object_link_child/POC14/FreeRun") &&
           archive->HasFile("objects/forms/gerudo/object_link_boy/gLinkAdultSkel/Skin/Palette") &&
           archive->HasFile("objects/forms/gerudo/object_link_child/gLinkChildSkel/Skin/Palette");
}

// Existing POC14 entries remain atomic even with multiple legacy archives.
// Missing entries, unrelated forms and subsequent complete POC14 revisions
// retain the normal last-mounted behavior.
template <typename ArchivePtr>
bool Preserve(std::string_view path, bool incomingApproved, const ArchivePtr& current) {
    return !incomingApproved && path.starts_with("objects/forms/gerudo/") && Approved(current);
}
} // namespace Ship::GerudoPoc14Priority

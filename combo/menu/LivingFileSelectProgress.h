#pragma once

#include <stdint.h>

// Menu-only snapshot. These fields are copied from the selected saved file,
// never synthesized by loading or healing the active gameplay inventory.
#define LIVING_PROGRESS_FIELDS(X) \
    X(shovelOwned)                \
    X(dominionOwned)              \
    X(pokeballOwned)              \
    X(extEquipOwnedBits)          \
    X(extTunicLayoutVersion)      \
    X(extBootsLayoutVersion)      \
    X(lanternFireType)            \
    X(weaponUpgrades)             \
    X(twilightUpgrade)            \
    X(ultrashotOwned)             \
    X(netEquipped)                \
    X(bottomlessBottleMode)       \
    X(powerKegOwned)              \
    X(tradeAdultOwned)            \
    X(shieldOwned)                \
    X(capeOwned)                  \
    X(pendantOwned)               \
    X(caneSkills)                 \
    X(quartzOwned)                \
    X(bombArrowsOwned)            \
    X(wandRodsOwned)              \
    X(ootMasksOwned)              \
    X(slateRunesOwned)            \
    X(seasonsRodOwned)            \
    X(hyliasGraceOwned)           \
    X(phantomHourglassOwned)      \
    X(timeGateOwned)              \
    X(magicMirrorOwned)           \
    X(cojiroPartnerOwned)

typedef struct {
#define FIELD(name) uint32_t name;
    LIVING_PROGRESS_FIELDS(FIELD)
#undef FIELD
    uint16_t ownedItems[48];
    uint8_t bottleSlots[8];
    uint32_t tradeAdultRevision[23];
    uint8_t comboObtained[128];
    uint8_t comboObtainedFc[512];
    uint32_t foreignQuest;
    uint32_t foreignSkullTokens;
    uint8_t marioMask;
    uint8_t banjoMask;
    uint8_t ritoMask;
    uint8_t pictobox;
    uint8_t clawshot;
    uint8_t spells;
    uint8_t slingshot;
    uint8_t boomerang;
    uint8_t hammer;
    uint8_t hookshotLevel;
    uint8_t separateFeather;
} LivingFileSelectProgress;

#ifdef __cplusplus
extern "C++" {
#include <algorithm>
#include <iterator>

template <typename Nei>
inline void LivingProgress_CopyCommon(LivingFileSelectProgress& destination, const Nei& source) {
#define FIELD(name) destination.name = source.name;
    LIVING_PROGRESS_FIELDS(FIELD)
#undef FIELD
    std::copy(std::begin(source.ownedItems), std::end(source.ownedItems), destination.ownedItems);
    std::copy(std::begin(source.bottleSlots), std::end(source.bottleSlots), destination.bottleSlots);
    std::copy(std::begin(source.tradeAdultRevision), std::end(source.tradeAdultRevision),
              destination.tradeAdultRevision);
    static_assert(sizeof(source.comboObtainedFc) == sizeof(destination.comboObtainedFc));
    std::copy(std::begin(source.comboObtained), std::end(source.comboObtained), destination.comboObtained);
    std::copy(std::begin(source.comboObtainedFc), std::end(source.comboObtainedFc), destination.comboObtainedFc);
}
} // extern "C++"
#endif

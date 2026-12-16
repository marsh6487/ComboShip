#include "fast/resource/factory/TextureFactory.h"
#include "fast/resource/type/Texture.h"
#include "fast/shadow_eye_material.h"
#include "spdlog/spdlog.h"

namespace Fast {

std::shared_ptr<Ship::IResource>
ResourceFactoryBinaryTextureV0::ReadResource(std::shared_ptr<Ship::File> file,
                                             std::shared_ptr<Ship::ResourceInitData> initData) {
    if (!FileHasValidFormatAndReader(file, initData)) {
        return nullptr;
    }

    auto texture = std::make_shared<Texture>(initData);
    auto reader = std::get<std::shared_ptr<Ship::BinaryReader>>(file->Reader);

    texture->Type = (TextureType)reader->ReadUInt32();
    texture->Width = reader->ReadUInt32();
    texture->Height = reader->ReadUInt32();
    texture->ImageDataSize = reader->ReadUInt32();
    texture->mImageBuffer = file->Buffer;
    texture->ImageData = reinterpret_cast<uint8_t*>(file->Buffer->data() + reader->GetBaseAddress());

    return texture;
}

std::shared_ptr<Ship::IResource>
ResourceFactoryBinaryTextureV1::ReadResource(std::shared_ptr<Ship::File> file,
                                             std::shared_ptr<Ship::ResourceInitData> initData) {
    if (!FileHasValidFormatAndReader(file, initData)) {
        return nullptr;
    }

    auto texture = std::make_shared<Texture>(initData);
    auto reader = std::get<std::shared_ptr<Ship::BinaryReader>>(file->Reader);

    texture->Type = (TextureType)reader->ReadUInt32();
    texture->Width = reader->ReadUInt32();
    texture->Height = reader->ReadUInt32();
    texture->Flags = reader->ReadUInt32();
    texture->HByteScale = reader->ReadFloat();
    texture->VPixelScale = reader->ReadFloat();
    texture->ImageDataSize = reader->ReadUInt32();
    texture->mImageBuffer = file->Buffer;
    const auto imageStart = reader->GetBaseAddress();
    texture->ImageData = reinterpret_cast<uint8_t*>(file->Buffer->data() + imageStart);
    const size_t rgbaSize = size_t{texture->Width} * texture->Height * 4;
    if (initData->IsCustom && texture->Type == TextureType::RGBA32bpp &&
        (texture->Flags & TEX_FLAG_LOAD_AS_IMG) != 0 && IsPlayerEyeTexture(initData->Path) &&
        texture->ImageDataSize == rgbaSize && imageStart <= file->Buffer->size() &&
        rgbaSize <= file->Buffer->size() - imageStart) {
        const std::span<const uint8_t> rgba(texture->ImageData, rgbaSize);
        texture->HasShadowIrisAlpha = HasSparseIrisAlpha(rgba);
        if (!initData->Path.starts_with("shadow_eyes/")) {
            texture->ShadowEyeApertureResource = ShadowEyeAperturePath(rgba);
        }
    }

    return texture;
}
} // namespace Fast

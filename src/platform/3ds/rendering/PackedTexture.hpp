#pragma once
#include <citro2d.h>
#include "platform/3ds/system/AssetRoot.hpp"
#include "platform/3ds/rendering/TextureFormat.hpp"
#include <utility>

namespace CtrAssets
{
struct PackedTexture
{
    C3D_Tex gpu{};
    Tex3DS_SubTexture sub{};
    bool ready = false;
    PackedTexture() = default;
    PackedTexture(const PackedTexture &) = delete;
    PackedTexture &operator=(const PackedTexture &) = delete;
    PackedTexture(PackedTexture &&other) noexcept { *this = std::move(other); }
    PackedTexture &operator=(PackedTexture &&other) noexcept
    {
        if (this != &other)
        {
            Clear();
            gpu = CtrTexture::Take(other.gpu);
            sub = std::exchange(other.sub, {});
            ready = std::exchange(other.ready, false);
        }
        return *this;
    }
    ~PackedTexture() { Clear(); }
    void Clear()
    {
        if (!ready)
            return;
        CtrTexture::Retire(gpu);
        gpu = {};
        sub = {};
        ready = false;
    }
    bool Load(const char *path)
    {
        Clear();
        u32 width = 0, height = 0;
        ready = CtrTexture::Load(path, gpu, width, height);
        if (ready)
            sub = {u16(width), u16(height), 0, 1, float(width) / gpu.width, 1 - float(height) / gpu.height};
        return ready;
    }
};
} // namespace CtrAssets

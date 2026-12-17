#include "platform/3ds/menu/RecordHeadings.hpp"
#include "platform/3ds/rendering/PackedTexture.hpp"
#include "platform/3ds/system/ContentAssets.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/menu/MenuCaption.hpp"
#include "../../../../assets/record_headings.hpp"
#include <algorithm>
#include <cmath>
namespace
{
CtrAssets::PackedTexture atlas;
bool english = false;
} // namespace
void CtrRecordHeadings::Release()
{
    atlas.Clear();
}
bool CtrRecordHeadings::Prepare()
{
    if (!atlas.ready || english != CtrSettings::English())
    {
        Release();
        english = CtrSettings::English();
        if (!atlas.Load(CtrContent::Path("ui", "record-headings.bin").c_str()))
            return false;
    }
    return true;
}
void CtrRecordHeadings::Draw(Id id, float x, float y, unsigned color, float maxWidth, bool centered)
{
    if (!atlas.ready)
        return;
    const auto &label = CtrRecordHeadingAssets::labels[static_cast<unsigned>(id)];
    const int width = english ? label.en : label.jp;
    const float scale = std::min(1.f, maxWidth * label.divisor / width) / label.divisor, w = atlas.gpu.width,
                h = atlas.gpu.height;
    Tex3DS_SubTexture sub{u16(width),      u16(label.h),          label.x / w,
                          1 - label.y / h, (label.x + width) / w, 1 - (label.y + label.h) / h};
    const float left = centered ? x - width * scale / 2 : x;
    CtrNative::DrawImage({&atlas.gpu, &sub}, std::round(left), std::round(y), color, scale, scale);
}
float CtrRecordHeadings::TextWidth(Id id)
{
    const auto &label = CtrRecordHeadingAssets::labels[static_cast<unsigned>(id)];
    return float(english ? label.enInkWidth : label.jpInkWidth) / label.divisor;
}
float CtrRecordHeadings::TextHeight(Id id)
{
    const auto &label = CtrRecordHeadingAssets::labels[static_cast<unsigned>(id)];
    return float(english ? label.enInkHeight : label.jpInkHeight) / label.divisor;
}
float CtrRecordHeadings::CellWidth(Id id)
{
    const auto &label = CtrRecordHeadingAssets::labels[static_cast<unsigned>(id)];
    return float(english ? label.en : label.jp) / label.divisor;
}
float CtrRecordHeadings::TextAdvance(Id id)
{
    const auto &label = CtrRecordHeadingAssets::labels[static_cast<unsigned>(id)];
    return float(english ? label.enAdvance : label.jpAdvance) / (64 * label.divisor);
}
void CtrRecordHeadings::DrawCaption(Id id, float x, float y, bool active, float opacity)
{
    if (!atlas.ready)
        return;
    const auto &label = CtrRecordHeadingAssets::labels[static_cast<unsigned>(id)];
    const int width = english ? label.en : label.jp;
    const float w = atlas.gpu.width, h = atlas.gpu.height;
    Tex3DS_SubTexture sub{u16(width),      u16(label.h),          label.x / w,
                          1 - label.y / h, (label.x + width) / w, 1 - (label.y + label.h) / h};
    const float inkCenterY = english ? label.enTop + label.enInkHeight / 2.f : label.jpTop + label.jpInkHeight / 2.f;
    CtrMenuCaption::Draw({&atlas.gpu, &sub}, x, y, inkCenterY, active, unsigned(255 * opacity));
}
void CtrRecordHeadings::DrawCaptionAtInk(Id id, float x, float y, bool active, float opacity)
{
    const unsigned tint = active ? CtrMenuCaption::Active : CtrMenuCaption::Idle;
    DrawText(id, x, y, TouhouCtr::Rgba(tint >> 16, tint >> 8, tint, unsigned(255 * opacity)));
}
void CtrRecordHeadings::DrawText(Id id, float x, float y, unsigned color, bool centered)
{
    if (!atlas.ready)
        return;
    const auto &label = CtrRecordHeadingAssets::labels[static_cast<unsigned>(id)];
    const int width = english ? label.en : label.jp;
    const int left = english ? label.enLeft : label.jpLeft, top = english ? label.enTop : label.jpTop;
    const float scale = 1.f / label.divisor;
    const float inkWidth = english ? label.enInkWidth : label.jpInkWidth;
    const float w = atlas.gpu.width, h = atlas.gpu.height;
    Tex3DS_SubTexture sub{u16(width),      u16(label.h),          label.x / w,
                          1 - label.y / h, (label.x + width) / w, 1 - (label.y + label.h) / h};
    CtrNative::DrawImage({&atlas.gpu, &sub}, std::round(x - (left + (centered ? inkWidth / 2 : 0)) * scale),
                         std::round(y - top * scale), color, scale, scale);
}

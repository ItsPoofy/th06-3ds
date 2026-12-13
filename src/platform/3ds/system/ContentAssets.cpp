#include "platform/3ds/system/ContentAssets.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "../../../../assets/english_text.hpp"
#include <cstdio>
#include <cstring>
#include <string_view>
#include <unordered_map>
namespace
{
bool Exists(const std::string &path)
{
    FILE *file = fopen(path.c_str(), "rb");
    if (!file)
        return false;
    fclose(file);
    return true;
}
} // namespace
namespace
{
enum class Category
{
    Fixed,
    Reimu,
    Marisa,
    Material,
    Game,
    Ui,
    Other
};
// The PC frame and HUD sheets. The port layouts keep their fitted originals under the retexture;
// OG mode keeps the pack's frame art with its localized labels.
bool PcFrameSheet(std::string_view name)
{
    return name == "front.anm.bin" || name == "ascii.anm.bin" || name == "asciis.anm.bin";
}
Category Classify(std::string_view directory, std::string_view name)
{
    if (name.ends_with(".jpg.bin") || name.ends_with(".bmp.bin"))
        return Category::Fixed;
    if (directory == "data" && name.ends_with(".anm"))
        return Category::Fixed;
    const bool game = directory == "textures" || directory == "data";
    if (game && (name.starts_with("player00.") || name.starts_with("face00")))
        return Category::Reimu;
    if (game && (name.starts_with("player01.") || name.starts_with("face01")))
        return Category::Marisa;
    // Frame materials follow the graphic set.
    if (directory == "ui" && (name == "gameplay-material.bin" || name == "original-bars.bin"))
        return Category::Material;
    if (game)
        return Category::Game;
    return directory == "ui" ? Category::Ui : Category::Other;
}
} // namespace
std::string CtrContent::Path(const char *directory, const char *name)
{
    const std::string base = std::string(TH06_ASSET_ROOT) + directory + "/" + name;
    const auto candidate = [&](const char *variant) {
        return std::string(TH06_ASSET_ROOT "variants/") + variant + "/" + directory + "/" + name;
    };
    const auto category = Classify(directory, name);
    switch (category)
    {
    case Category::Fixed:
    case Category::Other:
        return base;
    case Category::Reimu:
    case Category::Marisa: {
        const bool reimu = category == Category::Reimu;
        const char *variant = reimu ? (CtrSettings::NewSprites() ? "reimu-new" : "reimu-old")
                                    : (CtrSettings::NewSprites() ? "marisa-new" : "marisa-old");
        const auto path = candidate(variant);
        return Exists(path) ? path : base;
    }
    case Category::Material:
        if (CtrSettings::Retexture())
        {
            const auto path = candidate("retexture");
            if (Exists(path))
                return path;
        }
        break;
    case Category::Game:
        if (CtrSettings::Retexture())
        {
            const bool packSheet =
                CtrLayout::Original() && directory == std::string_view("textures") && PcFrameSheet(name);
            if (packSheet && CtrSettings::English())
            {
                const auto localizedFrame = candidate("retexture-pc-en");
                if (Exists(localizedFrame))
                    return localizedFrame;
                // Packs converted before localized PC sheets were added still use English labels.
                const auto translated = candidate("en");
                if (Exists(translated))
                    return translated;
            }
            const auto localized = candidate(CtrSettings::English() ? "retexture-en" : "retexture-jp");
            if (!packSheet && Exists(localized))
                return localized;
            const auto path = candidate("retexture");
            if (Exists(path))
                return path;
        }
        break;
    case Category::Ui:
        break;
    }
    if (CtrSettings::English())
    {
        const auto path = candidate("en");
        if (Exists(path))
            return path;
    }
    return base;
}
std::string CtrContent::Translate(const char *text)
{
    if (!CtrSettings::English())
        return text;
    static const auto translations = [] {
        std::unordered_map<std::string_view, const char *> result;
        for (const auto &entry : CtrEnglishText::entries)
            result.emplace(entry.jp, entry.en);
        return result;
    }();
    const auto found = translations.find(text);
    if (found != translations.end())
        return found->second;
    // Music titles prepend a note after formatting their Japanese name.
    if (!strncmp(text, "♪", 3))
    {
        const auto song = translations.find(text + 3);
        if (song != translations.end())
        {
            return std::string("♪") + song->second;
        }
    }
    return text;
}

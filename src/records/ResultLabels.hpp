#pragma once
#include "core/inttypes.hpp"
#include "core/i18n.hpp"
namespace ResultText
{
inline constexpr f32 DifficultyWeights[5] = {-30.0f, -10.0f, 20.0f, 30.0f, 30.0f};

// Keep the name-entry alphabet in single-byte SJIS.
inline constexpr const char *const NameEntryAlphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ.,:;\xA5@abcdefghijklmnopqrstuvwxyz+-/*=%0123456789(){}[]<>#!?'\"$      --";

inline constexpr const char *const CharacterNames[6] = {TH_HAKUREI_REIMU_SPIRIT,  TH_HAKUREI_REIMU_DREAM,
                                                        TH_KIRISAME_MARISA_DEVIL, TH_KIRISAME_MARISA_LOVE,
                                                        TH_SATSUKI_RIN_FLOWER,    TH_SATSUKI_RIN_WIND};

inline constexpr f32 SpellcardWeights[5] = {1.0f, 1.5f, 1.5f, 2.0f, 2.5f};

inline constexpr const char *const DifficultyNames[5] = {"     Easy", "   Normal", "     Hard", "  Lunatic",
                                                         "    Extra"};

inline constexpr const char *const ReplayCharacters[4] = {"ReimuA ", "ReimuB ", "MarisaA", "MarisaB"};

}

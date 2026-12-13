#pragma once
namespace CtrMenuSlots
{
inline constexpr int SharedBegin = 27, SharedEnd = 34;
inline constexpr int SelectionBegin = 80, SelectionEnd = 96, ReplayBegin = 96;
inline constexpr int ReplayHeader = 97, ReplayRowBase = 99;
inline constexpr int DifficultyBase = 81, CharacterBase = 86, WeaponBase = 92;
inline constexpr int CharacterCount = 4, WeaponCount = 2;
inline constexpr int CharacterSelectInterrupt = 9, CharacterDeselectInterrupt = 10;
inline constexpr int Character(int character, int variant = 0)
{
    return CharacterBase + character * 2 + variant;
}
inline constexpr int Weapon(int character, int shot = 0)
{
    return WeaponBase + character * 2 + shot;
}
} // namespace CtrMenuSlots

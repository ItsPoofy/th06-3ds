#include "Th06Selection.hpp"
#include "gameplay/GameManager.hpp"
namespace Practice::Th06
{
std::vector<int> AvailableStages()
{
    std::vector<int> result;
    if (Current().difficulty == EXTRA)
        return StageAvailable(7) ? std::vector<int>{7} : std::vector<int>{};
    for (int stage = 1; stage <= 6; stage++)
        if (StageAvailable(stage))
            result.push_back(stage);
    return result;
}
bool TargetAvailable(Target target)
{
    if (target < Target::Midboss || target > Target::Spell)
        return true;
    auto selection = Current();
    selection.target = target;
    return !Select(Entries(), selection).empty();
}
bool Startable()
{
    if (!StageAvailable(Current().stage))
        return false;
    const auto target = Current().target;
    if (target < Target::Midboss || target > Target::Spell)
        return true;
    const auto *entry = Selected();
    return entry && Encountered(*entry);
}
void ConfigureSelection(int difficulty, int shot)
{
    auto &selection = Current();
    selection.shot = shot;
    selection.difficulty = difficulty;
    if (difficulty == EXTRA)
        selection.stage = 7;
    else if (selection.stage == 7 || !StageAvailable(selection.stage))
    {
        const auto stages = AvailableStages();
        selection.stage = stages.empty() ? 1 : stages.front();
    }
    if (!TargetAvailable(selection.target))
        selection.target = Target::Beginning;
    Normalize();
}
} // namespace Practice::Th06

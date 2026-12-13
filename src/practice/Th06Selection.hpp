#pragma once
#include "Th06.hpp"
namespace Practice::Th06
{
std::vector<int> AvailableStages();
bool TargetAvailable(Target target);
bool Startable();
void ConfigureSelection(int difficulty, int shot);
} // namespace Practice::Th06

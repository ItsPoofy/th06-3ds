#pragma once
#include <span>

struct Stage;
namespace CtrStageDepth
{
struct LayerInstance
{
    unsigned index;
    float depthBias;
    mutable unsigned rejectPlane = 0;
};

void Prepare(const Stage &stage);
std::span<const LayerInstance> Instances(unsigned layer);
void Clear();
}

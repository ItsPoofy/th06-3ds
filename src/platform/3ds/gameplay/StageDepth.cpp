#include "platform/3ds/gameplay/StageDepth.hpp"
#include "gameplay/Stage.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
namespace
{
std::array<std::vector<CtrStageDepth::LayerInstance>, 4> layers;
struct Plane
{
    struct Rect
    {
        float left, top, right, bottom;
    };
    float x, y, z;
    int layer;
    bool flat;
    std::vector<Rect> quads;
};
bool Overlaps(const Plane &a, const Plane &b)
{
    constexpr float epsilon = 1.e-4f;
    for (const auto &p : a.quads)
        for (const auto &q : b.quads)
            if (p.left + a.x < q.right + b.x - epsilon && q.left + b.x < p.right + a.x - epsilon &&
                p.top + a.y < q.bottom + b.y - epsilon && q.top + b.y < p.bottom + a.y - epsilon)
                return true;
    return false;
}
}
void CtrStageDepth::Prepare(const Stage &stage)
{
    Clear();
    std::vector<unsigned> ranks;
    std::vector<Plane> planes;
    for (auto *instance = stage.objectInstances; instance->id >= 0; ++instance)
    {
        const auto &object = *stage.objects[instance->id];
        Plane plane{instance->position.x,
                    instance->position.y,
                    object.firstQuad.position.z + instance->position.z,
                    object.zLevel,
                    true,
                    {}};
        for (auto *quad = &object.firstQuad; quad->type >= 0;
             quad = reinterpret_cast<const RawStageQuadBasic *>(reinterpret_cast<const char *>(quad) + quad->byteSize))
        {
            const auto &vm = stage.quadVms[quad->vmIdx];
            if (quad->type != 0 || vm.rotation.x != 0 || vm.rotation.y != 0 || vm.angleVel.x != 0 ||
                vm.angleVel.y != 0 || vm.angleVel.z != 0 || quad->position.z + instance->position.z != plane.z)
            {
                plane.flat = false;
                break;
            }
            if (!vm.sprite)
            {
                plane.flat = false;
                break;
            }
            const float width = std::abs(quad->size.x ? quad->size.x : vm.sprite->widthPx * vm.scaleX);
            const float height = std::abs(quad->size.y ? quad->size.y : vm.sprite->heightPx * vm.scaleY);
            const float cx = quad->position.x + ((vm.flags.anchor & AnmVmAnchor_Left) ? width * .5f : 0);
            const float cy = quad->position.y + ((vm.flags.anchor & AnmVmAnchor_Top) ? height * .5f : 0);
            const float c = std::abs(std::cos(vm.rotation.z)), s = std::abs(std::sin(vm.rotation.z));
            const float dx = (width * c + height * s) * .5f, dy = (height * c + width * s) * .5f;
            plane.quads.push_back({cx - dx, cy - dy, cx + dx, cy + dy});
        }
        unsigned rank = 0;
        if (plane.flat)
        {
            for (unsigned i = 0; i < planes.size(); ++i)
            {
                const auto &previous = planes[i];
                if (previous.flat && previous.layer == plane.layer && previous.z == plane.z &&
                    Overlaps(plane, previous))
                    rank = std::max(rank, ranks[i] + 1);
            }
        }
        // Keep file order within each layer. Bias post-projection depth by
        // 64 depth24 steps per rank without moving the plane in screen XY.
        const unsigned layer = object.zLevel;
        if (layer < layers.size())
            layers[layer].push_back({unsigned(instance - stage.objectInstances), -float(rank) * (1.f / 262144)});
        ranks.push_back(rank);
        planes.push_back(plane);
    }
}
std::span<const CtrStageDepth::LayerInstance> CtrStageDepth::Instances(unsigned layer)
{
    if (layer >= layers.size())
        return {};
    return layers[layer];
}
void CtrStageDepth::Clear()
{
    for (auto &layer : layers)
        layer.clear();
}

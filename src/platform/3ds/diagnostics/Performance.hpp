#pragma once
#include <3ds/types.h>
namespace CtrPerformance
{
enum class Metric
{
    Frame,
    Interval,
    Update,
    Draw,
    Present,
    Compose,
    GpuWait,
    Readback,
    Audio,
    Count
};
enum class Phase
{
    Update,
    Draw
};
enum class Counter
{
    DrawCalls,
    Vertices,
    TextureBinds,
    SubmittedFrames,
    UpdateSteps,
    Count
};
bool Enabled();
bool Failed();
bool SetEnabled(bool enabled);
void Shutdown();
bool BeginGpuFrame(u8 flags);
void Count(Counter counter, unsigned amount = 1);
class Scope
{
  public:
    explicit Scope(Metric metric);
    ~Scope();
    Scope(const Scope &) = delete;
    Scope &operator=(const Scope &) = delete;

  private:
    Metric metric;
    u64 started;
};
class CallbackScope
{
  public:
    CallbackScope(Phase phase, int priority);
    ~CallbackScope();
    CallbackScope(const CallbackScope &) = delete;
    CallbackScope &operator=(const CallbackScope &) = delete;

  private:
    Phase phase;
    int priority;
    u64 started;
};
}

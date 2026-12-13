#include "platform/3ds/diagnostics/LogWriter.hpp"
#include <3ds.h>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

namespace
{
constexpr size_t Capacity = 16384;
constexpr char Path[] = "sdmc:/3ds/th06/performance.log";
constexpr char PreviousPath[] = "sdmc:/3ds/th06/performance.previous.log";
char pending[Capacity], draining[Capacity];
size_t pendingSize = 0;
LightLock lock;
LightEvent wake;
Thread worker = nullptr;
std::atomic_bool enabled{false}, stopping{false}, failed{false};
std::atomic_uint dropped{0};

void Fail(const char *operation)
{
    failed = true;
    enabled = false;
    char message[160];
    const int length =
        std::snprintf(message, sizeof(message), "Performance log: %s failed (errno %d)", operation, errno);
    svcOutputDebugString(message, std::min(size_t(std::max(0, length)), sizeof(message) - 1));
}
bool PreservePrevious()
{
    struct stat status{};
    if (stat(Path, &status) != 0)
        return errno == ENOENT;
    if (std::remove(PreviousPath) != 0 && errno != ENOENT)
        return false;
    return std::rename(Path, PreviousPath) == 0;
}
void Run(void *)
{
    FILE *output = nullptr;
    bool created = false;
    for (;;)
    {
        LightEvent_Wait(&wake);
        LightLock_Lock(&lock);
        const size_t length = pendingSize;
        std::memcpy(draining, pending, length);
        pendingSize = 0;
        LightLock_Unlock(&lock);
        if (!failed && (enabled || length))
        {
            if (!created)
            {
                if (!PreservePrevious())
                    Fail("preserve previous log");
                else
                    created = true;
            }
            if (!failed && !output)
            {
                output = fopen(Path, "ab");
                if (!output)
                    Fail("open");
            }
            if (!failed && length && fwrite(draining, 1, length, output) != length)
                Fail("write");
            if (!failed && output && fflush(output) != 0)
                Fail("flush");
        }
        if ((!enabled || failed || stopping) && output)
        {
            if (fclose(output) != 0)
                Fail("close");
            output = nullptr;
        }
        if (stopping)
        {
            LightLock_Lock(&lock);
            const bool drained = pendingSize == 0;
            LightLock_Unlock(&lock);
            if (drained)
                break;
            LightEvent_Signal(&wake);
        }
    }
}
}
bool CtrLogWriter::SetEnabled(bool value)
{
    if (value && !worker)
    {
        stopping = false;
        LightLock_Init(&lock);
        LightEvent_Init(&wake, RESET_ONESHOT);
        s32 priority = 0x30;
        svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
        worker = threadCreate(Run, nullptr, 32768, std::min(int(priority) + 1, 0x3f), -2, false);
        if (!worker)
        {
            failed = true;
            return false;
        }
    }
    failed = false;
    enabled = value;
    if (worker)
        LightEvent_Signal(&wake);
    return true;
}
bool CtrLogWriter::Accepting()
{
    return enabled.load(std::memory_order_relaxed) && !failed.load(std::memory_order_relaxed);
}
bool CtrLogWriter::Failed()
{
    return failed.load(std::memory_order_relaxed);
}
unsigned CtrLogWriter::Dropped()
{
    return dropped.load(std::memory_order_relaxed);
}
void CtrLogWriter::Write(const char *text, size_t length)
{
    if (!Accepting())
        return;
    if (LightLock_TryLock(&lock) != 0)
    {
        dropped++;
        return;
    }
    if (length <= Capacity - pendingSize)
    {
        std::memcpy(pending + pendingSize, text, length);
        pendingSize += length;
    }
    else
        dropped++;
    LightLock_Unlock(&lock);
    LightEvent_Signal(&wake);
}
void CtrLogWriter::Shutdown()
{
    if (!worker)
        return;
    enabled = false;
    stopping = true;
    LightEvent_Signal(&wake);
    threadJoin(worker, U64_MAX);
    threadFree(worker);
    worker = nullptr;
}

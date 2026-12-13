#pragma once

#include "core/ZunResult.hpp"
#include "core/inttypes.hpp"
#include <cstdio>

namespace FileSystem
{
// Wrapper to open a UTF-8 path string on systems that might not have first-class UTF-8 support (WINDOWS!!!)
// This should probably be moved to proper filesystem abstraction interface if / when
//   std::filesystem needs to be replaced for portability to systems that might not have
//   proper C++ standard library support
FILE *FopenUTF8(const char *filepath, const char *mode);
void CreateDir(const char *path);
// The caller releases data with free(). Size belongs to this allocation.
struct FileData
{
    u8 *data = nullptr;
    u32 size = 0;
};
FileData ReadFile(const char *filepath, int isExternalResource);
int WriteDataToFile(const char *path, const void *data, std::size_t size);
} // namespace FileSystem

#pragma once
#include <string>
#include "platform/3ds/system/AssetRoot.hpp"
namespace CtrContent
{
std::string Path(const char *directory, const char *name);
std::string Translate(const char *utf8);
} // namespace CtrContent

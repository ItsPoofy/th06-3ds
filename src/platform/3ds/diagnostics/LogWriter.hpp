#pragma once
#include <cstddef>
namespace CtrLogWriter
{
bool SetEnabled(bool enabled);
bool Failed();
bool Accepting();
void Write(const char *text, size_t length);
unsigned Dropped();
void Shutdown();
}

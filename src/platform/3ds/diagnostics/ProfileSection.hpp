#pragma once
// Times a performance.log section from here to TH06_PROFILE_STOP(name) or the
// end of the block. Shared gameplay code uses this; it compiles to nothing
// outside the 3DS build.
#ifdef __3DS__
#include "platform/3ds/diagnostics/Diagnostics.hpp"
#define TH06_PROFILE_SECTION(name, id) TouhouCtr::Profiler::SectionScope name(CtrDiagnostics::Section::id)
#define TH06_PROFILE_STOP(name) name.Stop()
#else
#define TH06_PROFILE_SECTION(name, id)
#define TH06_PROFILE_STOP(name)
#endif

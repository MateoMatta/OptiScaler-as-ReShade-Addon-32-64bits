#pragma once

// E1.11c: handle census of the own process for the upscale-create probe (add-on frontend only, opt-in with the probe).
// By object TYPE only (object names are never queried); Thread handles also by the module of their thread's start address; new
// handles, threads and modules since the previous sample are listed. Windows handle tracing is deliberately NOT used: it returned no
// user-mode stacks and it turns an invalid handle use anywhere in the process into a fatal STATUS_INVALID_HANDLE exception.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <cstdint>

namespace AddonHandleCensus
{
using LogFn = void (*)(const char* format, ...);

// Checks that 50 snapshots leave the handle count unchanged and takes the first snapshot.
void Start(LogFn log);

// One snapshot: per-type counts, and what is new or gone since the previous one.
void Sample(unsigned cycle);
} // namespace AddonHandleCensus
#endif

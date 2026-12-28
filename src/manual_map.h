// VANTA manual-map loader skeleton (Phase 2, route C).
//
// Primitive-agnostic PE manual map for a kernel driver image.
// The caller supplies two callbacks so the kernel-allocation primitive
// (vulnerable-driver alloc vs syscall-stub) stays an open choice:
//   AllocFn   - allocate kernel memory, returns kernel VA (0 = fail)
//   ResolveFn - resolve a kernel import symbol (name -> kernel VA, 0 = fail)
//
// Standalone-compilable (no kernel headers); links into any loader exe.

#pragma once

#include <windows.h>
#include <vector>
#include <string>

typedef void* (*VANTA_AllocFn)(SIZE_T size, void* ctx);
typedef void* (*VANTA_ResolveFn)(const char* name, void* ctx);

struct VANTA_MappedDriver {
    void*   base;    // kernel VA of mapped image
    SIZE_T  size;    // image size in kernel memory
    void*   entry;   // DriverEntry (kernel VA)
};

// Parse + manual-map a PE image into kernel memory via the supplied callbacks.
// Returns false on parse/map failure. On success out->base/size/entry set.
bool VANTA_ManualMapPe(const unsigned char* img, SIZE_T imgSize,
                       VANTA_AllocFn alloc, void* allocCtx,
                       VANTA_ResolveFn resolve, void* resolveCtx,
                       VANTA_MappedDriver* out);

// Helpers exposed for testability.
SIZE_T VANTA_PeImageSize(const unsigned char* img);
bool   VANTA_PeParseOk(const unsigned char* img, SIZE_T imgSize);
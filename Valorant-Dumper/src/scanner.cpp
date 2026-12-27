// Pattern scanner.
// Fixes: void* pointer arithmetic is ill-formed -> cast to unsigned char*;
// return the match location, not the module base; add bounds checks.

#include "vanta.h"

#include <iostream>
#include <string>

// Minimal FindPattern: exact-byte signature search (no wildcards yet).
// Wildcard mask support lands in Phase 1 with real Valorant signatures.
LPVOID FindPattern(LPVOID baseAddress, SIZE_T size, const char* signature) {
    unsigned char* base = reinterpret_cast<unsigned char*>(baseAddress);
    const unsigned char* pattern = reinterpret_cast<const unsigned char*>(signature);

    if (!base || size == 0 || !pattern || pattern[0] == 0) return nullptr;

    for (SIZE_T i = 0; i < size; i++) {
        bool match = true;
        for (SIZE_T j = 0; pattern[j] != 0; j++) {
            if (i + j >= size || base[i + j] != pattern[j]) {
                match = false;
                break;
            }
        }
        if (match) {
            std::cout << "[V] Pattern found at offset " << i << std::endl;
            return reinterpret_cast<LPVOID>(base + i);
        }
    }

    std::cout << "[V] Pattern not found" << std::endl;
    return nullptr;
}

// Stub for reading function addresses
LPVOID GetFunctionAddress(LPVOID base, const char* sig) {
    return FindPattern(base, 0x100000, sig);
}
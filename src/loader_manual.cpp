// VANTA manual-map loader (route C) — user-mode demo map.
//
// Increment 1: exercise the manual-map plumbing (parse, relocate, import
// resolve, entry extraction) in user mode with stub callbacks. Kernel
// primitives (syscall-stub alloc + kernel import resolver + entry call)
// land in the next increment.
//
// Usage: VantaLoader.exe [path-to-sys]   (default build\vanta.sys)

#include "manual_map.h"

#include <iostream>
#include <vector>
#include <fstream>
#include <string>

// Stub allocator: user VA (demo only). Kernel primitive replaces this later.
static void* DemoAlloc(SIZE_T size, void*) {
    return VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}

// Stub resolver: resolve "<module>!<func>" against the current process.
// Returns a placeholder for unmapped symbols so the map completes in demo.
static void* DemoResolve(const char* name, void*) {
    std::string s(name);
    auto pos = s.find('!');
    std::string fn = (pos == std::string::npos) ? s : s.substr(pos + 1);
    if (!fn.empty() && fn[0] == '#') return reinterpret_cast<void*>(0x1); // ordinal
    void* p = reinterpret_cast<void*>(
        GetProcAddress(GetModuleHandleA(nullptr), fn.c_str()));
    return p ? p : reinterpret_cast<void*>(0x1);
}

int main(int argc, char** argv) {
    std::string path = (argc > 1) ? argv[1] : "build\\vanta.sys";

    std::ifstream f(path, std::ios::binary);
    if (!f) { std::cerr << "[map] open fail: " << path << "\n"; return 1; }
    std::vector<unsigned char> img((std::istreambuf_iterator<char>(f)),
                                    std::istreambuf_iterator<char>());
    f.close();
    std::cout << "[map] read " << img.size() << " bytes from " << path << "\n";

    VANTA_MappedDriver md{};
    if (!VANTA_ManualMapPe(img.data(), img.size(),
                           DemoAlloc, nullptr, DemoResolve, nullptr, &md)) {
        std::cerr << "[map] manual map failed\n";
        return 1;
    }

    std::cout << "[map] base   " << md.base << "\n";
    std::cout << "[map] size   " << md.size << "\n";
    std::cout << "[map] entry  " << md.entry << "\n";
    std::cout << "[map] demo map OK (entry not called in demo)\n";
    return 0;
}
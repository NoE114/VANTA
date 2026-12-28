// VANTA manual-map loader (route C) — increment 2.
//
// Adds kernel-side primitives on top of the increment-1 plumbing:
//   - kernel module enumeration via NtQuerySystemInformation(SystemModuleInformation=11)
//   - kernel read primitive: ReadProcessMemory on our own process handle
//     (system VA is present in every process's address space on x64)
//   - kernel import resolver: parse ntoskrnl/wdm/hal export directories
//     through the kernel-read primitive and resolve "<module>!<func>"
// Allocation stays user-VA (VirtualAlloc) for this increment; kernel-VA
// allocation is increment 3.
//
// Usage: VantaLoader.exe [path-to-sys]   (default build\vanta.sys)

#include "manual_map.h"

#include <iostream>
#include <vector>
#include <fstream>
#include <string>
#include <map>
#include <cstring>

#pragma comment(lib, "ntdll.lib")
extern "C" long NtQuerySystemInformation(long infoClass, void* info,
                                         long len, long* retLen);

// x64 SYSTEM_MODULE: Reserved1(0) Reserved2(4) Reserved3(8)
// ImageBaseAddress(0x10) ImageSize(0x18) Flags(0x1C) Id(0x20) Rank(0x22)
// w018(0x24) NameOffset(0x26) Name[256](0x28)  => stride 0x128
static const unsigned long long KMOD_STRIDE = 0x128;
static const unsigned long long KMOD_BASE_OFF = 0x10;
static const unsigned long long KMOD_SIZE_OFF = 0x18;
static const unsigned long long KMOD_NAME_OFF = 0x28;

struct KModule {
    std::string name;
    unsigned long long base;
    unsigned long size;
};

static std::vector<KModule> g_kmods;
static std::map<std::string, std::map<std::string, unsigned long long>> g_exports;
static HANDLE g_self = INVALID_HANDLE_VALUE;
static bool g_kernelReadOk = false;

static void* DemoResolve(const char* name, void*);

// Stub allocator (increment 1): user VA, executable (mapped driver code runs
// from here in harness mode). Kernel-VA alloc is increment 4.
static void* DemoAlloc(SIZE_T size, void*) {
    return VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE,
                        PAGE_EXECUTE_READWRITE);
}

// Kernel read: try the System-process handle (pid 4) first; its address space
// includes kernel VA. Fall back to self handle.
static bool KernelRead(unsigned long long addr, void* buf, unsigned long size) {
    static HANDLE g_sys = INVALID_HANDLE_VALUE;
    SIZE_T done = 0;
    if (g_sys == INVALID_HANDLE_VALUE)
        g_sys = OpenProcess(PROCESS_VM_READ, FALSE, 4);
    if (g_sys != INVALID_HANDLE_VALUE) {
        if (ReadProcessMemory(g_sys, reinterpret_cast<LPCVOID>(addr), buf, size, &done)
            && done == size) return true;
    }
    done = 0;
    return ReadProcessMemory(g_self, reinterpret_cast<LPCVOID>(addr), buf, size, &done)
        && done == size;
}

static void PopulateKernelModules() {
    long retLen = 0;
    long r1 = NtQuerySystemInformation(11, nullptr, 0, &retLen);
    std::cout << "[map] qsi1 rc=0x" << std::hex << r1 << std::dec
              << " retLen=" << retLen << "\n";
    if (retLen <= 0) return;
    std::vector<unsigned char> buf(retLen);
    long r2 = NtQuerySystemInformation(11, buf.data(), retLen, &retLen);
    std::cout << "[map] qsi2 rc=0x" << std::hex << r2 << std::dec
              << " retLen=" << retLen << "\n";
    if (r2 != 0) return;
    unsigned long count = *reinterpret_cast<unsigned long*>(buf.data());
    std::cout << "[map] qsi count=" << count << "\n";
    unsigned char* p = buf.data() + 4;
    for (unsigned long i = 0; i < count; i++) {
        KModule m;
        m.base = *reinterpret_cast<unsigned long long*>(p + KMOD_BASE_OFF);
        m.size = *reinterpret_cast<unsigned long*>(p + KMOD_SIZE_OFF);
        m.name = reinterpret_cast<char*>(p + KMOD_NAME_OFF);
        g_kmods.push_back(m);
        p += KMOD_STRIDE;
    }
}

// Parse a kernel module's export directory from its ON-DISK PE file
// (no kernel-read needed); addresses = enumerated base + export RVA.
static void ParseKernelExports(const KModule& m) {
    auto& map = g_exports[m.name];
    if (!map.empty()) return;

    // Derive an on-disk path from the module's full path name.
    std::string full = m.name;
    auto slash = full.find_last_of("\\");
    std::string baseName = (slash == std::string::npos) ? full : full.substr(slash + 1);
    std::string path = "C:\\Windows\\System32\\" + baseName;

    std::ifstream f(path, std::ios::binary);
    if (!f) return;
    IMAGE_DOS_HEADER dos;
    f.read(reinterpret_cast<char*>(&dos), sizeof(dos));
    if (f.gcount() != sizeof(dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) return;
    f.seekg(dos.e_lfanew);
    IMAGE_NT_HEADERS64 nt;
    f.read(reinterpret_cast<char*>(&nt), sizeof(nt));
    if (f.gcount() != sizeof(nt) || nt.Signature != IMAGE_NT_SIGNATURE) return;

    const IMAGE_DATA_DIRECTORY& ed =
        nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (ed.VirtualAddress == 0) return;

    f.seekg(ed.VirtualAddress);
    IMAGE_EXPORT_DIRECTORY exp;
    f.read(reinterpret_cast<char*>(&exp), sizeof(exp));
    if (f.gcount() != sizeof(exp)) return;
    if (exp.NumberOfNames == 0 || exp.NumberOfFunctions == 0) return;

    std::vector<unsigned long> namesRva(exp.NumberOfNames);
    f.seekg(ed.VirtualAddress + offsetof(IMAGE_EXPORT_DIRECTORY, AddressOfNames));
    f.read(reinterpret_cast<char*>(namesRva.data()), exp.NumberOfNames * 4);
    std::vector<unsigned short> ordinals(exp.NumberOfNames);
    f.seekg(ed.VirtualAddress + offsetof(IMAGE_EXPORT_DIRECTORY, AddressOfNameOrdinals));
    f.read(reinterpret_cast<char*>(ordinals.data()), exp.NumberOfNames * 2);
    std::vector<unsigned long> funcsRva(exp.NumberOfFunctions);
    f.seekg(ed.VirtualAddress + offsetof(IMAGE_EXPORT_DIRECTORY, AddressOfFunctions));
    f.read(reinterpret_cast<char*>(funcsRva.data()), exp.NumberOfFunctions * 4);

    for (unsigned long i = 0; i < exp.NumberOfNames; i++) {
        f.seekg(ed.VirtualAddress + namesRva[i]);
        char nm[256] = {0};
        f.read(nm, 255);
        if (ordinals[i] >= exp.NumberOfFunctions) continue;
        map[nm] = m.base + funcsRva[ordinals[i]];
    }
}

// Kernel resolver: "<module>!<func>" -> kernel VA.
static void* KernelResolve(const char* composed, void*) {
    std::string s(composed);
    auto pos = s.find('!');
    if (pos == std::string::npos) return nullptr;
    std::string mod = s.substr(0, pos);
    std::string fn = s.substr(pos + 1);
    // lowercase module for match
    for (char& c : mod) c = (char)tolower((unsigned char)c);

    const KModule* target = nullptr;
    for (const auto& m : g_kmods) {
        std::string ln = m.name;
        for (char& c : ln) c = (char)tolower((unsigned char)c);
        if (ln.find(mod) != std::string::npos) { target = &m; break; }
    }
    if (!target) return DemoResolve(composed, nullptr);
    ParseKernelExports(*target);
    auto it = g_exports[target->name].find(fn);
    if (it == g_exports[target->name].end()) return nullptr;
    return reinterpret_cast<void*>(it->second);
}

// Increment-1 stub resolver (fallback).
static void* DemoResolve(const char* name, void*) {
    std::string s(name);
    auto pos = s.find('!');
    std::string fn = (pos == std::string::npos) ? s : s.substr(pos + 1);
    if (!fn.empty() && fn[0] == '#') return reinterpret_cast<void*>(0x1);
    void* p = reinterpret_cast<void*>(
        GetProcAddress(GetModuleHandleA(nullptr), fn.c_str()));
    return p ? p : reinterpret_cast<void*>(0x1);
}

// ---- user-mode kernel API stubs (harness mode) ----
static void* StubIoCreateDevice(void* drv, void* ext, void* name,
        unsigned long type, unsigned long devChar, unsigned long excl, void** devObj) {
    (void)drv; (void)ext; (void)name; (void)type; (void)devChar; (void)excl;
    *devObj = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    std::memset(*devObj, 0, 4096);
    std::cout << "[stub] IoCreateDevice\n";
    return 0;
}
static long StubIoCreateSymbolicLink(void* a, void* b) {
    (void)a; (void)b;
    std::cout << "[stub] IoCreateSymbolicLink\n";
    return 0;
}
static void StubIoDeleteDevice(void* d) { (void)d; std::cout << "[stub] IoDeleteDevice\n"; }
static long StubIoDeleteSymbolicLink(void* a) { (void)a; std::cout << "[stub] IoDeleteSymbolicLink\n"; return 0; }
static void StubIoCompleteRequest(void* irp, char inc) { (void)irp; (void)inc; std::cout << "[stub] IoCompleteRequest\n"; }
static long StubPsLookupProcessByProcessId(unsigned long pid, void** proc) {
    (void)pid;
    *proc = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    std::memset(*proc, 0, 4096);
    std::cout << "[stub] PsLookupProcessByProcessId\n";
    return 0;
}
static void StubKeStackAttachProcess(void* p, void* apc) { (void)p; (void)apc; std::cout << "[stub] KeStackAttachProcess\n"; }
static void StubKeUnstackDetachProcess(void* apc) { (void)apc; std::cout << "[stub] KeUnstackDetachProcess\n"; }
static void StubObDereferenceObject(void* o) { (void)o; std::cout << "[stub] ObDereferenceObject\n"; }

// /GS security-cookie stubs (data + check + SEH handler).
static unsigned long long g_vanta_cookie = 0x1234567890ABCDEF;
static void StubSecurityCheckCookie(unsigned long long c) { (void)c; }
static void StubGsHandlerCheckSeh() { }

// Harness resolver: kernel API names -> user-mode stubs; anything else -> demo.
static void* HarnessResolve(const char* composed, void*) {
    std::string s(composed);
    auto pos = s.find('!');
    std::string fn = (pos == std::string::npos) ? s : s.substr(pos + 1);
    if (fn == "IoCreateDevice") return reinterpret_cast<void*>(StubIoCreateDevice);
    if (fn == "IoCreateSymbolicLink") return reinterpret_cast<void*>(StubIoCreateSymbolicLink);
    if (fn == "IoDeleteDevice") return reinterpret_cast<void*>(StubIoDeleteDevice);
    if (fn == "IoDeleteSymbolicLink") return reinterpret_cast<void*>(StubIoDeleteSymbolicLink);
    if (fn == "IoCompleteRequest") return reinterpret_cast<void*>(StubIoCompleteRequest);
    if (fn == "PsLookupProcessByProcessId") return reinterpret_cast<void*>(StubPsLookupProcessByProcessId);
    if (fn == "KeStackAttachProcess") return reinterpret_cast<void*>(StubKeStackAttachProcess);
    if (fn == "KeUnstackDetachProcess") return reinterpret_cast<void*>(StubKeUnstackDetachProcess);
    if (fn == "ObDereferenceObject") return reinterpret_cast<void*>(StubObDereferenceObject);
    if (fn == "__security_cookie") return reinterpret_cast<void*>(&g_vanta_cookie);
    if (fn == "__security_check_cookie") return reinterpret_cast<void*>(StubSecurityCheckCookie);
    if (fn == "__GSHandlerCheck_SEH") return reinterpret_cast<void*>(StubGsHandlerCheckSeh);
    return DemoResolve(composed, nullptr);
}

// C-only helper so __try is allowed (no C++ objects / unwinding in frame).
static unsigned long long g_faultAddr = 0;
static long HarnessCallEntry(void* entry, void* drvObj, void* regPath) {
    typedef long (*EntryFn)(void*, void*);
    __try {
        return reinterpret_cast<EntryFn>(entry)(drvObj, regPath);
    } __except (
        (g_faultAddr = (unsigned long long)
            GetExceptionInformation()->ExceptionRecord->ExceptionAddress,
         EXCEPTION_EXECUTE_HANDLER)
        ) {
        std::cout << "[map] fault addr 0x" << std::hex << g_faultAddr << std::dec << "\n";
        return static_cast<long>(GetExceptionCode());
    }
}

// C-only helper: call a resolved kernel function under SEH (ring-3 fault safe).
static void* KAllocTry(unsigned long type, unsigned long long size,
                       unsigned long tag, void* fn) {
    typedef void* (*Fn)(unsigned long, unsigned long long, unsigned long);
    __try {
        return reinterpret_cast<Fn>(fn)(type, size, tag);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// C-only helper: PsCreateSystemThread(handle, access, objAttr, process, clientId, start).
static long KThreadTry(void* fn, void* start, void** handle) {
    typedef long (*Fn)(void**, unsigned long, void*, void*, void*, void*);
    __try {
        return reinterpret_cast<Fn>(fn)(handle, 0x001F0FFF, nullptr, nullptr,
                                        nullptr, start);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return static_cast<long>(GetExceptionCode());
    }
}

int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    std::string path = "build\\vanta.sys";
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a.rfind("--", 0) != 0) { path = a; break; }
    }

    g_self = GetCurrentProcess();
    PopulateKernelModules();
    std::cout << "[map] kernel modules enumerated: " << g_kmods.size() << "\n";

    // Probe kernel-read primitive on the first module (expect MZ).
    g_kernelReadOk = false;
    if (!g_kmods.empty()) {
        char mz[2] = {0, 0};
        if (KernelRead(g_kmods[0].base, mz, 2) && mz[0] == 'M' && mz[1] == 'Z')
            g_kernelReadOk = true;
    }
    std::cout << "[map] kernel-read primitive: "
              << (g_kernelReadOk ? "OK (MZ)" : "FAILED") << "\n";

    bool harness = false;
    for (int i = 1; i < argc; i++)
        if (std::string(argv[i]) == "--harness") harness = true;

    VANTA_ResolveFn resolve = harness ? (VANTA_ResolveFn)HarnessResolve
                                      : (VANTA_ResolveFn)KernelResolve;
    std::cout << "[map] resolver: "
              << (harness ? "harness" : "kernel-on-disk") << "\n";

    std::ifstream f(path, std::ios::binary);
    if (!f) { std::cerr << "[map] open fail: " << path << "\n"; return 1; }
    std::vector<unsigned char> img((std::istreambuf_iterator<char>(f)),
                                    std::istreambuf_iterator<char>());
    f.close();
    std::cout << "[map] read " << img.size() << " bytes from " << path << "\n";

    VANTA_MappedDriver md{};
    if (!VANTA_ManualMapPe(img.data(), img.size(),
                           DemoAlloc, nullptr, resolve, nullptr, &md)) {
        std::cerr << "[map] manual map failed\n";
        return 1;
    }

    std::cout << "[map] base   " << md.base << "\n";
    std::cout << "[map] size   " << md.size << "\n";
    std::cout << "[map] entry  " << md.entry << "\n";

    unsigned char first16[16] = {0};
    memcpy(first16, md.entry, 16);
    std::cout << "[map] entry bytes: ";
    for (int i = 0; i < 16; i++)
        std::cout << std::hex << (int)first16[i] << " ";
    std::cout << std::dec << "\n";

    // Increment-5 experiment: free kernel-VA allocation primitive.
    // Resolve ExAllocatePoolWithTag from ntoskrnl and call it from user mode;
    // a kernel-range return proves the allocation primitive is viable.
    typedef void* (*KAllocFn)(unsigned long, unsigned long long, unsigned long);
    void* (*kAlloc)(const char*, void*) = KernelResolve;
    void* (*allocFn)(unsigned long, unsigned long long, unsigned long) =
        reinterpret_cast<void* (*)(unsigned long, unsigned long long, unsigned long)>(
            kAlloc("ntoskrnl!ExAllocatePoolWithTag", nullptr));
    if (allocFn) {
        void* kp = KAllocTry(0 /*NonPagedPool*/, 4096, 0x544E4156 /*'VANT'*/, allocFn);
        std::cout << "[map] ExAllocatePoolWithTag -> 0x" << std::hex << kp << std::dec << "\n";
    } else {
        std::cout << "[map] ExAllocatePoolWithTag unresolved\n";
    }

    // Increment-5 experiment: free kernel-mode entry via PsCreateSystemThread.
    void* (*kRes)(const char*, void*) = KernelResolve;
    void* psth = kRes("ntoskrnl!PsCreateSystemThread", nullptr);
    if (psth) {
        void* h = nullptr;
        long st = KThreadTry(psth, md.entry, &h);
        std::cout << "[map] PsCreateSystemThread -> status 0x" << std::hex << st
                  << " handle 0x" << h << std::dec << "\n";
    } else {
        std::cout << "[map] PsCreateSystemThread unresolved\n";
    }

    if (harness) {
        unsigned char drvObj[512] = {0};
        unsigned char regPath[128] = {0};
        long st = HarnessCallEntry(md.entry, drvObj, regPath);
        std::cout << "[map] DriverEntry returned 0x" << std::hex << st << std::dec << "\n";
        if (st != 0) { std::cerr << "[map] DriverEntry failed\n"; return 1; }
    }

    std::cout << "[map] increment-3 map OK" << (harness ? " (DriverEntry invoked)" : " (entry not called yet)") << "\n";
    return 0;
}
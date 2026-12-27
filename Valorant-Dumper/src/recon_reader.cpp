// VANTA Phase 1 recon reader.
// Attaches to a target process, resolves its main module, and reads memory
// through an abstraction so the read path can swap from user-mode RPM to a
// kernel-driver read (Phase 2) without touching the logic above it.
//
// Usage: VantaRecon.exe [--name <substring>]   (default: VALORANT-Win64-Shipping)

#include "vanta.h"

#include <psapi.h>

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>

// ---------- read abstraction ----------

class IMemoryReader {
public:
    virtual ~IMemoryReader() = default;
    virtual bool Read(unsigned char* out, SIZE_T size, unsigned long long addr) = 0;
    virtual const char* Name() const = 0;
};

// User-mode ReadProcessMemory reader (dev-mode / dummy processes).
class RpmReader : public IMemoryReader {
public:
    explicit RpmReader(HANDLE h) : m_h(h) {}
    const char* Name() const override { return "rpm"; }
    bool Read(unsigned char* out, SIZE_T size, unsigned long long addr) override {
        SIZE_T done = 0;
        return ReadProcessMemory(m_h, reinterpret_cast<LPCVOID>(addr), out, size, &done)
            && done == size;
    }
private:
    HANDLE m_h;
};

// Kernel-driver reader stub (Phase 2). IOCTL contract:
//   IOCTL_VANTA_READ: in { ULONG64 addr; ULONG size; }, out { UCHAR buf[size]; }
// Until the driver exists this falls back to RPM and reports the substitution.
class DriverReader : public IMemoryReader {
public:
    explicit DriverReader(HANDLE h) : m_fallback(h) {}
    const char* Name() const override { return "driver(stub->rpm)"; }
    bool Read(unsigned char* out, SIZE_T size, unsigned long long addr) override {
        return m_fallback.Read(out, size, addr);
    }
private:
    RpmReader m_fallback;
};

static std::string Hex(unsigned long long v) {
    std::ostringstream ss;
    ss << "0x" << std::hex << v;
    return ss.str();
}

template <typename T>
static bool ReadT(IMemoryReader& r, unsigned long long addr, T& out) {
    unsigned char buf[sizeof(T)];
    if (!r.Read(buf, sizeof(T), addr)) return false;
    out = *reinterpret_cast<T*>(buf);
    return true;
}

// ---------- main ----------

int main(int argc, char** argv) {
    std::string target = "VALORANT-Win64-Shipping";
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--name" && i + 1 < argc) target = argv[++i];
    }

    std::ofstream log("logs/recon_reader.log", std::ios::app);
    auto emit = [&](const std::string& s) {
        std::cout << "[recon] " << s << "\n";
        if (log.is_open()) log << s << "\n";
    };

    // Find process by name substring
    DWORD pid = 0;
    HANDLE hProc = nullptr;
    for (DWORD i = 1; i < 65535 && !hProc; i++) {
        HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, i);
        if (!h) continue;
        char buf[MAX_PATH] = {0};
        DWORD len = MAX_PATH;
        if (QueryFullProcessImageNameA(h, 0, buf, &len)) {
            std::string name(buf);
            std::transform(name.begin(), name.end(), name.begin(), ::tolower);
            std::string ltarget = target;
            std::transform(ltarget.begin(), ltarget.end(), ltarget.begin(), ::tolower);
            if (name.find(ltarget) != std::string::npos) {
                pid = i;
                hProc = h;
            }
        }
        if (!hProc) CloseHandle(h);
    }
    if (!hProc) {
        std::cerr << "[recon] target not found: " << target << "\n";
        return 1;
    }
    emit("attached PID " + std::to_string(pid) + " for '" + target + "'");

    // Main module via psapi
    std::vector<HMODULE> mods(1024);
    DWORD needed = 0;
    if (!EnumProcessModulesEx(hProc, mods.data(),
            static_cast<DWORD>(mods.size() * sizeof(HANDLE)), &needed, LIST_MODULES_ALL)) {
        emit("EnumProcessModulesEx failed");
        CloseHandle(hProc);
        return 2;
    }

    MODULEINFO mi = {0};
    if (!GetModuleInformation(hProc, mods[0], &mi, sizeof(mi))) {
        emit("GetModuleInformation failed");
        CloseHandle(hProc);
        return 2;
    }
    unsigned long long base = reinterpret_cast<unsigned long long>(mi.lpBaseOfDll);
    emit("module base " + Hex(base) + " size " + std::to_string(mi.SizeOfImage));

    char modPath[MAX_PATH] = {0};
    GetModuleFileNameExA(hProc, mods[0], modPath, MAX_PATH);
    emit("module path " + std::string(modPath));

    // Reader selection (swap point for Phase 2 driver)
    DriverReader reader(hProc);
    emit("reader: " + std::string(reader.Name()));

    // PE sanity: MZ at base, then DOS/NT headers
    unsigned char mz[2] = {0, 0};
    if (!reader.Read(mz, 2, base) || mz[0] != 'M' || mz[1] != 'Z') {
        emit("PE check FAILED at base");
        CloseHandle(hProc);
        return 3;
    }
    emit("PE header OK (MZ)");

    IMAGE_DOS_HEADER dos = {0};
    if (!ReadT(reader, base, dos)) { emit("DOS header read failed"); CloseHandle(hProc); return 3; }

    IMAGE_NT_HEADERS64 nt = {0};
    if (!ReadT(reader, base + dos.e_lfanew, nt)) { emit("NT header read failed"); CloseHandle(hProc); return 3; }

    emit("NT signature " + Hex(nt.Signature)
        + " machine " + Hex(nt.FileHeader.Machine)
        + " sections " + std::to_string(nt.FileHeader.NumberOfSections));

    CloseHandle(hProc);
    emit("done");
    return 0;
}
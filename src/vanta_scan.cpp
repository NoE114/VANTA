// VANTA loader + live memory scanner (Phase 2).
//
// Loads the test-signed VantaMem driver via service control, then scans the
// target process memory for anchor strings through IOCTL_VANTA_READ.
// Anchor strategy: shipping binary lacks static UE4 class strings (logged in
// recon ledger), so anchors come from the live cooked name table in memory.
//
// Usage: VantaScan.exe [--name <substr>] [--base <hex>] [--size <bytes>] [--sys <path>]

#include "vanta.h"

#include "../driver/vanta_ioctl.h"

#include <winsvc.h>
#include <psapi.h>

#include <algorithm>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <fstream>

#define VANTA_SERVICE_NAME L"VantaMem"
#define VANTA_DEVICE_PATH  L"\\\\.\\VantaMem"

static HANDLE g_hDevice = INVALID_HANDLE_VALUE;
static bool g_useRpm = false;
static HANDLE g_hProc = INVALID_HANDLE_VALUE;
static std::ofstream g_log("logs/scanner.log", std::ios::app);

static void Emit(const std::string& s) {
    std::cout << "[scan] " << s << "\n";
    if (g_log.is_open()) g_log << s << "\n";
}

static std::string Hex(unsigned long long v) {
    std::ostringstream ss;
    ss << "0x" << std::hex << v;
    return ss.str();
}

// ---------- driver load ----------

static bool VantaLoadDriver(const std::wstring& sysPath) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr,
        SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE);
    if (!scm) { Emit("OpenSCManager failed: " + std::to_string(GetLastError())); return false; }

    SC_HANDLE svc = CreateServiceW(scm, VANTA_SERVICE_NAME, L"VANTA memory reader",
        SERVICE_ALL_ACCESS, SERVICE_KERNEL_DRIVER, SERVICE_DEMAND_START,
        SERVICE_ERROR_NORMAL, sysPath.c_str(), nullptr, nullptr, nullptr,
        nullptr, nullptr);
    if (!svc) {
        if (GetLastError() == ERROR_SERVICE_EXISTS) {
            svc = OpenServiceW(scm, VANTA_SERVICE_NAME,
                SERVICE_START | SERVICE_QUERY_STATUS | SERVICE_CHANGE_CONFIG);
            if (svc) {
                // Refresh ImagePath in case a stale service exists from an
                // earlier run with a different driver path.
                ChangeServiceConfigW(svc, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE,
                    SERVICE_NO_CHANGE, sysPath.c_str(), nullptr, nullptr,
                    nullptr, nullptr, nullptr, nullptr);
            }
        }
        if (!svc) { Emit("CreateService failed: " + std::to_string(GetLastError())); CloseServiceHandle(scm); return false; }
    }

    BOOL started = StartServiceW(svc, 0, nullptr);
    DWORD le = GetLastError();
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);

    if (!started && le != ERROR_SERVICE_ALREADY_RUNNING) {
        Emit("StartService failed: " + std::to_string(le));
        return false;
    }
    Emit("driver service started");
    return true;
}

static bool VantaOpenDevice() {
    g_hDevice = CreateFileW(VANTA_DEVICE_PATH, GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    return g_hDevice != INVALID_HANDLE_VALUE;
}

static bool VantaReadMemory(unsigned long pid, unsigned long long addr,
                            unsigned char* out, unsigned long size) {
    if (g_useRpm) {
        SIZE_T done = 0;
        return ReadProcessMemory(g_hProc, reinterpret_cast<LPCVOID>(addr), out, size, &done)
            && done == size;
    }
    std::vector<unsigned char> io(sizeof(VANTA_READ_IO) - sizeof(unsigned char) + size);
    VANTA_READ_IO* r = reinterpret_cast<VANTA_READ_IO*>(io.data());
    r->in.pid = pid;
    r->in.addr = addr;
    r->in.size = size;

    DWORD ret = 0;
    if (!DeviceIoControl(g_hDevice, IOCTL_VANTA_READ, io.data(),
            static_cast<DWORD>(io.size()), io.data(), static_cast<DWORD>(io.size()),
            &ret, nullptr)) {
        return false;
    }
    if (ret < sizeof(VANTA_READ_IO) - sizeof(unsigned char) + size) return false;

    memcpy(out, r->data, size);
    return true;
}

// ---------- target + base ----------

static bool FindTarget(const std::string& nameSub, DWORD& pidOut) {
    std::string lower = nameSub;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    for (DWORD i = 1; i < 65535; i++) {
        HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, i);
        if (!h) continue;
        char buf[MAX_PATH] = {0};
        DWORD len = MAX_PATH;
        bool found = false;
        if (QueryFullProcessImageNameA(h, 0, buf, &len)) {
            std::string n(buf);
            std::transform(n.begin(), n.end(), n.begin(), ::tolower);
            if (n.find(lower) != std::string::npos) {
                pidOut = i;
                g_hProc = h;   // keep handle for RPM fallback
                return true;
            }
        }
        CloseHandle(h);
    }
    return false;
}

static bool VantaDriverBase(DWORD pid, unsigned long long& baseOut, unsigned long& sizeOut) {
    unsigned long p = pid;
    std::vector<unsigned char> buf(sizeof(VANTA_BASE_OUT));
    DWORD ret = 0;
    if (!DeviceIoControl(g_hDevice, IOCTL_VANTA_BASE, &p, sizeof(p),
            buf.data(), static_cast<DWORD>(buf.size()), &ret, nullptr)) {
        return false;
    }
    if (ret < sizeof(VANTA_BASE_OUT)) return false;
    VANTA_BASE_OUT* out = reinterpret_cast<VANTA_BASE_OUT*>(buf.data());
    baseOut = out->base;
    sizeOut = out->size;
    return baseOut != 0;
}

static bool TryPsapiBase(DWORD pid, unsigned long long& baseOut, unsigned long& sizeOut) {
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!h) return false;
    std::vector<HMODULE> mods(1024);
    DWORD needed = 0;
    BOOL ok = EnumProcessModulesEx(h, mods.data(),
        static_cast<DWORD>(mods.size() * sizeof(HMODULE)), &needed, 0);
    MODULEINFO mi = {0};
    BOOL ok2 = ok && GetModuleInformation(h, mods[0], &mi, sizeof(mi));
    CloseHandle(h);
    if (!ok2 || mi.lpBaseOfDll == nullptr) return false;
    baseOut = reinterpret_cast<unsigned long long>(mi.lpBaseOfDll);
    sizeOut = mi.SizeOfImage;
    return true;
}

// ---------- scan ----------

static void ScanChunk(const std::vector<std::string>& patterns,
                      unsigned long long base, unsigned long long addr,
                      const unsigned char* buf, unsigned long size) {
    for (const std::string& pat : patterns) {
        std::string upper = pat;
        std::transform(upper.begin(), upper.end(), upper.begin(), ::toupper);

        // ANSI match: step 1 byte
        for (unsigned long i = 0; i + pat.size() <= size; i++) {
            bool m = true;
            for (size_t j = 0; j < pat.size(); j++)
                if (toupper(buf[i + j]) != upper[j]) { m = false; break; }
            if (m) Emit("ANSI  '" + pat + "' at RVA " + Hex(addr - base + i));
        }

        // UTF-16LE match: step 2 bytes, two bytes per char
        for (unsigned long i = 0; i + 2 * pat.size() <= size; i += 2) {
            bool u = true;
            for (size_t j = 0; j < pat.size(); j++) {
                unsigned short c = (unsigned char)buf[i + j * 2]
                                 | ((unsigned char)buf[i + j * 2 + 1] << 8);
                if (toupper(c) != upper[j]) { u = false; break; }
            }
            if (u) Emit("WSTR  '" + pat + "' at RVA " + Hex(addr - base + i));
        }
    }
}

int main(int argc, char** argv) {
    std::string name = "VALORANT-Win64-Shipping";
    unsigned long long base = 0;
    unsigned long long scanSize = 0x8000000; // 128 MiB default
    std::wstring sysPath = L"build\\vanta.sys";

    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--name" && i + 1 < argc) name = argv[++i];
        else if (a == "--base" && i + 1 < argc) base = strtoull(argv[++i], nullptr, 16);
        else if (a == "--size" && i + 1 < argc) scanSize = strtoull(argv[++i], nullptr, 0);
        else if (a == "--sys" && i + 1 < argc) {
            std::vector<wchar_t> w(strlen(argv[i + 1]) + 1);
            MultiByteToWideChar(CP_ACP, 0, argv[i + 1], -1, w.data(), static_cast<int>(w.size()));
            sysPath = std::wstring(w.data());
            i++;
        }
    }

    // Service ImagePath must be absolute; resolve relative to CWD.
    wchar_t full[MAX_PATH];
    if (GetFullPathNameW(sysPath.c_str(), MAX_PATH, full, nullptr)) sysPath = full;

    if (!VantaLoadDriver(sysPath)) Emit("driver load failed; will try RPM fallback");
    if (!VantaOpenDevice()) {
        g_useRpm = true;
        Emit("device open failed; RPM fallback (dummy-process demo mode)");
    } else {
        Emit("device open");
    }

    DWORD pid = 0;
    if (!FindTarget(name, pid)) { Emit("target not found: " + name); return 1; }
    Emit("target PID " + std::to_string(pid));

    unsigned long imgSize = 0;
    if (base == 0) {
        if (TryPsapiBase(pid, base, imgSize)) {
            Emit("psapi base " + Hex(base) + " size " + Hex(imgSize));
        } else if (VantaDriverBase(pid, base, imgSize)) {
            Emit("driver base " + Hex(base) + " size " + Hex(imgSize));
        } else {
            Emit("no base source; pass --base <hex>");
            return 1;
        }
    } else {
        Emit("using supplied base " + Hex(base));
    }

    std::vector<std::string> patterns = {
        "PlayerController", "UnrealWindow", "SkeletalMeshComponent", "GameplayAbility"
    };

    unsigned long long scanned = 0;
    unsigned long long addr = base;
    const unsigned long chunk = VANTA_MAX_READ;
    std::vector<unsigned char> buf(chunk);
    while (scanned < scanSize) {
        if (!VantaReadMemory(pid, addr, buf.data(), chunk)) {
            Emit("read failed at " + Hex(addr) + " after " + Hex(scanned));
            break;
        }
        ScanChunk(patterns, base, addr, buf.data(), chunk);
        addr += chunk;
        scanned += chunk;
    }
    Emit("scan done, " + Hex(scanned) + " bytes");
    return 0;
}
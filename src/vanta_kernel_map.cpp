// VANTA kernel manual-map (free, no cert): map vanta.sys into kernel VA using
// the helper driver's ALLOC, resolve imports against on-disk ntoskrnl exports,
// then invoke DriverEntry in kernel context via helper CALL.
#include <windows.h>
#include <winsvc.h>
#include <psapi.h>
#include <cwctype>
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <map>

#include "manual_map.h"
#include "../driver/vanta_ioctl.h"

static HANDLE g_dev = INVALID_HANDLE_VALUE;
static unsigned long long g_ntBase = 0;
static std::map<std::string, unsigned long long> g_ntExports;

// ---- helper device ----
// ---- user-VA alloc for the mapped image (kernel can execute/access user VA) ----
static void* UserAlloc(SIZE_T size, void*) {
    return VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
}

static void* HelperAlloc(SIZE_T size, void*) {
    VANTA_HELPER_ALLOC_IN in{}; in.size = size;
    VANTA_HELPER_ALLOC_OUT out{};
    DWORD ret = 0;
    if (DeviceIoControl(g_dev, IOCTL_VANTA_HELPER_ALLOC, &in, sizeof(in),
                        &out, sizeof(out), &ret, nullptr))
        return reinterpret_cast<void*>(out.va);
    return nullptr;
}

static long HelperCall(void* fn, unsigned long long a1, unsigned long long a2) {
    VANTA_HELPER_CALL_IN in{}; in.fn = (unsigned long long)fn; in.arg1 = a1; in.arg2 = a2;
    VANTA_HELPER_CALL_OUT out{};
    DWORD ret = 0;
    if (DeviceIoControl(g_dev, IOCTL_VANTA_HELPER_CALL, &in, sizeof(in),
                        &out, sizeof(out), &ret, nullptr))
        return out.status;
    return (long)GetLastError();
}

// ---- kernel module base (ntoskrnl) via NtQuerySystemInformation ----
typedef long (*QSI)(long, void*, long, long*);
static void FindNtBase() {
    long retLen = 0;
    typedef long (*QSI)(long, void*, long, long*);
    QSI fn = reinterpret_cast<QSI>(GetProcAddress(GetModuleHandleA("ntdll"), "NtQuerySystemInformation"));
    if (!fn) return;
    fn(11, nullptr, 0, &retLen);
    if (retLen <= 0) return;
    std::vector<unsigned char> buf(retLen);
    if (fn(11, buf.data(), retLen, &retLen) != 0) return;
    unsigned long count = *reinterpret_cast<unsigned long*>(buf.data());
    std::cout << "[kmap] qsi count=" << count << "\n";
    if (count > 0) {
        unsigned char* e0 = buf.data() + 4;
        std::cout << "[kmap] entry0 hex: ";
        for (unsigned long o = 0; o < 0x40; o++)
            std::cout << std::hex << (int)e0[o] << " ";
        std::cout << std::dec << "\n";
    }
    unsigned char* p0 = buf.data() + 4;
    const unsigned long long STRIDE = 0x128;
    for (unsigned long i = 0; i < count; i++) {
        unsigned char* e = p0 + i * STRIDE;
        // name: first printable run >= 6 chars
        std::string name;
        for (unsigned long o = 0; o + 6 < STRIDE; o++) {
            int printable = 0;
            for (unsigned long k = 0; k < 32 && o + k < STRIDE; k++) {
                unsigned char c = e[o + k];
                if (c >= 0x20 && c < 0x7F) printable++; else break;
            }
            if (printable >= 6) { name.assign((char*)(e + o)); break; }
        }
        // base: first QWORD in kernel range
        unsigned long long base = 0;
        for (unsigned long o = 0; o + 8 <= STRIDE; o += 8) {
            unsigned long long v = *reinterpret_cast<unsigned long long*>(e + o);
            if (v >= 0xFFFF000000000000ULL && v <= 0xFFFFFFFFFFFFFFFFULL) { base = v; break; }
        }
        for (auto& c : name) c = (char)tolower((unsigned char)c);
        if (name.find("ntoskrnl") != std::string::npos && base) {
            g_ntBase = base;
            std::cout << "[kmap] ntoskrnl base 0x" << std::hex << g_ntBase << std::dec
                      << " name=" << name << "\n";
            return;
        }
    }
}

// Convert an RVA to an on-disk file offset via the section table.
static DWORD RvaToOff(const IMAGE_NT_HEADERS64& nt, DWORD rva) {
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION((IMAGE_NT_HEADERS*)&nt);
    for (int i = 0; i < nt.FileHeader.NumberOfSections; i++) {
        DWORD span = max(s[i].SizeOfRawData, s[i].Misc.VirtualSize);
        if (rva >= s[i].VirtualAddress && rva < s[i].VirtualAddress + span)
            return rva - s[i].VirtualAddress + s[i].PointerToRawData;
    }
    return rva;
}

// ---- on-disk ntoskrnl export parse ----
static void ParseNtExports() {
    std::ifstream f("C:\\Windows\\System32\\ntoskrnl.exe", std::ios::binary);
    if (!f) return;
    IMAGE_DOS_HEADER dos; f.read((char*)&dos, sizeof(dos));
    if (f.gcount() != sizeof(dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) return;
    f.seekg(dos.e_lfanew);
    IMAGE_NT_HEADERS64 nt; f.read((char*)&nt, sizeof(nt));
    if (f.gcount() != sizeof(nt) || nt.Signature != IMAGE_NT_SIGNATURE) return;
    const IMAGE_DATA_DIRECTORY& ed = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (ed.VirtualAddress == 0) return;
    f.seekg(RvaToOff(nt, ed.VirtualAddress));
    IMAGE_EXPORT_DIRECTORY exp; f.read((char*)&exp, sizeof(exp));
    if (f.gcount() != sizeof(exp)) return;
    if (g_ntBase == 0) {
        g_ntBase = nt.OptionalHeader.ImageBase;
        std::cout << "[kmap] using preferred ImageBase 0x" << std::hex << g_ntBase << std::dec << "\n";
    }
    std::vector<unsigned long> namesRva(exp.NumberOfNames);
    f.seekg(RvaToOff(nt, exp.AddressOfNames));
    f.read((char*)namesRva.data(), exp.NumberOfNames * 4);
    std::vector<unsigned short> ordinals(exp.NumberOfNames);
    f.seekg(RvaToOff(nt, exp.AddressOfNameOrdinals));
    f.read((char*)ordinals.data(), exp.NumberOfNames * 2);
    std::vector<unsigned long> funcsRva(exp.NumberOfFunctions);
    f.seekg(RvaToOff(nt, exp.AddressOfFunctions));
    f.read((char*)funcsRva.data(), exp.NumberOfFunctions * 4);
    for (unsigned long i = 0; i < exp.NumberOfNames; i++) {
        DWORD off = RvaToOff(nt, namesRva[i]);
        if (i < 3) std::cout << "[kmap] name[" << i << "] rva=0x" << std::hex << namesRva[i]
                             << " off=0x" << off << std::dec << "\n";
        f.seekg(RvaToOff(nt, namesRva[i]));
        char nm[256] = {0}; f.read(nm, 255);
        if (ordinals[i] >= exp.NumberOfFunctions) continue;
        g_ntExports[nm] = g_ntBase + funcsRva[ordinals[i]];
        if (g_ntExports.size() <= 20)
            std::cout << "[kmap] exp " << nm << " -> 0x" << std::hex << g_ntExports[nm] << std::dec << "\n";
    }
    std::cout << "[kmap] exp total " << g_ntExports.size()
              << " names=" << exp.NumberOfNames << " funcs=" << exp.NumberOfFunctions << "\n";
}

static void* ResolveKernel(const char* composed, void*) {
    std::string s(composed);
    auto pos = s.find('!');
    std::string fn = (pos == std::string::npos) ? s : s.substr(pos + 1);
    auto it = g_ntExports.find(fn);
    if (it != g_ntExports.end()) return reinterpret_cast<void*>(it->second);
    void* p = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA(nullptr), fn.c_str()));
    return p ? p : reinterpret_cast<void*>(0x1);
}

static bool LoadHelperService(const std::wstring& sysPath) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE);
    if (!scm) return false;
    SC_HANDLE svc = CreateServiceW(scm, L"VantaHelper", L"VANTA helper",
        SERVICE_ALL_ACCESS, SERVICE_KERNEL_DRIVER, SERVICE_DEMAND_START,
        SERVICE_ERROR_NORMAL, sysPath.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr);
    if (!svc) {
        if (GetLastError() == ERROR_SERVICE_EXISTS)
            svc = OpenServiceW(scm, L"VantaHelper", SERVICE_START | SERVICE_QUERY_STATUS);
        if (!svc) { CloseServiceHandle(scm); return false; }
    }
    BOOL started = StartServiceW(svc, 0, nullptr);
    DWORD le = GetLastError();
    CloseServiceHandle(svc); CloseServiceHandle(scm);
    return started || le == ERROR_SERVICE_ALREADY_RUNNING;
}

int main(int argc, char** argv) {
    std::ofstream logf("C:\\Users\\zero\\Documents\\Default Project\\logs\\kmap.log", std::ios::app);
    std::cout.rdbuf(logf.rdbuf());
    std::cerr.rdbuf(logf.rdbuf());
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring exeDir = exePath;
    auto slash = exeDir.find_last_of(L"\\");
    if (slash != std::wstring::npos) exeDir = exeDir.substr(0, slash);
    std::wstring sys = exeDir + L"\\vanta_helper.sys";
    std::string drvPath(exeDir.begin(), exeDir.end());
    drvPath += "\\vanta.sys";
    if (argc > 1) {
        wchar_t w[MAX_PATH];
        MultiByteToWideChar(CP_ACP, 0, argv[1], -1, w, MAX_PATH);
        sys = w;
    }
    if (argc > 2) drvPath = argv[2];

    wchar_t fullW[MAX_PATH];
    if (!GetFullPathNameW(sys.c_str(), MAX_PATH, fullW, nullptr)) return 1;
    sys = fullW;

    FindNtBase();
    ParseNtExports();
    std::cout << "[kmap] ntoskrnl base 0x" << std::hex << g_ntBase
              << " exports " << std::dec << g_ntExports.size() << "\n";

    LoadHelperService(sys); // best-effort; helper may already be running
    g_dev = CreateFileW(L"\\\\.\\VantaHelper", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (g_dev == INVALID_HANDLE_VALUE) {
        std::cerr << "[kmap] helper device fail (load helper first: run VantaHelperTest.exe as admin)\n";
        return 1;
    }
    std::cout << "[kmap] helper ready\n";

    // Reliable runtime base from kernel walk.
    unsigned long long hb = 0; DWORD r = 0;
    if (DeviceIoControl(g_dev, IOCTL_VANTA_HELPER_BASE, nullptr, 0, &hb, sizeof(hb), &r, nullptr) && hb) {
        g_ntBase = hb;
        ParseNtExports();
        std::cout << "[kmap] helper base 0x" << std::hex << g_ntBase << std::dec << "\n";
    }

    FindNtBase();
    ParseNtExports();
    std::cout << "[kmap] ntoskrnl base 0x" << std::hex << g_ntBase
              << " exports " << std::dec << g_ntExports.size() << "\n";

    std::ifstream f(drvPath, std::ios::binary);
    if (!f) { std::cerr << "[kmap] open driver fail\n"; return 1; }
    std::vector<unsigned char> img((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();

    VANTA_MappedDriver md{};
    if (!VANTA_ManualMapPe(img.data(), img.size(), UserAlloc, nullptr, ResolveKernel, nullptr, &md)) {
        std::cerr << "[kmap] manual map fail\n"; return 1;
    }
    std::cout << "[kmap] mapped base 0x" << std::hex << md.base << " entry 0x" << md.entry << std::dec << "\n";

    void* drvObj = UserAlloc(512, nullptr);
    void* regPath = UserAlloc(128, nullptr);
    if (!drvObj || !regPath) { std::cerr << "[kmap] kernel alloc fail\n"; return 1; }
    memset(drvObj, 0, 512);
    memset(regPath, 0, 128);

    long st = 0;
    void* sample = ResolveKernel("ntoskrnl!IoCreateDevice", nullptr);
    std::cout << "[kmap] sample import IoCreateDevice = 0x" << std::hex
              << (unsigned long long)(uintptr_t)sample << std::dec << "\n";
    if (sample && (unsigned long long)(uintptr_t)sample >= 0xFFFF000000000000ULL) {
        st = HelperCall(md.entry, (unsigned long long)drvObj, (unsigned long long)regPath);
        std::cout << "[kmap] DriverEntry(kernel) status 0x" << std::hex << st << std::dec << "\n";
    } else {
        std::cout << "[kmap] import not kernel-range; skipping kernel call (no reboot)\n";
    }
    if (st != 0) { std::cerr << "[kmap] DriverEntry failed\n"; return 1; }
    std::cout << "[kmap] kernel manual-map OK\n";
    CloseHandle(g_dev);
    return 0;
}
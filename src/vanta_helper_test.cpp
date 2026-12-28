// VANTA helper test: load the helper driver via service, open its device,
// and exercise IOCTL_VANTA_HELPER_ALLOC (kernel pool alloc) + CALL.
#include <windows.h>
#include <winsvc.h>
#include <shellapi.h>
#include <iostream>
#include <string>
#include <fstream>

static std::ofstream g_log("C:\\Users\\zero\\Documents\\Default Project\\logs\\helper_test.log", std::ios::app);
#define HLOG(s) do { std::cout << (s) << "\n"; if (g_log.is_open()) g_log << (s) << "\n"; } while(0)

#include "../driver/vanta_ioctl.h"

static bool LoadHelperService(const std::wstring& sysPath) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr,
        SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE);
    if (!scm) { std::cerr << "[helper] OpenSCManager fail " << GetLastError() << "\n"; return false; }
    SC_HANDLE svc = CreateServiceW(scm, L"VantaHelper", L"VANTA helper",
        SERVICE_ALL_ACCESS, SERVICE_KERNEL_DRIVER, SERVICE_DEMAND_START,
        SERVICE_ERROR_NORMAL, sysPath.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr);
    if (!svc) {
        if (GetLastError() == ERROR_SERVICE_EXISTS)
            svc = OpenServiceW(scm, L"VantaHelper", SERVICE_START | SERVICE_QUERY_STATUS);
        if (!svc) { std::cerr << "[helper] CreateService fail " << GetLastError() << "\n"; CloseServiceHandle(scm); return false; }
    }
    BOOL started = StartServiceW(svc, 0, nullptr);
    DWORD le = GetLastError();
    CloseServiceHandle(svc); CloseServiceHandle(scm);
    if (!started && le != ERROR_SERVICE_ALREADY_RUNNING) {
        std::cerr << "[helper] StartService fail " << le << "\n"; return false;
    }
    return true;
}

int main(int argc, char** argv) {
    std::cout.rdbuf(g_log.rdbuf());
    std::cerr.rdbuf(g_log.rdbuf());
    {
        HANDLE tok = nullptr; BOOL elev = FALSE;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) {
            TOKEN_ELEVATION te; DWORD ret = 0;
            if (GetTokenInformation(tok, TokenElevation, &te, sizeof(te), &ret))
                elev = te.TokenIsElevated;
            CloseHandle(tok);
        }
        std::cout << "[helper] isAdmin=" << (elev ? 1 : 0) << "\n";
    }
    std::string pathA = "build\\vanta_helper.sys";
    if (argc > 1) pathA = argv[1];
    char fullA[MAX_PATH];
    if (!GetFullPathNameA(pathA.c_str(), MAX_PATH, fullA, nullptr))
        strcpy_s(fullA, pathA.c_str());
    wchar_t fullW[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, fullA, -1, fullW, MAX_PATH);
    std::wstring path = fullW;

    if (!LoadHelperService(path)) return 1;
    std::cout << "[helper] service started\n";

    HANDLE dev = CreateFileW(L"\\\\.\\VantaHelper", GENERIC_READ | GENERIC_WRITE,
        0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (dev == INVALID_HANDLE_VALUE) { std::cerr << "[helper] open device fail " << GetLastError() << "\n"; return 1; }
    std::cout << "[helper] device open\n";

    // ALLOC
    VANTA_HELPER_ALLOC_IN ai{}; ai.size = 4096;
    VANTA_HELPER_ALLOC_OUT ao{};
    DWORD ret = 0;
    if (DeviceIoControl(dev, IOCTL_VANTA_HELPER_ALLOC, &ai, sizeof(ai), &ao, sizeof(ao), &ret, nullptr)) {
        std::cout << "[helper] ALLOC va 0x" << std::hex << ao.va << std::dec << "\n";
    } else {
        std::cerr << "[helper] ALLOC fail " << GetLastError() << "\n";
    }

    // CALL: invoke a trivial kernel function. Use a resolved ntoskrnl-style
    // pointer is hard here; instead call with fn = 0 to verify SEH path returns
    // a status rather than crashing.
    VANTA_HELPER_CALL_IN ci{}; ci.fn = 0; ci.arg1 = 0; ci.arg2 = 0;
    VANTA_HELPER_CALL_OUT co{};
    if (DeviceIoControl(dev, IOCTL_VANTA_HELPER_CALL, &ci, sizeof(ci), &co, sizeof(co), &ret, nullptr)) {
        std::cout << "[helper] CALL status 0x" << std::hex << co.status << std::dec << "\n";
    } else {
        std::cerr << "[helper] CALL fail " << GetLastError() << "\n";
    }

    CloseHandle(dev);
    return 0;
}
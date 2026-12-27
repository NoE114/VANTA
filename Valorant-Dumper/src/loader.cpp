// VANTA loader entry point.
// Fixes: GetProcessImageNameW does not exist -> QueryFullProcessImageNameW.
// Shared types/prototypes come from vanta.h.

#include "vanta.h"

#include <iostream>
#include <string>
#include <vector>

// Inject code into target process (found by name substring).
LPVOID InjectProcess(const std::string& processName, LPVOID code, SIZE_T size) {
    HANDLE hProcess = nullptr;
    DWORD pid = 0;

    // Scan for target by name
    for (DWORD i = 1; i < 65535; i++) {
        HANDLE hCheck = OpenProcess(PROCESS_ALL_ACCESS, FALSE, i);
        if (!hCheck) continue;

        char buf[MAX_PATH] = {0};
        DWORD len = MAX_PATH;
        if (QueryFullProcessImageNameA(hCheck, 0, buf, &len)) {
            std::string name(buf);
            if (name.find(processName) != std::string::npos) {
                pid = i;
                hProcess = hCheck; // keep handle: used below
                break;
            }
        }
        CloseHandle(hCheck);
    }

    if (!hProcess) {
        std::cerr << "[V] Process not found: " << processName << std::endl;
        return nullptr;
    }

    SIZE_T sizeNeeded = size + 4096;
    LPVOID targetAddr = VirtualAllocEx(hProcess, nullptr, sizeNeeded,
        MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);

    if (!targetAddr) {
        std::cerr << "[V] VirtualAllocEx failed" << std::endl;
        CloseHandle(hProcess);
        return nullptr;
    }

    WriteProcessMemory(hProcess, targetAddr, code, size, nullptr);

    HANDLE hThread = CreateRemoteThread(hProcess, nullptr, 0,
        (LPTHREAD_START_ROUTINE)targetAddr, nullptr, 0, nullptr);

    if (!hThread) {
        std::cerr << "[V] CreateRemoteThread failed" << std::endl;
        VirtualFreeEx(hProcess, targetAddr, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        return nullptr;
    }

    WaitForSingleObject(hThread, INFINITE);
    CloseHandle(hThread);

    std::cout << "[V] Injected into " << processName << " (PID: " << pid << ")" << std::endl;
    return targetAddr;
}

int MainLoop() {
    std::cout << "[V] MainLoop active" << std::endl;
    while (true) {
        Sleep(100);
    }
    return 0;
}

int main() {
    std::cout << "[V] Loader started" << std::endl;

    // Initialize cloud authentication
    InitAuthModule();
    CloudToken token = ExchangeTokens("admin", "test");
    std::cout << "[V] Authenticated: " << token.user_id << std::endl;

    // Initialize ESP module
    InitESPModule();
    std::vector<PlayerEntity> players = ScanPlayers();

    // Inject into Valorant client (process name verified against binary
    // filename 2026-12-27; see recon/VALORANT_RECON.md)
    std::vector<char> payload(0x1000, 0);
    InjectProcess("VALORANT-Win64-Shipping", payload.data(), payload.size());

    // Run ESP loop
    RenderESP(GetValClientWindow(), players);

    MainLoop();
    return 0;
}
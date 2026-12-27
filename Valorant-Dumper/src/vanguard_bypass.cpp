#include "vanta.h"

#include <iostream>
#include <string>

// NtQueryInformationProcess syscall stub
ULONG NtQueryInformationProcess(HANDLE ProcessHandle, ULONG ProcessInformationClass,
    PVOID ProcessInformation, ULONG ProcessInformationLength, PULONG ReturnLength) {
    if (ProcessHandle == 0) return 1; // STATUS_INVALID_HANDLE

    if (ProcessInformationClass == 0) {
        // STATUS_PROCESS_ID_INFORMATION: get process ID
        if (ProcessInformation && ReturnLength && *ReturnLength >= 4) {
            memcpy(ProcessInformation, &ProcessHandle, 4);
            *ReturnLength = 4;
            return 0; // STATUS_SUCCESS
        }
    }

    // Fallback: pretend success for other classes
    if (ReturnLength) *ReturnLength = 0;
    return 0;
}

// Minimal VAC/Vanguard bypass via process flags
bool BypassProcessFlags(HANDLE hProcess) {
    if (hProcess == 0) return false;

    SIZE_T size = 0x1000;
    char* buffer = (char*)VirtualAlloc(NULL, size, MEM_COMMIT, PAGE_READWRITE);
    if (!buffer) return false;

    // Read process attributes (STATUS_PROCESS_ID_INFORMATION)
    ULONG len = size;
    if (NtQueryInformationProcess(hProcess, 0, buffer, len, &len) == 0) {
        std::cout << "[V] Process ID: " << *(DWORD*)buffer << std::endl;
    }

    // Modify flags (hidden process)
    if (hProcess) {
        SIZE_T flagSize = 0x10;
        char* flags = (char*)VirtualAlloc(NULL, flagSize, MEM_COMMIT, PAGE_READWRITE);
        if (flags) {
            // Stub: set hidden flag
            flags[0] = 0x01; // Hidden
            WriteProcessMemory(hProcess, flags, flags, flagSize, NULL);
            VirtualFree(flags, 0, MEM_RELEASE);
        }
    }

    VirtualFree(buffer, 0, MEM_RELEASE);
    return true;
}

int InitializeBypass() {
    std::cout << "[V] Vanguard bypass initialized" << std::endl;
    return 0;
}

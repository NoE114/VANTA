// VANTA — shared declarations
// Single source of truth for types and prototypes across modules.
#pragma once

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <Windows.h>
#include <string>
#include <vector>

// ---------- auth.cpp ----------
struct CloudToken {
    std::string user_id;
    std::string access_token;
    std::string refresh_token;
    std::string hwid_hash;
    long expiration;
};

void InitAuthModule();
CloudToken ExchangeTokens(const std::string& username, const std::string& password);
CloudToken RefreshToken(const std::string& refresh_token);
bool ValidateToken(const std::string& token);
bool GetCloudStatus();
bool LoadSavedTokens(std::string& token_file);
bool SaveTokens(const std::string& token_file);

// ---------- esp.cpp ----------
struct ESPConfig {
    std::vector<std::string> colors;
    int box_size = 3;
    bool show_health = true;
    bool show_distance = true;
    float distance_threshold = 100.0f;
};

struct PlayerEntity {
    float x, y, z;
    float distance;
    std::string name;
    int health;
    int team;
    bool is_enemy;
};

void InitESPModule();
HWND GetValClientWindow();
std::vector<PlayerEntity> ScanPlayers();
void RenderESP(HWND hwnd, const std::vector<PlayerEntity>& players);

// ---------- injector.cpp ----------
LPVOID InjectProcess(const std::string& processName, LPVOID code, SIZE_T size);
bool InjectRemoteThread(HANDLE hProcess, LPVOID code, SIZE_T size);
int InjectBypassPayload(HANDLE hProcess);

// ---------- scanner.cpp ----------
LPVOID FindPattern(LPVOID baseAddress, SIZE_T size, const char* signature);
LPVOID GetFunctionAddress(LPVOID base, const char* sig);

// ---------- vanguard_bypass.cpp ----------
bool BypassProcessFlags(HANDLE hProcess);
int InitializeBypass();
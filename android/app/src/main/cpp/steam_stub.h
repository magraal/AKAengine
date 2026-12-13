#pragma once

// Offline stubs for Steamworks on Android.
// Replace with real Steamworks GameServer/Overlay SDK calls if ever needed.
// The ported game calls SteamAPI_* through this header so the original
// symbol names resolve without linking steam_api64.dll.

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned long long HSteamPipe;
typedef unsigned long long HSteamUser;
typedef unsigned long long SteamID;

typedef struct {
    int m_eResult;
    unsigned long m_hAuthTicket;
} GetAuthSessionTicketResponse_t;

// Core lifecycle
int  SteamAPI_Init(void);
void SteamAPI_Shutdown(void);
int  SteamAPI_RestartAppIfNecessary(int nAppID);
void SteamAPI_RunCallbacks(void);

// Handles
HSteamPipe SteamAPI_GetHSteamPipe(void);
HSteamUser SteamAPI_GetHSteamUser(void);

// Manual dispatch
void SteamAPI_ManualDispatch_Init(void);
void SteamAPI_ManualDispatch_RunFrame(HSteamPipe hSteamPipe);
int  SteamAPI_ManualDispatch_GetNextCallback(HSteamPipe hSteamPipe, void* pCallbackMsg);
void SteamAPI_ManualDispatch_FreeLastCallback(HSteamPipe hSteamPipe);

// Internal helpers
int  SteamInternal_ContextInit(void* pContextInitData);
void* SteamInternal_FindOrCreateUserInterface(HSteamUser hSteamUser, const char* pchVersion);

// ISteamUser
unsigned int SteamAPI_ISteamUser_GetAuthSessionTicket(void* pTicket, int cbMaxTicket, unsigned int* pcbTicket, void* pSteamNetworkingIdentity);
void SteamAPI_ISteamUser_CancelAuthTicket(unsigned int hAuthTicket);
unsigned long long SteamAPI_ISteamUser_GetSteamID(void);

// ISteamInput
int SteamAPI_ISteamInput_GetDigitalActionData(void* handle, void* actionData);
int SteamAPI_ISteamInput_GetAnalogActionData(void* handle, void* actionData);
int SteamAPI_ISteamInput_GetInputTypeForHandle(void* handle);

// ISteamApps
unsigned long long SteamAPI_ISteamApps_GetAppOwner(void);

#ifdef __cplusplus
}
#endif

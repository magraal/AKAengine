#include "steam_stub.h"

#include <android/log.h>
#include <cstring>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GraalStub", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "GraalStub", __VA_ARGS__)

extern "C" {

int SteamAPI_Init(void) {
    // Offline build: report success so the startup gate in main_start
    // (Steam: SteamAPI_Init() failed. / abort) does not abort.
    LOGI("SteamAPI_Init stub -> success (offline mode)");
    return 1;
}

void SteamAPI_Shutdown(void) {
    LOGI("SteamAPI_Shutdown stub");
}

int SteamAPI_RestartAppIfNecessary(int nAppID) {
    (void)nAppID;
    // Never restart via Steam client on Android.
    return 0;
}

void SteamAPI_RunCallbacks(void) {
    // No-op: no Steam client callbacks to dispatch.
}

HSteamPipe SteamAPI_GetHSteamPipe(void) {
    return 0; // null pipe; callers must tolerate 0
}

HSteamUser SteamAPI_GetHSteamUser(void) {
    return 0;
}

void SteamAPI_ManualDispatch_Init(void) {}
void SteamAPI_ManualDispatch_RunFrame(HSteamPipe hSteamPipe) { (void)hSteamPipe; }
int  SteamAPI_ManualDispatch_GetNextCallback(HSteamPipe hSteamPipe, void* pCallbackMsg) {
    (void)hSteamPipe; (void)pCallbackMsg;
    return 0; // no callbacks
}
void SteamAPI_ManualDispatch_FreeLastCallback(HSteamPipe hSteamPipe) { (void)hSteamPipe; }

int SteamInternal_ContextInit(void* pContextInitData) {
    (void)pContextInitData;
    return 1;
}

void* SteamInternal_FindOrCreateUserInterface(HSteamUser hSteamUser, const char* pchVersion) {
    (void)hSteamUser; (void)pchVersion;
    return nullptr;
}

unsigned int SteamAPI_ISteamUser_GetAuthSessionTicket(void* pTicket, int cbMaxTicket,
                                                     unsigned int* pcbTicket,
                                                     void* pSteamNetworkingIdentity) {
    (void)pTicket; (void)cbMaxTicket; (void)pSteamNetworkingIdentity;
    if (pcbTicket) *pcbTicket = 0;
    LOGW("GetAuthSessionTicket stub -> no ticket");
    return 0; // 0 = invalid ticket (game logs 'Steam: no auth ticket')
}

void SteamAPI_ISteamUser_CancelAuthTicket(unsigned int hAuthTicket) {
    (void)hAuthTicket;
}

unsigned long long SteamAPI_ISteamUser_GetSteamID(void) {
    return 0ULL; // invalid SteamID; login falls back to account/password path
}

int SteamAPI_ISteamInput_GetDigitalActionData(void* handle, void* actionData) {
    (void)handle;
    if (actionData) std::memset(actionData, 0, 16);
    return 0;
}

int SteamAPI_ISteamInput_GetAnalogActionData(void* handle, void* actionData) {
    (void)handle;
    if (actionData) std::memset(actionData, 0, 32);
    return 0;
}

int SteamAPI_ISteamInput_GetInputTypeForHandle(void* handle) {
    (void)handle;
    return 0;
}

unsigned long long SteamAPI_ISteamApps_GetAppOwner(void) {
    return 0ULL;
}

} // extern "C"

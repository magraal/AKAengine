#include <SDL2/SDL.h>
#include <SDL2/SDL_main.h>
#include <SDL2/SDL_mixer.h>
#include <android/log.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <jni.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

#include "steam_stub.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GraalEra", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GraalEra", __VA_ARGS__)

// Global asset base path (internal storage where StreamingAssets.zip is
// extracted at first run, or where the APK assets are mounted).
static std::string gAssetBase;
static SDL_Window* gWindow = nullptr;
static SDL_Renderer* gRenderer = nullptr;

// Asset VFS: simple path resolver for the extracted StreamingAssets structure
static std::string ResolveAssetPath(const char* subpath) {
    if (!gAssetBase.empty()) {
        std::string full = gAssetBase + "/" + subpath;
        struct stat st;
        if (stat(full.c_str(), &st) == 0) {
            return full;
        }
    }
    // Fallback: check APK assets via SDL_RWFromFile (which uses Android asset manager)
    return std::string(subpath);
}

// Load gamecontrollerdb.txt for SDL game controller mappings
static void LoadGameControllerDB() {
    std::string path = ResolveAssetPath("gamecontrollerdb.txt");
    if (!path.empty()) {
        // SDL_LoadGameControllerMappings returns number of mappings added
        int added = SDL_GameControllerAddMappingsFromFile(path.c_str());
        if (added > 0) {
            LOGI("Loaded %d controller mappings from %s", added, path.c_str());
        } else {
            LOGW("Failed to load controller mappings from %s: %s", path.c_str(), SDL_GetError());
            // Try the SDL_RWFromFile path for APK assets
            SDL_RWops* rw = SDL_RWFromFile(path.c_str(), "r");
            if (rw) {
                // For RWops we'd need to parse manually, but SDL doesn't have a direct RW version
                // The file path approach should work for extracted files
                SDL_RWclose(rw);
            }
        }
    }
}

// Load a font file from assets (for FreeType integration later)
static void* LoadFontAsset(const char* fontPath, size_t* outSize) {
    std::string fullPath = ResolveAssetPath(fontPath);
    SDL_RWops* rw = SDL_RWFromFile(fullPath.c_str(), "rb");
    if (!rw) {
        LOGE("Failed to open font: %s", fullPath.c_str());
        return nullptr;
    }
    Sint64 size = SDL_RWsize(rw);
    if (size <= 0) {
        SDL_RWclose(rw);
        return nullptr;
    }
    void* data = malloc(static_cast<size_t>(size));
    if (data) {
        SDL_RWread(rw, data, 1, static_cast<size_t>(size));
        if (outSize) *outSize = static_cast<size_t>(size);
    }
    SDL_RWclose(rw);
    return data;
}

// Load an image/sound file from assets
static SDL_RWops* OpenAssetRW(const char* assetPath, const char* mode) {
    std::string fullPath = ResolveAssetPath(assetPath);
    return SDL_RWFromFile(fullPath.c_str(), mode);
}

// Initialize SDL window with proper display bounds
static bool InitWindow() {
    // Get display bounds for proper window sizing
    SDL_Rect displayBounds;
    if (SDL_GetDisplayUsableBounds(0, &displayBounds) != 0) {
        LOGE("SDL_GetDisplayUsableBounds failed: %s", SDL_GetError());
        // Fallback to reasonable defaults
        displayBounds.x = 0;
        displayBounds.y = 0;
        displayBounds.w = 640;
        displayBounds.h = 480;
    }
    
    LOGI("Display bounds: %dx%d at (%d,%d)", displayBounds.w, displayBounds.h, displayBounds.x, displayBounds.y);

    // On Android, SDLActivity typically creates the window.
    // We use SDL_CreateWindow to get a handle, but with 0,0 and fullscreen
    // to match what SDLActivity expects.
    Uint32 windowFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_ALLOW_HIGHDPI;
    
    gWindow = SDL_CreateWindow(
        "GraalOnline Era",
        SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        displayBounds.w, displayBounds.h,
        windowFlags
    );
    
    if (!gWindow) {
        LOGE("SDL_CreateWindow failed: %s", SDL_GetError());
        return false;
    }
    
    // Create renderer for 2D rendering (replaces GDI BitBlt path)
    gRenderer = SDL_CreateRenderer(gWindow, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!gRenderer) {
        LOGE("SDL_CreateRenderer failed: %s", SDL_GetError());
        SDL_DestroyWindow(gWindow);
        gWindow = nullptr;
        return false;
    }
    
    // Set logical render size for consistent scaling
    SDL_RenderSetLogicalSize(gRenderer, 640, 480);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    
    LOGI("Window and renderer created successfully");
    return true;
}

// Clean up window and renderer
static void CleanupWindow() {
    if (gRenderer) {
        SDL_DestroyRenderer(gRenderer);
        gRenderer = nullptr;
    }
    if (gWindow) {
        SDL_DestroyWindow(gWindow);
        gWindow = nullptr;
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_graaleara_game_MainActivity_nativeSetAssetBase(JNIEnv* env, jobject thiz, jstring path) {
    const char* c = env->GetStringUTFChars(path, nullptr);
    gAssetBase = c ? c : "";
    env->ReleaseStringUTFChars(path, c);
    LOGI("Asset base set to: %s", gAssetBase.c_str());
}

extern "C" int main(int argc, char** argv) {
    (void)argc; (void)argv;

    // SDL2 init (video + audio + gamecontroller subsystems)
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        LOGE("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    // Initialize window with display bounds
    if (!InitWindow()) {
        LOGE("Failed to initialize window");
        SDL_Quit();
        return 1;
    }

    // Audio: replaces Mix_OpenAudio(22050, AUDIO_S16LSB, 2, 4096) etc.
    if (Mix_OpenAudio(22050, AUDIO_S16LSB, 2, 4096) < 0) {
        LOGE("Mix_OpenAudio failed: %s", Mix_GetError());
    } else {
        Mix_Init(MIX_INIT_MOD | MIX_INIT_MP3 | MIX_INIT_OGG);
        Mix_AllocateChannels(32);
        LOGI("SDL2 audio loaded (driver: %s)", SDL_GetCurrentAudioDriver());
    }

    // Load game controller database
    LoadGameControllerDB();

    // Steam stub: report success so the startup gate does not abort.
    if (!SteamAPI_Init()) {
        LOGE("SteamAPI_Init (stub) reported failure");
    }
    SteamAPI_ManualDispatch_Init();

    LOGI("Asset base: %s", gAssetBase.c_str());

    // Main event loop
    SDL_Event e;
    int running = 1;
    Uint32 lastFrameTime = SDL_GetTicks();
    
    while (running) {
        Uint32 frameStart = SDL_GetTicks();
        Uint32 deltaTime = frameStart - lastFrameTime;
        lastFrameTime = frameStart;
        
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_APP_TERMINATING) running = 0;
            if (e.type == SDL_APP_LOWMEMORY) {
                LOGW("Low memory warning");
            }
            if (e.type == SDL_WINDOWEVENT) {
                if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    // Handle window resize if needed
                }
            }
            // Handle touch input as mouse for compatibility
            if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP) {
                // Touch events are automatically converted to mouse events by SDL on Android
            }
            // Handle game controller events
            if (e.type == SDL_CONTROLLERDEVICEADDED) {
                SDL_GameController* controller = SDL_GameControllerOpen(e.cdevice.which);
                if (controller) {
                    LOGI("Controller connected: %s", SDL_GameControllerName(controller));
                }
            }
            if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
                SDL_GameController* controller = SDL_GameControllerFromInstanceID(e.cdevice.which);
                if (controller) {
                    LOGI("Controller disconnected");
                    SDL_GameControllerClose(controller);
                }
            }
        }
        
        // Render frame (placeholder - replace with actual game rendering)
        if (gRenderer) {
            SDL_SetRenderDrawColor(gRenderer, 0, 0, 0, 255);
            SDL_RenderClear(gRenderer);
            // Game rendering would go here
            SDL_RenderPresent(gRenderer);
        }
        
        // Cap frame rate to ~60 FPS
        Uint32 frameTime = SDL_GetTicks() - frameStart;
        if (frameTime < 16) {
            SDL_Delay(16 - frameTime);
        }
    }

    SteamAPI_Shutdown();
    Mix_CloseAudio();
    Mix_Quit();
    CleanupWindow();
    SDL_Quit();
    return 0;
}

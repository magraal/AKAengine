#include <SDL2/SDL.h>
#include <SDL2/SDL_main.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_image.h>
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
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "GraalEra", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GraalEra", __VA_ARGS__)

// Global asset base path (internal storage where StreamingAssets.zip is
// extracted at first run, or where the APK assets are mounted).
static std::string gAssetBase;
static SDL_Window* gWindow = nullptr;
static SDL_Renderer* gRenderer = nullptr;
static SDL_Texture* gSplashTex = nullptr;
static Mix_Chunk* gTestSound = nullptr;
static SDL_Point gTouchPos = {0, 0};
static bool gTouchDown = false;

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

// --- Asset VFS loaders (notes.md §4) ---
// Image (PNG/JPG/GIF/BMP/TGA via SDL_image) -> texture for the renderer.
static SDL_Texture* LoadTextureAsset(const char* assetPath) {
    if (!gRenderer) return nullptr;
    SDL_RWops* rw = OpenAssetRW(assetPath, "rb");
    if (!rw) { LOGW("texture open failed: %s (%s)", assetPath, SDL_GetError()); return nullptr; }
    SDL_Surface* surf = IMG_Load_RW(rw, 1); // freesrc=1 closes rw
    if (!surf) { LOGW("texture decode failed: %s (%s)", assetPath, IMG_GetError()); return nullptr; }
    SDL_Texture* tex = SDL_CreateTextureFromSurface(gRenderer, surf);
    SDL_FreeSurface(surf);
    if (tex) LOGI("texture loaded: %s", assetPath);
    return tex;
}

// Short sound effect (WAV) from assets.
static Mix_Chunk* LoadSoundAsset(const char* assetPath) {
    SDL_RWops* rw = OpenAssetRW(assetPath, "rb");
    if (!rw) { LOGW("sound open failed: %s (%s)", assetPath, SDL_GetError()); return nullptr; }
    Mix_Chunk* chunk = Mix_LoadWAV_RW(rw, 1); // freesrc=1 closes rw
    if (!chunk) LOGW("sound decode failed: %s (%s)", assetPath, Mix_GetError());
    else LOGI("sound loaded: %s", assetPath);
    return chunk;
}

// Streaming music (MP3/OGG) from assets. Path-based (Mix_LoadMUS streams
// from disk), so it uses the resolved extracted-file path.
static Mix_Music* LoadMusicAsset(const char* assetPath) {
    std::string fullPath = ResolveAssetPath(assetPath);
    Mix_Music* mus = Mix_LoadMUS(fullPath.c_str());
    if (!mus) LOGW("music load failed: %s (%s)", fullPath.c_str(), Mix_GetError());
    else LOGI("music loaded: %s", fullPath.c_str());
    return mus;
}

// Convert a finger event (normalized 0..1) to logical (640x480) coords.
static void FingerToLogical(const SDL_TouchFingerEvent& f, int* outX, int* outY) {
    int ow = 640, oh = 480;
    SDL_GetRendererOutputSize(gRenderer, &ow, &oh);
    float lx = 0, ly = 0;
    SDL_RenderScreenToLogical(gRenderer, f.x * (float)ow, f.y * (float)oh, &lx, &ly);
    *outX = (int)lx; *outY = (int)ly;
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

    // Image decoding for LoadTextureAsset (PNG/JPG/...)
    if ((IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG | IMG_INIT_GIF) & (IMG_INIT_PNG | IMG_INIT_JPG)) == 0) {
        LOGE("IMG_Init failed: %s", IMG_GetError());
    }

    // Load game controller database
    LoadGameControllerDB();

    // Asset VFS smoke loads (font bytes / splash texture / sound / music).
    // Font rendering via FreeType is a later stage; here we verify the
    // VFS resolves and reads the file.
    {
        size_t fontSize = 0;
        void* fontData = LoadFontAsset("fonts/dosis_medium.ttf", &fontSize);
        if (fontData) {
            LOGI("font asset loaded: fonts/dosis_medium.ttf (%zu bytes) - FreeType render TODO", fontSize);
            free(fontData);
        } else {
            LOGW("font asset not loaded: fonts/dosis_medium.ttf");
        }
    }
    gSplashTex = LoadTextureAsset("Default-Landscape.png");
    gTestSound = LoadSoundAsset("sounds/ak47_fire.wav");
    {
        Mix_Music* mus = LoadMusicAsset("levels/music/era_rain.mp3");
        if (mus) Mix_FreeMusic(mus); // decode-only smoke test; playback wired later
    }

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
            // Basic touch input: finger -> logical coords, tap plays test sound.
            if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP) {
                FingerToLogical(e.tfinger, &gTouchPos.x, &gTouchPos.y);
                gTouchDown = (e.type != SDL_FINGERUP);
                if (e.type == SDL_FINGERDOWN) {
                    LOGI("touch down logical (%d,%d)", gTouchPos.x, gTouchPos.y);
                    if (gTestSound) Mix_PlayChannel(-1, gTestSound, 0);
                }
            }
            if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) {
                float lx = 0, ly = 0;
                SDL_RenderScreenToLogical(gRenderer, (float)e.button.x, (float)e.button.y, &lx, &ly);
                gTouchPos.x = (int)lx; gTouchPos.y = (int)ly;
                gTouchDown = (e.type == SDL_MOUSEBUTTONDOWN);
                if (gTouchDown && gTestSound) Mix_PlayChannel(-1, gTestSound, 0);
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
        
        // Render the splash texture if loaded, else a clear colour.
        if (gRenderer) {
            SDL_SetRenderDrawColor(gRenderer, 0, 0, 0, 255);
            SDL_RenderClear(gRenderer);
            if (gSplashTex) {
                SDL_RenderCopy(gRenderer, gSplashTex, nullptr, nullptr);
            }
            if (gTouchDown) {
                SDL_SetRenderDrawColor(gRenderer, 255, 255, 255, 255);
                SDL_Rect r{gTouchPos.x - 8, gTouchPos.y - 8, 16, 16};
                SDL_RenderFillRect(gRenderer, &r);
            }
            SDL_RenderPresent(gRenderer);
        }
        
        // Cap frame rate to ~60 FPS
        Uint32 frameTime = SDL_GetTicks() - frameStart;
        if (frameTime < 16) {
            SDL_Delay(16 - frameTime);
        }
    }

    if (gSplashTex) { SDL_DestroyTexture(gSplashTex); gSplashTex = nullptr; }
    if (gTestSound) { Mix_FreeChunk(gTestSound); gTestSound = nullptr; }
    IMG_Quit();
    SteamAPI_Shutdown();
    Mix_CloseAudio();
    Mix_Quit();
    CleanupWindow();
    SDL_Quit();
    return 0;
}

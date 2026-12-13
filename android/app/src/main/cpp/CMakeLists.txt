cmake_minimum_required(VERSION 3.22.1)
project(graaleara LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# SDL2 and SDL2_mixer can be provided in two ways:
# 1. As prebuilt libraries in android/app/src/main/cpp/SDL2 and SDL2_mixer (downloaded by CI)
# 2. Via find_package if installed in NDK/sysroot

# First, check for local prebuilt SDL2
set(SDL2_LOCAL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/SDL2")
set(SDL2_MIXER_LOCAL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/SDL2_mixer")
set(SDL_IMAGE_LOCAL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/SDL2_image")

if(EXISTS "${SDL2_LOCAL_DIR}/CMakeLists.txt")
    add_subdirectory("${SDL2_LOCAL_DIR}" EXCLUDE_FROM_ALL)
    message(STATUS "Using local SDL2 from ${SDL2_LOCAL_DIR}")
elseif(EXISTS "${SDL2_LOCAL_DIR}/include/SDL.h")
    # Prebuilt without CMake - create imported target
    add_library(SDL2::SDL2 SHARED IMPORTED)
    set_target_properties(SDL2::SDL2 PROPERTIES
        IMPORTED_LOCATION "${SDL2_LOCAL_DIR}/lib/${ANDROID_ABI}/libSDL2.so"
        INTERFACE_INCLUDE_DIRECTORIES "${SDL2_LOCAL_DIR}/include"
    )
    message(STATUS "Using local SDL2 prebuilt from ${SDL2_LOCAL_DIR}")
else()
    # Fallback to find_package
    find_package(SDL2 REQUIRED)
    message(STATUS "Using find_package SDL2")
endif()

if(EXISTS "${SDL2_MIXER_LOCAL_DIR}/CMakeLists.txt")
    add_subdirectory("${SDL2_MIXER_LOCAL_DIR}" EXCLUDE_FROM_ALL)
    message(STATUS "Using local SDL2_mixer from ${SDL2_MIXER_LOCAL_DIR}")
elseif(EXISTS "${SDL2_MIXER_LOCAL_DIR}/include/SDL_mixer.h")
    add_library(SDL2_mixer::SDL2_mixer SHARED IMPORTED)
    set_target_properties(SDL2_mixer::SDL2_mixer PROPERTIES
        IMPORTED_LOCATION "${SDL2_MIXER_LOCAL_DIR}/lib/${ANDROID_ABI}/libSDL2_mixer.so"
        INTERFACE_INCLUDE_DIRECTORIES "${SDL2_MIXER_LOCAL_DIR}/include"
    )
    message(STATUS "Using local SDL2_mixer prebuilt from ${SDL2_MIXER_LOCAL_DIR}")
else()
    find_package(SDL2_mixer REQUIRED)
    message(STATUS "Using find_package SDL2_mixer")
endif()

# SDL2_image (PNG/JPG/etc. decoding for LoadTextureAsset)
if(EXISTS "${SDL_IMAGE_LOCAL_DIR}/CMakeLists.txt")
    add_subdirectory("${SDL_IMAGE_LOCAL_DIR}" EXCLUDE_FROM_ALL)
    message(STATUS "Using local SDL2_image from ${SDL_IMAGE_LOCAL_DIR}")
elseif(EXISTS "${SDL_IMAGE_LOCAL_DIR}/include/SDL_image.h")
    add_library(SDL2_image::SDL2_image SHARED IMPORTED)
    set_target_properties(SDL2_image::SDL2_image PROPERTIES
        IMPORTED_LOCATION "${SDL_IMAGE_LOCAL_DIR}/lib/${ANDROID_ABI}/libSDL2_image.so"
        INTERFACE_INCLUDE_DIRECTORIES "${SDL_IMAGE_LOCAL_DIR}/include"
    )
    message(STATUS "Using local SDL2_image prebuilt from ${SDL_IMAGE_LOCAL_DIR}")
else()
    find_package(SDL2_image REQUIRED)
    message(STATUS "Using find_package SDL2_image")
endif()

if(TARGET SDL2_image::SDL2_image)
    set(SDL_IMAGE_TARGET SDL2_image::SDL2_image)
elseif(TARGET SDL2_image)
    set(SDL_IMAGE_TARGET SDL2_image)
else()
    set(SDL_IMAGE_TARGET SDL2_image)
endif()

add_library(graaleara SHARED
    main.cpp
    steam_stub.cpp
)

target_include_directories(graaleara PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Link against SDL2 and SDL2_mixer targets
# Note: SDL2::SDL2main is NOT needed on Android - we provide our own main()
# entry point (not SDL_main). The Java SDLActivity calls our main() via JNI.
target_link_libraries(graaleara PRIVATE
    SDL2::SDL2
    SDL2_mixer::SDL2_mixer
    ${SDL_IMAGE_TARGET}
    android
    log
    m
    dl
    z
)

# Ensure libsteam_api is not linked on Android; provide the stub.
# The game code calls SteamAPI_* which resolve to steam_stub.cpp.
target_compile_definitions(graaleara PRIVATE
    GRAAL_OFFLINE_STUB=1
    ANDROID=1
)

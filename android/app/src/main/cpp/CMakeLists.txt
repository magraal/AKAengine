cmake_minimum_required(VERSION 3.22.1)
project(graaleara LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# SDL2 and SDL2_mixer can be provided in two ways:
# 1. As prebuilt libraries in android/app/src/main/cpp/SDL2 and SDL2_mixer (downloaded by CI)
# 2. Via find_package if installed in NDK/sysroot

# First, check for local SDL2 source
set(SDL2_LOCAL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/SDL2")
set(SDL2_MIXER_LOCAL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/SDL2_mixer")
set(SDL_IMAGE_LOCAL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/SDL2_image")

if(EXISTS "${SDL2_LOCAL_DIR}/CMakeLists.txt")
    # SDL2 source tree - build it as subdirectory
    add_subdirectory("${SDL2_LOCAL_DIR}" EXCLUDE_FROM_ALL)
    message(STATUS "Building SDL2 from source in ${SDL2_LOCAL_DIR}")
    set(SDL2_TARGET SDL2)
else()
    find_package(SDL2 REQUIRED)
    message(STATUS "Using find_package SDL2")
endif()

# SDL2_mixer (build from source)
if(EXISTS "${SDL2_MIXER_LOCAL_DIR}/CMakeLists.txt")
    add_subdirectory("${SDL2_MIXER_LOCAL_DIR}" EXCLUDE_FROM_ALL)
    message(STATUS "Building SDL2_mixer from source")
else()
    find_package(SDL2_mixer REQUIRED)
    message(STATUS "Using find_package SDL2_mixer")
endif()

# SDL2_image (PNG/JPG/etc. decoding for LoadTextureAsset)
if(EXISTS "${SDL_IMAGE_LOCAL_DIR}/CMakeLists.txt")
    add_subdirectory("${SDL_IMAGE_LOCAL_DIR}" EXCLUDE_FROM_ALL)
    message(STATUS "Building SDL2_image from source")
else()
    find_package(SDL2_image REQUIRED)
    message(STATUS "Using find_package SDL2_image")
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
    SDL2
    SDL2_mixer
    SDL2_image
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

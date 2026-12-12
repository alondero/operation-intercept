cmake_minimum_required(VERSION 3.16)
project(OperationIntercept CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── SDL2 ─────────────────────────────────────────────────────────────────────
find_package(SDL2 REQUIRED)

# ── SDL2_mixer (audio) ────────────────────────────────────────────────────────
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2_MIXER SDL2_mixer)
if(NOT SDL2_MIXER_FOUND)
    message(WARNING "SDL2_mixer not found. Audio playback will be disabled. "
            "To enable: sudo apt-get install libsdl2-mixer-dev")
endif()

# ── Pomme (Mac Toolbox shim) ──────────────────────────────────────────────────
# Pomme: Mac Toolbox shim library. Defaults to sibling Pomme/ directory.
if(NOT DEFINED POMME_DIR)
    set(POMME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Pomme")
endif()
if(EXISTS "${POMME_DIR}/CMakeLists.txt")
    # Disable Pomme subsystems that require SDL3 (we use SDL2)
    set(POMME_NO_INPUT ON CACHE BOOL "" FORCE)
    set(POMME_NO_SOUND_MIXER ON CACHE BOOL "" FORCE)
    add_subdirectory(${POMME_DIR} pomme_build)
else()
    message(FATAL_ERROR "Pomme not found at ${POMME_DIR}. "
            "Pomme is vendored as tracked source; restore the checkout's Pomme directory.")
endif()

# ── Game sources ──────────────────────────────────────────────────────────────
set(GAME_SOURCES
    mac_compat.cpp
    main.cpp
    seg1.cpp
    seg2.cpp
    seg4.cpp
    seg5.cpp
    seg7.cpp
    seg8.cpp
    texture_manager.cpp
)

add_executable(OperationIntercept ${GAME_SOURCES})

target_include_directories(OperationIntercept PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${SDL2_INCLUDE_DIRS}
)
if(SDL2_MIXER_FOUND)
    target_include_directories(OperationIntercept PRIVATE ${SDL2_MIXER_INCLUDE_DIRS})
    target_compile_definitions(OperationIntercept PRIVATE HAVE_SDL2_MIXER=1)
else()
    target_compile_definitions(OperationIntercept PRIVATE HAVE_SDL2_MIXER=0)
endif()

# ── SDL2main whole-archive fix (MinGW) ──────────────────────────────────────
# SDL2main contains WinMain but the linker discards it unless forced through
# --whole-archive since nothing in our code references it directly.
if(WIN32)
  target_link_options(OperationIntercept PRIVATE
    "-Wl,--whole-archive" "$<TARGET_FILE:SDL2::SDL2main>"
    "-Wl,--no-whole-archive")
endif()

target_link_libraries(OperationIntercept PRIVATE
    SDL2::SDL2
    SDL2::SDL2main
    Pomme
)
if(SDL2_MIXER_FOUND)
    target_link_libraries(OperationIntercept PRIVATE ${SDL2_MIXER_LIBRARIES})
endif()

# ── Windows-specific ──────────────────────────────────────────────────────────
if(WIN32)
    # Use WinMain on Windows
    set_target_properties(OperationIntercept PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

# ── Assets ───────────────────────────────────────────────────────────────────
# Copy assets next to the executable
add_custom_command(TARGET OperationIntercept POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/../assets $<TARGET_FILE_DIR:OperationIntercept>/assets
    COMMENT "Copying game assets"
)

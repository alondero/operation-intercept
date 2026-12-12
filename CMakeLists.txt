cmake_minimum_required(VERSION 3.21)
# Production cross-platform build of the machine-lifted Operation Intercept
# runtime. This project is independent of the legacy hand-translated port in
# src/CMakeLists.txt (which builds against Pomme); it compiles the
# emulator-verified machine-lifted game plus its narrow documented host layer.
project(OperationInterceptLifted CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(SDL2 REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

# ── Generated machine-lifted sources ─────────────────────────────────────────
# scripts/lift68k.py translates the original CODE resources into C++ ahead of
# time. Regenerate whenever the lifter, the disassembly inventory, or the CODE
# resources change. Plain (non-full-flags) generation matches scripts/lifted_run.py.
set(LIFTED_GEN_DIR ${CMAKE_BINARY_DIR}/lifted_gen)
file(MAKE_DIRECTORY ${LIFTED_GEN_DIR})
set(LIFTED_SEGMENTS 1 2 4 5 7 8)
set(LIFTED_GENERATED ${LIFTED_GEN_DIR}/lifted.h ${LIFTED_GEN_DIR}/lifted_dispatch.cpp)
foreach(seg ${LIFTED_SEGMENTS})
    list(APPEND LIFTED_GENERATED ${LIFTED_GEN_DIR}/lifted_seg${seg}.cpp)
endforeach()

file(GLOB CODE_RESOURCES ${CMAKE_SOURCE_DIR}/resources/code/CODE_*.bin)
add_custom_command(
    OUTPUT ${LIFTED_GENERATED}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/lift68k.py gen --out ${LIFTED_GEN_DIR}
    DEPENDS
        ${CMAKE_SOURCE_DIR}/scripts/lift68k.py
        ${CMAKE_SOURCE_DIR}/disassembly/instructions.json
        ${CMAKE_SOURCE_DIR}/disassembly/functions.json
        ${CMAKE_SOURCE_DIR}/resources/code/CODE_0_jumptable.json
        ${CODE_RESOURCES}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Generating machine-lifted C++ from original CODE resources"
    VERBATIM
)
add_custom_target(lifted_gen_target DEPENDS ${LIFTED_GENERATED})

# ── Production executable ────────────────────────────────────────────────────
# M68K_INSTRUMENT is not test scaffolding: the per-instruction tick hook is the
# host's timing integration mechanism (frame boundaries drive video/input
# pacing, the virtual clock, VBL and sound servicing). It must stay enabled.
add_executable(OperationIntercept
    ${LIFTED_GENERATED}
    ${CMAKE_SOURCE_DIR}/src/lifted/lifted_host.cpp
)
add_dependencies(OperationIntercept lifted_gen_target)

target_include_directories(OperationIntercept PRIVATE
    ${LIFTED_GEN_DIR}
    ${CMAKE_SOURCE_DIR}/src/lifted
    ${SDL2_INCLUDE_DIRS}
)
target_compile_definitions(OperationIntercept PRIVATE M68K_INSTRUMENT)
# Generated machine translation is voluminous and warning-noisy by design.
target_compile_options(OperationIntercept PRIVATE -w)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(OperationIntercept PRIVATE -O2)
endif()

if(WIN32)
    # The host defines SDL_MAIN_HANDLED for the test harness and provides its
    # own WinMain shim under OI_WINDOWS_GUI_APP, so SDL2main is not linked.
    target_compile_definitions(OperationIntercept PRIVATE OI_WINDOWS_GUI_APP)
    target_link_libraries(OperationIntercept PRIVATE SDL2::SDL2)
    set_target_properties(OperationIntercept PROPERTIES WIN32_EXECUTABLE TRUE)
else()
    target_link_libraries(OperationIntercept PRIVATE SDL2::SDL2)
    # Static C++ runtime: libstdc++/libgcc versions diverge across distros far
    # more than glibc, and static linking them is the standard portable-game
    # practice. glibc stays dynamic (SDL driver loading requires it).
    target_link_options(OperationIntercept PRIVATE -static-libstdc++ -static-libgcc)
    # Bundled shared libraries sit next to the executable in the package.
    set_target_properties(OperationIntercept PROPERTIES
        BUILD_RPATH "$ORIGIN"
        INSTALL_RPATH "$ORIGIN")
endif()

# ── Runtime data next to the executable ──────────────────────────────────────
# The host resolves resources/code and assets/mac relative to the executable
# when the working directory does not provide them.
add_custom_command(TARGET OperationIntercept POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/resources/code $<TARGET_FILE_DIR:OperationIntercept>/resources/code
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/assets/mac $<TARGET_FILE_DIR:OperationIntercept>/assets/mac
    COMMENT "Staging runtime data files"
)

if(WIN32)
    # A fresh build must launch without the toolchain bin directory on
    # PATH (verified 2026-12-12: unstaged builds die with
    # STATUS_DLL_NOT_FOUND). Stage SDL2 and C/C++ runtime DLLs next to
    # the executable at build time.
    add_custom_command(TARGET OperationIntercept POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:OperationIntercept> $<TARGET_FILE_DIR:OperationIntercept>
        COMMENT "Staging Windows runtime DLLs")
endif()

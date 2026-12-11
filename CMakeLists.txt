cmake_minimum_required(VERSION 3.21)
project(Ignis VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Emit compile_commands.json for clangd / IDE tooling
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# Git submodules
# ---------------------------------------------------------------------------
set(IGNIS_SDL_SUBMODULE_MARKER
    "${CMAKE_CURRENT_SOURCE_DIR}/deps/SDL/CMakeLists.txt")
set(IGNIS_VMA_SUBMODULE_MARKER
    "${CMAKE_CURRENT_SOURCE_DIR}/deps/VulkanMemoryAllocator/CMakeLists.txt")
set(IGNIS_VMA_HEADER_MARKER
    "${CMAKE_CURRENT_SOURCE_DIR}/deps/VulkanMemoryAllocator/include/vk_mem_alloc.h")

if(NOT EXISTS "${IGNIS_SDL_SUBMODULE_MARKER}"
   OR NOT EXISTS "${IGNIS_VMA_SUBMODULE_MARKER}"
   OR NOT EXISTS "${IGNIS_VMA_HEADER_MARKER}")
    message(FATAL_ERROR
        "Required git submodules under deps/ are missing or empty "
        "(deps/SDL, deps/VulkanMemoryAllocator).\n"
        "Fetch them with:\n"
        "    git submodule update --init --recursive")
endif()

# ---------------------------------------------------------------------------
# Vulkan SDK (system dependency only — headers, loader, glslc)
# ---------------------------------------------------------------------------
find_package(Vulkan REQUIRED)

# ---------------------------------------------------------------------------
# SDL3 (git submodule)
# ---------------------------------------------------------------------------
set(SDL_SHARED ON CACHE BOOL "Build SDL as shared library" FORCE)
set(SDL_STATIC OFF CACHE BOOL "Build SDL as static library" FORCE)
set(SDL_TESTS OFF CACHE BOOL "Build SDL tests" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "Build SDL examples" FORCE)
add_subdirectory(deps/SDL)

# ---------------------------------------------------------------------------
# VulkanMemoryAllocator (git submodule)
# ---------------------------------------------------------------------------
add_subdirectory(deps/VulkanMemoryAllocator)

# ---------------------------------------------------------------------------
# Shader compilation (glslc -> SPIR-V)
# ---------------------------------------------------------------------------
include(cmake/shaders.cmake)

# ---------------------------------------------------------------------------
# Ignis source
# ---------------------------------------------------------------------------
add_subdirectory(src)

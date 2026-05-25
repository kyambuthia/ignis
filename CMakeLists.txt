cmake_minimum_required(VERSION 3.21)
project(Ignis VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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

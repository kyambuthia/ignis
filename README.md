# Ignis

A Vulkan renderer written in C++20.

## Dependencies

All project dependencies are git submodules under `deps/`:

- [SDL3](https://github.com/libsdl-org/SDL) — windowing, input, Vulkan surface creation
- [VulkanMemoryAllocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) — GPU memory allocation

Vulkan SDK (headers, loader, `glslc`, validation layers) is the only system dependency.

## Setup

```sh
git clone --recurse-submodules <repo-url>
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

## Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

## Run

```sh
./build/ignis
```

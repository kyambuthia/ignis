# Ignis

A Vulkan renderer written in C++20.

## Dependencies

Third-party code is vendored as git submodules under `deps/`:

- [SDL3](https://github.com/libsdl-org/SDL) — windowing, input, Vulkan surface creation
- [VulkanMemoryAllocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) — GPU memory allocation

System requirements: a C++20 compiler, CMake 3.21+, Vulkan loader and headers, and `glslc`.

## Prerequisites (Debian/Ubuntu)

```sh
sudo apt install -y build-essential cmake ninja-build git \
  libvulkan-dev glslc vulkan-validationlayers vulkan-tools \
  libx11-dev libxext-dev libxrandr-dev libxi-dev libxcursor-dev libxfixes-dev \
  libxtst-dev libxkbcommon-x11-dev libxss-dev \
  libwayland-dev libxkbcommon-dev wayland-protocols \
  libasound2-dev libpulse-dev libudev-dev
```

`vulkan-tools` is optional but handy (`vulkaninfo`). Vulkan 1.3+ is recommended; loader/device version negotiation is automatic.

## Clone

```sh
git clone --recurse-submodules <repo-url>
cd ignis
```

If the repository was cloned without submodules, fetch them:

```sh
git submodule update --init --recursive
```

## Hook setup

Enable the Conventional Commit message check (once per clone):

```sh
git config core.hooksPath .githooks
```

Subjects must follow `type(scope): summary`; see `.gitmessage` for the full template.

## Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Use `-DCMAKE_BUILD_TYPE=Debug` for a debug build. Shaders are compiled to SPIR-V during the build.

## Run

```sh
./build/src/ignis
```

Press `Esc` or close the window to quit.

On success the window shows a single orange triangle on a black background.

## Headless verification (optional)

For machines without a GPU, software rendering through Mesa lavapipe and Xvfb:

```sh
sudo apt install -y xvfb mesa-vulkan-drivers
./tools/headless-smoke.sh
```

The script starts `Xvfb`, runs `build/src/ignis` under `SDL_VIDEODRIVER=x11`, and selects lavapipe with `VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json`.

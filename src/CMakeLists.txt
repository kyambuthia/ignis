add_executable(ignis
    main.cpp
    renderer.cpp
    water_sim.cpp
    boat_mesh.cpp
    banner_tex.cpp
)

target_link_libraries(ignis PRIVATE
    Vulkan::Vulkan
    SDL3::SDL3
    GPUOpen::VulkanMemoryAllocator
)

# Vulkan-Hpp: use dynamic dispatch loader (needed for extension functions)
# Shader output directory (used at runtime to load SPIR-V)
target_compile_definitions(ignis PRIVATE
    VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1
    SHADER_DIR="${CMAKE_BINARY_DIR}/shaders/"
)

# Build the shaders aggregate target (defined in cmake/shaders.cmake) before
# ignis compiles, so the .spv files exist when the executable links and runs.
if(TARGET shaders)
    add_dependencies(ignis shaders)
else()
    message(FATAL_ERROR "shaders target is missing; include(cmake/shaders.cmake) before add_subdirectory(src)")
endif()

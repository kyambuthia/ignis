add_executable(ignis
    main.cpp
    renderer.cpp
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

# Required for shaders target — ensures shaders compile before the executable links
add_dependencies(ignis shaders)

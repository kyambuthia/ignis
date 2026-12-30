#pragma once

#include <vulkan/vulkan.hpp>
#include <vk_mem_alloc.h>
#include <SDL3/SDL.h>
#include <vector>
#include <string>
#include <optional>
#include <cstdint>

#include "math3d.hpp"
#include "boat_mesh.hpp"

class WaterSim;

struct WaterPushConstants {
    Mat4  viewProj;
    float cursorInfo[4]; // xy = cursorUV, z = brushRadius, w = cursorMode
    float params[4];     // x = time, y = gridW, z = gridH, w = heightScale
};

struct SkyPushConstants {
    Mat4 invViewProj;
};

struct ParticlePushConstants {
    Mat4  viewProj;
    float camRight[4];
    float camUp[4];
};

struct ParticleVertex {
    float pos[3];
    float size;
    float alpha;
};

struct MeshPushConstants {
    Mat4 viewProj;
    Mat4 model;
};

struct QueueFamilyIndices {
    std::optional<uint32_t> graphics;
    std::optional<uint32_t> present;

    bool isComplete() const { return graphics.has_value() && present.has_value(); }
};

struct SwapchainSupport {
    vk::SurfaceCapabilitiesKHR        capabilities;
    std::vector<vk::SurfaceFormatKHR> formats;
    std::vector<vk::PresentModeKHR>   presentModes;
};

// ---------------------------------------------------------------------------
// Renderer — owns all Vulkan state for a single window + swapchain.
// ---------------------------------------------------------------------------
class Renderer {
public:
    void init(SDL_Window* window, uint32_t width, uint32_t height);
    bool draw(const WaterSim& sim,
              const WaterPushConstants& waterPush,
              const Mat4& boatModel,
              const Mat4& buoyModel,
              const Mat4& bargeModel,
              const Mat4& gantryModel,
              const Vec3& camRight,
              const Vec3& camUp);
    void destroy();

    void requestResize();

private:
    struct FieldFrame {
        vk::Buffer    stagingBuffer;
        VmaAllocation stagingAlloc = nullptr;
        void*         mapped = nullptr;
        vk::Image     image;
        VmaAllocation imageAlloc = nullptr;
        vk::ImageView imageView;
        bool          layoutInitialized = false;
        vk::Buffer    particleBuffer;
        VmaAllocation particleAlloc = nullptr;
        void*         particleMapped = nullptr;
    };

    struct GpuMesh {
        vk::Buffer    vertexBuffer;
        VmaAllocation vertexAlloc = nullptr;
        vk::Buffer    indexBuffer;
        VmaAllocation indexAlloc = nullptr;
        uint32_t      indexCount = 0;
    };

    // --- init sub-steps ---
    void createInstance();
    void setupDebugMessenger();
    void createSurface(SDL_Window* window);
    void pickPhysicalDevice();
    void createLogicalDevice();
    void createAllocator();
    void createSwapchain(uint32_t width, uint32_t height,
                         vk::SwapchainKHR oldSwapchain = nullptr);
    void createImageViews();
    void createDepthResources();
    void createRenderPass();
    void createDescriptorSetLayout();
    void createFieldResources();
    void createDescriptorPoolAndSets();
    void createBannerTexture();
    void createMeshResources();
    void createGraphicsPipelines();
    void createFramebuffers();
    void createCommandPool();
    void createCommandBuffers();
    void createSyncObjects();
    void createRenderFinishedSemaphores();

    // --- helpers ---
    GpuMesh                  uploadMesh(const MeshData& data);
    void                     destroyMesh(GpuMesh& mesh);
    vk::ShaderModule         createShaderModule(const std::vector<uint8_t>& code);
    std::vector<uint8_t>     readShaderFile(const std::string& filename);
    QueueFamilyIndices       findQueueFamilies(vk::PhysicalDevice device) const;
    SwapchainSupport         querySwapchainSupport(vk::PhysicalDevice device) const;
    bool                     isDeviceSuitable(vk::PhysicalDevice device) const;
    vk::SurfaceFormatKHR     chooseSwapSurfaceFormat(const std::vector<vk::SurfaceFormatKHR>& available) const;
    vk::PresentModeKHR       chooseSwapPresentMode(const std::vector<vk::PresentModeKHR>& available) const;
    vk::Extent2D             chooseSwapExtent(const vk::SurfaceCapabilitiesKHR& caps, uint32_t width, uint32_t height) const;
    void                     recordCommandBuffer(vk::CommandBuffer cmd, uint32_t imageIndex,
                                                 const WaterPushConstants& waterPush,
                                                 const Mat4& boatModel,
                                                 const Mat4& buoyModel,
                                                 const Mat4& bargeModel,
                                                 const Mat4& gantryModel,
                                                 const Vec3& camRight,
                                                 const Vec3& camUp,
                                                 uint32_t particleCount);
    void                     cleanupSwapchain();
    void                     recreateSwapchain();

    static VKAPI_ATTR vk::Bool32 VKAPI_CALL debugCallback(
        vk::DebugUtilsMessageSeverityFlagBitsEXT      severity,
        vk::DebugUtilsMessageTypeFlagsEXT             type,
        const vk::DebugUtilsMessengerCallbackDataEXT* data,
        void*                                         userData);

    bool     debugUtilsEnabled = false;
    uint32_t vulkanApiVersion  = VK_API_VERSION_1_0;

    SDL_Window*                window = nullptr;
    vk::Instance               instance;
    vk::DebugUtilsMessengerEXT debugMessenger;
    vk::PhysicalDevice         physicalDevice;
    vk::Device                 device;
    vk::Queue                  graphicsQueue;
    vk::Queue                  presentQueue;
    vk::SurfaceKHR             surface;
    VmaAllocator               allocator = nullptr;

    // swapchain + depth
    vk::SwapchainKHR               swapchain;
    std::vector<vk::Image>         swapchainImages;
    vk::Format                     swapchainImageFormat = vk::Format::eB8G8R8A8Srgb;
    vk::Extent2D                   swapchainExtent;
    std::vector<vk::ImageView>     swapchainImageViews;

    vk::Image                      depthImage;
    VmaAllocation                  depthAlloc = nullptr;
    vk::ImageView                  depthImageView;

    // descriptors & field texture
    vk::DescriptorSetLayout        descriptorSetLayout;
    vk::DescriptorPool             descriptorPool;
    std::vector<vk::DescriptorSet> descriptorSets;
    vk::Sampler                    fieldSampler;
    std::vector<FieldFrame>        fieldFrames;

    // meshes
    GpuMesh                        boatMesh;
    GpuMesh                        buoyMesh;
    GpuMesh                        bargeMesh;
    GpuMesh                        gantryMesh;
    vk::Image                      bannerImage;
    VmaAllocation                  bannerAlloc = nullptr;
    vk::ImageView                  bannerImageView;
    vk::DescriptorSet              bannerDescriptorSet;

    // pipelines
    vk::RenderPass                 renderPass;
    vk::PipelineLayout             waterPipelineLayout;
    vk::Pipeline                   waterPipeline;
    vk::PipelineLayout             meshPipelineLayout;
    vk::Pipeline                   meshPipeline;
    vk::PipelineLayout             skyPipelineLayout;
    vk::Pipeline                   skyPipeline;
    vk::PipelineLayout             particlePipelineLayout;
    vk::Pipeline                   particlePipeline;
    std::vector<vk::Framebuffer>   framebuffers;

    // commands
    vk::CommandPool                commandPool;
    std::vector<vk::CommandBuffer> commandBuffers;

    // synchronisation
    std::vector<vk::Semaphore>     imageAvailableSemaphores;
    std::vector<vk::Semaphore>     renderFinishedSemaphores;
    std::vector<vk::Fence>         inFlightFences;

    static constexpr int           MAX_FRAMES_IN_FLIGHT = 2;
    uint32_t                       currentFrame = 0;
    bool                           framebufferResized = false;
};

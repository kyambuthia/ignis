#pragma once

#include <vulkan/vulkan.hpp>
#include <SDL3/SDL.h>
#include <vector>
#include <string>
#include <optional>
#include <cstdint>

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
    bool draw();   // returns false only when the device is lost / unrecoverable
    void destroy();

    // Window layer reports a pixel-size change; draw() rebuilds the swapchain.
    void requestResize();

private:
    // --- init sub-steps ---
    void createInstance();
    void setupDebugMessenger();
    void createSurface(SDL_Window* window);
    void pickPhysicalDevice();
    void createLogicalDevice();
    void createSwapchain(uint32_t width, uint32_t height,
                         vk::SwapchainKHR oldSwapchain = nullptr);
    void createImageViews();
    void createRenderPass();
    void createGraphicsPipeline();
    void createFramebuffers();
    void createCommandPool();
    void createCommandBuffers();
    void createSyncObjects();
    void createRenderFinishedSemaphores();

    // --- helpers ---
    vk::ShaderModule         createShaderModule(const std::vector<uint8_t>& code);
    std::vector<uint8_t>     readFile(const std::string& path);
    QueueFamilyIndices       findQueueFamilies(vk::PhysicalDevice device) const;
    SwapchainSupport         querySwapchainSupport(vk::PhysicalDevice device) const;
    bool                     isDeviceSuitable(vk::PhysicalDevice device) const;
    vk::SurfaceFormatKHR     chooseSwapSurfaceFormat(const std::vector<vk::SurfaceFormatKHR>& available) const;
    vk::PresentModeKHR       chooseSwapPresentMode(const std::vector<vk::PresentModeKHR>& available) const;
    vk::Extent2D             chooseSwapExtent(const vk::SurfaceCapabilitiesKHR& caps, uint32_t width, uint32_t height) const;
    void                     recordCommandBuffer(vk::CommandBuffer cmd, uint32_t imageIndex);
    void                     cleanupSwapchain();
    void                     recreateSwapchain();

    // --- debug ---
    static VKAPI_ATTR vk::Bool32 VKAPI_CALL debugCallback(
        vk::DebugUtilsMessageSeverityFlagBitsEXT      severity,
        vk::DebugUtilsMessageTypeFlagsEXT             type,
        const vk::DebugUtilsMessengerCallbackDataEXT* data,
        void*                                         userData);

    // Set once the instance extension list has been inspected (Debug builds only).
    bool debugUtilsEnabled = false;

    // ── Vulkan handles ──────────────────────────────────────────────────

    SDL_Window*                window = nullptr;
    vk::Instance               instance;
    vk::DebugUtilsMessengerEXT debugMessenger;
    vk::PhysicalDevice         physicalDevice;
    vk::Device                 device;
    vk::Queue                  graphicsQueue;
    vk::Queue                  presentQueue;
    vk::SurfaceKHR             surface;

    // swapchain
    vk::SwapchainKHR               swapchain;
    std::vector<vk::Image>         swapchainImages;
    vk::Format                     swapchainImageFormat = vk::Format::eB8G8R8A8Srgb;
    vk::Extent2D                   swapchainExtent;
    std::vector<vk::ImageView>     swapchainImageViews;

    // pipeline
    vk::RenderPass              renderPass;
    vk::PipelineLayout          pipelineLayout;
    vk::Pipeline                graphicsPipeline;
    std::vector<vk::Framebuffer>framebuffers;

    // commands
    vk::CommandPool              commandPool;
    std::vector<vk::CommandBuffer> commandBuffers;

    // synchronisation
    std::vector<vk::Semaphore>  imageAvailableSemaphores;
    std::vector<vk::Semaphore>  renderFinishedSemaphores;
    std::vector<vk::Fence>      inFlightFences;

    static constexpr int        MAX_FRAMES_IN_FLIGHT = 2;
    uint32_t                    currentFrame = 0;
    bool                        framebufferResized = false;
};

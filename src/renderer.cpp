#include "renderer.hpp"

#include <fstream>
#include <set>
#include <cstring>
#include <cstdlib>
#include <stdexcept>
#include <iostream>
#include <algorithm>
#include <SDL3/SDL_vulkan.h>

// ---------------------------------------------------------------------------
// Vulkan-Hpp dynamic dispatch — provide the storage definition in this TU.
// The macro expands to the full namespace block with the definition.
// ---------------------------------------------------------------------------
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

namespace {
// Highest core API version these headers know about — the ceiling we ask for.
constexpr uint32_t kIgnisApiVersion = VK_API_VERSION_1_4;
}

// ---------------------------------------------------------------------------
// Debug messenger
// ---------------------------------------------------------------------------
VKAPI_ATTR vk::Bool32 VKAPI_CALL
Renderer::debugCallback(vk::DebugUtilsMessageSeverityFlagBitsEXT      severity,
                        vk::DebugUtilsMessageTypeFlagsEXT             /* type */,
                        const vk::DebugUtilsMessengerCallbackDataEXT* data,
                        void*                                         /* userData */)
{
    const char* label = "INFO";
    if (severity & vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning) label = "WARN";
    if (severity & vk::DebugUtilsMessageSeverityFlagBitsEXT::eError)   label = "ERROR";

    std::cerr << "[Vulkan " << label << "] " << data->pMessage << std::endl;
    return VK_FALSE;
}

// ───────────────────────────────────────────────────────────────────────────
// Init
// ───────────────────────────────────────────────────────────────────────────

void Renderer::init(SDL_Window* window, uint32_t width, uint32_t height)
{
    // Remember the window so the swapchain can follow its pixel size.
    this->window = window;

    // 1.  Load Vulkan function pointers (linked against libvulkan.so)
    VULKAN_HPP_DEFAULT_DISPATCHER.init(vkGetInstanceProcAddr);

    // 2.  Instance
    createInstance();
    VULKAN_HPP_DEFAULT_DISPATCHER.init(instance);

    // 3.  Debug messenger (after instance extensions are loaded)
    setupDebugMessenger();

    // 4.  Surface
    createSurface(window);

    // 5.  Physical device
    pickPhysicalDevice();

    // 6.  Logical device
    createLogicalDevice();
    VULKAN_HPP_DEFAULT_DISPATCHER.init(device);

    // 7.  Swapchain + friends
    createSwapchain(width, height);
    createImageViews();
    createRenderPass();
    createGraphicsPipeline();
    createFramebuffers();
    createCommandPool();
    createCommandBuffers();
    createSyncObjects();
}

// ───────────────────────────────────────────────────────────────────────────
// 1. Instance
// ───────────────────────────────────────────────────────────────────────────

void Renderer::createInstance()
{
    // --- API version ---
    // Request what the loader reports, capped at what we are built against.
    // vkEnumerateInstanceVersion only exists on loaders >= 1.1, so probe the raw
    // entry point first and stay on 1.0 rather than throwing on old loaders.
    uint32_t apiVersion = VK_API_VERSION_1_0;
    if (vkGetInstanceProcAddr(nullptr, "vkEnumerateInstanceVersion") != nullptr) {
        uint32_t loaderVersion = vk::enumerateInstanceVersion();
        if (loaderVersion != 0)
            apiVersion = std::min(loaderVersion, kIgnisApiVersion);
    }

    std::cout << "[Ignis] Using Vulkan API "
              << VK_API_VERSION_MAJOR(apiVersion) << "."
              << VK_API_VERSION_MINOR(apiVersion) << "."
              << VK_API_VERSION_PATCH(apiVersion) << std::endl;

    // --- Validation layers ---
    const char* validationLayer = "VK_LAYER_KHRONOS_validation";

    std::vector<const char*> enabledLayers;
#ifndef NDEBUG
    // Check availability
    auto availableLayers = vk::enumerateInstanceLayerProperties();
    bool found = false;
    for (auto& layer : availableLayers) {
        if (std::strcmp(layer.layerName, validationLayer) == 0) {
            found = true;
            break;
        }
    }
    if (found) {
        enabledLayers.push_back(validationLayer);
        std::cout << "[Ignis] Validation layer enabled." << std::endl;
    } else {
        std::cout << "[Ignis] Validation layer not found — skipping." << std::endl;
    }
#endif

    // --- Extensions (SDL surface + debug utils) ---
    uint32_t sdlExtCount = 0;
    const char* const* sdlExtensions = SDL_Vulkan_GetInstanceExtensions(&sdlExtCount);
    std::vector<const char*> extensions(sdlExtensions, sdlExtensions + sdlExtCount);

#ifndef NDEBUG
    // Only ask for debug utils when the loader actually advertises it, so the
    // instance is still created on minimal loader builds.
    for (const auto& ext : vk::enumerateInstanceExtensionProperties()) {
        if (std::strcmp(ext.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0) {
            debugUtilsEnabled = true;
            break;
        }
    }
    if (debugUtilsEnabled) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    } else {
        std::cout << "[Ignis] " VK_EXT_DEBUG_UTILS_EXTENSION_NAME
                  << " not advertised — debug messenger disabled." << std::endl;
    }
#endif

    // --- App info ---
    vk::ApplicationInfo appInfo("Ignis", VK_MAKE_VERSION(0, 1, 0),
                                "Ignis Engine", VK_MAKE_VERSION(0, 1, 0),
                                 apiVersion);

    vk::InstanceCreateInfo createInfo({}, &appInfo,
                                      enabledLayers.size(), enabledLayers.data(),
                                      extensions.size(), extensions.data());

    instance = vk::createInstance(createInfo);
    std::cout << "[Ignis] Vulkan instance created." << std::endl;
}

// ───────────────────────────────────────────────────────────────────────────
// 2. Debug messenger
// ───────────────────────────────────────────────────────────────────────────

void Renderer::setupDebugMessenger()
{
#ifndef NDEBUG
    if (!debugUtilsEnabled) return;   // already reported in createInstance()

    vk::DebugUtilsMessengerCreateInfoEXT msgInfo(
        {},
        vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
        vk::DebugUtilsMessageSeverityFlagBitsEXT::eError,
        vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral |
        vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation |
        vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance,
        reinterpret_cast<vk::PFN_DebugUtilsMessengerCallbackEXT>(&Renderer::debugCallback),
        nullptr);

    debugMessenger = instance.createDebugUtilsMessengerEXT(msgInfo);
#endif
}

// ───────────────────────────────────────────────────────────────────────────
// 3. Surface
// ───────────────────────────────────────────────────────────────────────────

void Renderer::createSurface(SDL_Window* window)
{
    VkSurfaceKHR rawSurface;
    if (!SDL_Vulkan_CreateSurface(window, instance, nullptr, &rawSurface)) {
        throw std::runtime_error(std::string("SDL_Vulkan_CreateSurface failed: ") + SDL_GetError());
    }
    surface = vk::SurfaceKHR(rawSurface);
}

// ───────────────────────────────────────────────────────────────────────────
// 4. Physical device
// ───────────────────────────────────────────────────────────────────────────

QueueFamilyIndices Renderer::findQueueFamilies(vk::PhysicalDevice dev) const
{
    QueueFamilyIndices indices;
    auto families = dev.getQueueFamilyProperties();

    for (uint32_t i = 0; i < families.size(); ++i) {
        // First match wins: a later family must not overwrite an index we
        // already recorded, otherwise graphics/present could be split across
        // two families even when one family supports both.
        if (!indices.graphics.has_value() &&
            (families[i].queueFlags & vk::QueueFlagBits::eGraphics))
            indices.graphics = i;

        // Present support is surface-specific and independent of queue flags.
        if (!indices.present.has_value() &&
            dev.getSurfaceSupportKHR(i, surface))
            indices.present = i;

        if (indices.isComplete()) break;
    }
    return indices;
}

SwapchainSupport Renderer::querySwapchainSupport(vk::PhysicalDevice dev) const
{
    SwapchainSupport support;
    support.capabilities = dev.getSurfaceCapabilitiesKHR(surface);
    support.formats      = dev.getSurfaceFormatsKHR(surface);
    support.presentModes = dev.getSurfacePresentModesKHR(surface);
    return support;
}

bool Renderer::isDeviceSuitable(vk::PhysicalDevice dev) const
{
    auto indices = findQueueFamilies(dev);
    if (!indices.isComplete()) return false;

    auto props = dev.getProperties();
    auto features = dev.getFeatures();

    // We need samplerAnisotropy for future use, not strictly required now
    (void)features;

    // Must support at least one swapchain format + present mode
    auto support = querySwapchainSupport(dev);
    if (support.formats.empty() || support.presentModes.empty()) return false;

    std::cout << "[Ignis] Picked GPU: " << props.deviceName
              << " (type: " << vk::to_string(props.deviceType) << ")" << std::endl;

    return true;
}

void Renderer::pickPhysicalDevice()
{
    auto devices = instance.enumeratePhysicalDevices();
    if (devices.empty())
        throw std::runtime_error("No Vulkan-capable GPU found.");

    // Prefer discrete GPU
    for (auto& dev : devices) {
        if (dev.getProperties().deviceType == vk::PhysicalDeviceType::eDiscreteGpu &&
            isDeviceSuitable(dev)) {
            physicalDevice = dev;
            return;
        }
    }

    // Fall back to any suitable device
    for (auto& dev : devices) {
        if (isDeviceSuitable(dev)) {
            physicalDevice = dev;
            return;
        }
    }

    throw std::runtime_error("No suitable GPU found.");
}

// ───────────────────────────────────────────────────────────────────────────
// 5. Logical device
// ───────────────────────────────────────────────────────────────────────────

void Renderer::createLogicalDevice()
{
    auto indices = findQueueFamilies(physicalDevice);

    // Use a set to handle the case where graphics == present
    std::set<uint32_t> uniqueFamilies = { indices.graphics.value(), indices.present.value() };
    float queuePriority = 1.0f;

    std::vector<vk::DeviceQueueCreateInfo> queueInfos;
    for (uint32_t family : uniqueFamilies) {
        queueInfos.push_back(vk::DeviceQueueCreateInfo({}, family, 1, &queuePriority));
    }

    // Device extensions — swapchain support is mandatory for a presenter.
    std::vector<const char*> deviceExtensions = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };

    auto availableExtensions = physicalDevice.enumerateDeviceExtensionProperties();
    for (const char* required : deviceExtensions) {
        bool supported = false;
        for (const auto& ext : availableExtensions) {
            if (std::strcmp(ext.extensionName, required) == 0) {
                supported = true;
                break;
            }
        }
        if (!supported) {
            throw std::runtime_error(
                "GPU '" + std::string(physicalDevice.getProperties().deviceName) +
                "' does not support required device extension " + required);
        }
    }

    // No optional features are required yet.
    vk::DeviceCreateInfo createInfo({},
                                    queueInfos,
                                    {},             // no layers
                                    deviceExtensions,
                                    nullptr);       // no features

    device = physicalDevice.createDevice(createInfo);

    graphicsQueue = device.getQueue(indices.graphics.value(), 0);
    presentQueue  = device.getQueue(indices.present.value(),  0);

    std::cout << "[Ignis] Logical device created." << std::endl;
}

// ───────────────────────────────────────────────────────────────────────────
// 6. Swapchain
// ───────────────────────────────────────────────────────────────────────────

vk::SurfaceFormatKHR Renderer::chooseSwapSurfaceFormat(
    const std::vector<vk::SurfaceFormatKHR>& available) const
{
    // Callers (querySwapchainSupport / isDeviceSuitable) already reject empty
    // format lists, but never index an empty container if they ever don't.
    if (available.empty())
        throw std::runtime_error("chooseSwapSurfaceFormat: no surface formats available.");

    // 1. Exact preferred pair: 8-bit BGRA sRGB into an sRGB nonlinear surface.
    for (auto& fmt : available) {
        if (fmt.format == vk::Format::eB8G8R8A8Srgb &&
            fmt.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear)
            return fmt;
    }

    // 2. Any other sRGB format, still with an sRGB nonlinear colour space.
    for (auto& fmt : available) {
        if (fmt.colorSpace != vk::ColorSpaceKHR::eSrgbNonlinear) continue;
        switch (fmt.format) {
            case vk::Format::eR8G8B8A8Srgb:
            case vk::Format::eB8G8R8A8Srgb:
            case vk::Format::eA8B8G8R8SrgbPack32:
            case vk::Format::eR8G8B8Srgb:
            case vk::Format::eB8G8R8Srgb:
                return fmt;
            default:
                break;
        }
    }

    // 3. Any format that at least presents through an sRGB nonlinear space,
    //    even if the format itself is linear.
    for (auto& fmt : available) {
        if (fmt.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear)
            return fmt;
    }

    // 4. Nothing preferred is offered — take what the surface reports first.
    return available.front();
}

vk::PresentModeKHR Renderer::chooseSwapPresentMode(
    const std::vector<vk::PresentModeKHR>& available) const
{
    // Prefer Mailbox (triple-buffering, low latency) over FIFO
    for (auto& mode : available) {
        if (mode == vk::PresentModeKHR::eMailbox) return mode;
    }
    return vk::PresentModeKHR::eFifo; // always available
}

vk::Extent2D Renderer::chooseSwapExtent(const vk::SurfaceCapabilitiesKHR& caps,
                                         uint32_t width, uint32_t height) const
{
    // The surface dictates the size (typically when it is exactly window-sized).
    if (caps.currentExtent.width != UINT32_MAX)
        return caps.currentExtent;

    // The surface lets us choose. Vulkan guarantees minImageExtent >= 1x1 but
    // be defensive so the result can never be 0x0. The caller's width/height
    // may be stale (e.g. 800x600) or 0 for a minimised window; clamping to
    // [min, max] turns the 0 case into minImageExtent instead of an illegal
    // 0x0 swapchain.
    const uint32_t minW = std::max(caps.minImageExtent.width,  1u);
    const uint32_t minH = std::max(caps.minImageExtent.height, 1u);
    const uint32_t maxW = std::max(caps.maxImageExtent.width,  minW);
    const uint32_t maxH = std::max(caps.maxImageExtent.height, minH);

    return vk::Extent2D{
        std::clamp(width,  minW, maxW),
        std::clamp(height, minH, maxH),
    };
}

void Renderer::createSwapchain(uint32_t width, uint32_t height,
                               vk::SwapchainKHR oldSwapchain)
{
    auto support = querySwapchainSupport(physicalDevice);
    auto surfaceFormat = chooseSwapSurfaceFormat(support.formats);
    auto presentMode   = chooseSwapPresentMode(support.presentModes);
    auto extent        = chooseSwapExtent(support.capabilities, width, height);

    // Ask for one more image than the minimum so the driver is not forced to
    // wait on the presentation engine, but stay inside the legal range.
    uint32_t imageCount = support.capabilities.minImageCount + 1;
    if (support.capabilities.maxImageCount > 0 && imageCount > support.capabilities.maxImageCount)
        imageCount = support.capabilities.maxImageCount;
    if (imageCount < support.capabilities.minImageCount)
        imageCount = support.capabilities.minImageCount;

    // Composite alpha: only bits reported in supportedCompositeAlpha are legal.
    // Prefer a fully opaque swapchain, then anything else the surface allows.
    static constexpr vk::CompositeAlphaFlagBitsKHR kCompositeAlphaOrder[] = {
        vk::CompositeAlphaFlagBitsKHR::eOpaque,
        vk::CompositeAlphaFlagBitsKHR::ePreMultiplied,
        vk::CompositeAlphaFlagBitsKHR::ePostMultiplied,
        vk::CompositeAlphaFlagBitsKHR::eInherit,
    };
    const VkCompositeAlphaFlagsKHR supportedAlpha =
        static_cast<VkCompositeAlphaFlagsKHR>(support.capabilities.supportedCompositeAlpha);
    vk::CompositeAlphaFlagBitsKHR compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque;
    for (auto candidate : kCompositeAlphaOrder) {
        if (supportedAlpha & static_cast<VkCompositeAlphaFlagsKHR>(candidate)) {
            compositeAlpha = candidate;
            break;
        }
    }

    auto indices = findQueueFamilies(physicalDevice);
    uint32_t families[] = { indices.graphics.value(), indices.present.value() };

    vk::SwapchainCreateInfoKHR createInfo(
        {},
        surface,
        imageCount,
        surfaceFormat.format,
        surfaceFormat.colorSpace,
        extent,
        1,                                 // image array layers
        vk::ImageUsageFlagBits::eColorAttachment);

    if (indices.graphics != indices.present) {
        createInfo.imageSharingMode = vk::SharingMode::eConcurrent;
        createInfo.queueFamilyIndexCount = 2;
        createInfo.pQueueFamilyIndices   = families;
    } else {
        createInfo.imageSharingMode = vk::SharingMode::eExclusive;
    }

    createInfo.preTransform   = support.capabilities.currentTransform;
    createInfo.compositeAlpha = compositeAlpha;
    createInfo.presentMode    = presentMode;
    createInfo.clipped        = VK_TRUE;
    // Hand the retired swapchain to the driver so it can recycle its images
    // instead of allocating a fresh set. Caller destroys the old handle.
    createInfo.oldSwapchain   = oldSwapchain;

    swapchain          = device.createSwapchainKHR(createInfo);
    swapchainImages    = device.getSwapchainImagesKHR(swapchain);
    swapchainImageFormat = surfaceFormat.format;
    swapchainExtent    = extent;

    std::cout << "[Ignis] Swapchain created: " << swapchainImages.size()
              << " images, " << extent.width << "x" << extent.height << std::endl;
}

// ───────────────────────────────────────────────────────────────────────────
// 7. Image views
// ───────────────────────────────────────────────────────────────────────────

void Renderer::createImageViews()
{
    swapchainImageViews.resize(swapchainImages.size());

    for (size_t i = 0; i < swapchainImages.size(); ++i) {
        vk::ImageViewCreateInfo viewInfo(
            {},
            swapchainImages[i],
            vk::ImageViewType::e2D,
            swapchainImageFormat,
            vk::ComponentMapping(),
            vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));

        swapchainImageViews[i] = device.createImageView(viewInfo);
    }
}

// ───────────────────────────────────────────────────────────────────────────
// 8. Render pass
// ───────────────────────────────────────────────────────────────────────────
// Single subpass with one color attachment (cleared to black then drawn on).

void Renderer::createRenderPass()
{
    // Color attachment
    vk::AttachmentDescription colorAttachment(
        {},
        swapchainImageFormat,
        vk::SampleCountFlagBits::e1,
        vk::AttachmentLoadOp::eClear,
        vk::AttachmentStoreOp::eStore,
        vk::AttachmentLoadOp::eDontCare,
        vk::AttachmentStoreOp::eDontCare,
        vk::ImageLayout::eUndefined,                     // initial
        vk::ImageLayout::ePresentSrcKHR);                // final

    vk::AttachmentReference colorRef(0, vk::ImageLayout::eColorAttachmentOptimal);

    vk::SubpassDescription subpass(
        {},
        vk::PipelineBindPoint::eGraphics,
        0, nullptr,          // input attachments
        1, &colorRef,        // color attachments
        nullptr,             // resolve
        nullptr);            // depth/stencil

    // Dependency: wait for color attachment to become available
    vk::SubpassDependency dependency(
        VK_SUBPASS_EXTERNAL,
        0,
        vk::PipelineStageFlagBits::eColorAttachmentOutput,
        vk::PipelineStageFlagBits::eColorAttachmentOutput,
        {},
        vk::AccessFlagBits::eColorAttachmentWrite);

    renderPass = device.createRenderPass(
        vk::RenderPassCreateInfo({}, colorAttachment, subpass, dependency));
}

// ───────────────────────────────────────────────────────────────────────────
// 9. Graphics pipeline
// ───────────────────────────────────────────────────────────────────────────
// Shaders have vertex positions hardcoded via gl_VertexIndex, so no
// vertex-input descriptors are needed.

std::vector<uint8_t> Renderer::readFile(const std::string& path)
{
    std::ifstream file(path, std::ios::ate | std::ios::binary);
    if (!file.is_open())
        throw std::runtime_error("Failed to open shader: " + path);

    size_t size = static_cast<size_t>(file.tellg());
    std::vector<uint8_t> buffer(size);
    file.seekg(0);
    file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(size));
    file.close();
    return buffer;
}

vk::ShaderModule Renderer::createShaderModule(const std::vector<uint8_t>& code)
{
    return device.createShaderModule(
        vk::ShaderModuleCreateInfo({}, code.size(),
                                   reinterpret_cast<const uint32_t*>(code.data())));
}

void Renderer::createGraphicsPipeline()
{
    // Load SPIR-V
    auto vertCode = readFile(SHADER_DIR "triangle.vert.spv");
    auto fragCode = readFile(SHADER_DIR "triangle.frag.spv");

    vk::ShaderModule vertModule = createShaderModule(vertCode);
    vk::ShaderModule fragModule = createShaderModule(fragCode);

    vk::PipelineShaderStageCreateInfo vertStage(
        {}, vk::ShaderStageFlagBits::eVertex, vertModule, "main");
    vk::PipelineShaderStageCreateInfo fragStage(
        {}, vk::ShaderStageFlagBits::eFragment, fragModule, "main");

    vk::PipelineShaderStageCreateInfo stages[] = { vertStage, fragStage };

    // No vertex input (hardcoded in shader)
    vk::PipelineVertexInputStateCreateInfo vertexInput({}, 0, nullptr, 0, nullptr);

    vk::PipelineInputAssemblyStateCreateInfo inputAssembly(
        {}, vk::PrimitiveTopology::eTriangleList, VK_FALSE);

    // Dynamic viewport + scissor
    std::vector<vk::DynamicState> dynamicStates = {
        vk::DynamicState::eViewport,
        vk::DynamicState::eScissor,
    };

    vk::PipelineDynamicStateCreateInfo dynamicState({}, dynamicStates);

    // Dummy viewport + scissor (will be overridden at draw time)
    vk::Viewport viewport(0.0f, 0.0f,
                          static_cast<float>(swapchainExtent.width),
                          static_cast<float>(swapchainExtent.height),
                          0.0f, 1.0f);
    vk::Rect2D scissor({0, 0}, swapchainExtent);

    vk::PipelineViewportStateCreateInfo viewportState({}, viewport, scissor);

    // Rasterizer
    vk::PipelineRasterizationStateCreateInfo rasterizer(
        {},
        VK_FALSE,                    // depthClamp
        VK_FALSE,                    // discard
        vk::PolygonMode::eFill,
        vk::CullModeFlagBits::eBack,
        vk::FrontFace::eClockwise,    // vulkan is Y-down by default
        VK_FALSE, 0.0f, 0.0f, 0.0f, 1.0f);

    // Multisampling off
    vk::PipelineMultisampleStateCreateInfo multisample(
        {}, vk::SampleCountFlagBits::e1, VK_FALSE);

    // Color blending — just write the output
    vk::PipelineColorBlendAttachmentState colorBlendAttachment(
        VK_FALSE);
    colorBlendAttachment.colorWriteMask =
        vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
        vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;

    vk::PipelineColorBlendStateCreateInfo colorBlend(
        {}, VK_FALSE, vk::LogicOp::eCopy, colorBlendAttachment);

    // Empty pipeline layout (no descriptors, no push constants yet)
    pipelineLayout = device.createPipelineLayout(vk::PipelineLayoutCreateInfo());

    // Create pipeline
    vk::GraphicsPipelineCreateInfo pipelineInfo(
        {},
        2, stages,
        &vertexInput,
        &inputAssembly,
        nullptr,    // tessellation
        &viewportState,
        &rasterizer,
        &multisample,
        nullptr,    // depth stencil
        &colorBlend,
        &dynamicState,
        pipelineLayout,
        renderPass,
        0);         // subpass index

    auto result = device.createGraphicsPipeline(nullptr, pipelineInfo);

    if (result.result != vk::Result::eSuccess)
        throw std::runtime_error("Failed to create graphics pipeline.");

    graphicsPipeline = result.value;

    // Clean up shader modules (no longer needed after pipeline creation)
    device.destroyShaderModule(vertModule);
    device.destroyShaderModule(fragModule);

    std::cout << "[Ignis] Graphics pipeline created." << std::endl;
}

// ───────────────────────────────────────────────────────────────────────────
// 10. Framebuffers
// ───────────────────────────────────────────────────────────────────────────

void Renderer::createFramebuffers()
{
    framebuffers.resize(swapchainImageViews.size());

    for (size_t i = 0; i < swapchainImageViews.size(); ++i) {
        vk::ImageView attachments[] = { swapchainImageViews[i] };

        framebuffers[i] = device.createFramebuffer(
            vk::FramebufferCreateInfo({}, renderPass, attachments,
                                       swapchainExtent.width,
                                       swapchainExtent.height, 1));
    }
}

// ───────────────────────────────────────────────────────────────────────────
// 11. Command pool
// ───────────────────────────────────────────────────────────────────────────

void Renderer::createCommandPool()
{
    auto indices = findQueueFamilies(physicalDevice);

    commandPool = device.createCommandPool(
        vk::CommandPoolCreateInfo(
            vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
            indices.graphics.value()));
}

// ───────────────────────────────────────────────────────────────────────────
// 12. Command buffers — record once, reuse each frame
// ───────────────────────────────────────────────────────────────────────────

void Renderer::recordCommandBuffer(vk::CommandBuffer cmd, uint32_t imageIndex)
{
    vk::CommandBufferBeginInfo beginInfo;

    cmd.begin(beginInfo);

    vk::ClearValue clearColor(vk::ClearColorValue(0.0f, 0.0f, 0.0f, 1.0f));

    vk::RenderPassBeginInfo rpInfo(
        renderPass,
        framebuffers[imageIndex],
        vk::Rect2D({0, 0}, swapchainExtent),
        clearColor);

    cmd.beginRenderPass(rpInfo, vk::SubpassContents::eInline);

    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, graphicsPipeline);

    vk::Viewport viewport(0.0f, 0.0f,
                          static_cast<float>(swapchainExtent.width),
                          static_cast<float>(swapchainExtent.height),
                          0.0f, 1.0f);
    cmd.setViewport(0, viewport);

    vk::Rect2D scissor({0, 0}, swapchainExtent);
    cmd.setScissor(0, scissor);

    cmd.draw(3, 1, 0, 0);    // 3 vertices, 1 instance

    cmd.endRenderPass();
    cmd.end();
}

void Renderer::createCommandBuffers()
{
    commandBuffers.resize(MAX_FRAMES_IN_FLIGHT);

    vk::CommandBufferAllocateInfo allocInfo(commandPool,
                                            vk::CommandBufferLevel::ePrimary,
                                            static_cast<uint32_t>(commandBuffers.size()));
    commandBuffers = device.allocateCommandBuffers(allocInfo);
}

// ───────────────────────────────────────────────────────────────────────────
// 13. Sync objects
// ───────────────────────────────────────────────────────────────────────────

void Renderer::createSyncObjects()
{
    imageAvailableSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
    inFlightFences.resize(MAX_FRAMES_IN_FLIGHT);

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        imageAvailableSemaphores[i] = device.createSemaphore({});
        inFlightFences[i]           = device.createFence(
            vk::FenceCreateInfo(vk::FenceCreateFlagBits::eSignaled));
    }

    createRenderFinishedSemaphores();
}

void Renderer::createRenderFinishedSemaphores()
{
    // Per-swapchain-image semaphore: avoids reusing a semaphore before the
    // presentation engine finishes consuming it from a previous present.
    // The count is tied to the image count, so these are rebuilt with the
    // swapchain (see recreateSwapchain()).
    renderFinishedSemaphores.resize(swapchainImages.size());
    for (size_t i = 0; i < swapchainImages.size(); ++i) {
        renderFinishedSemaphores[i] = device.createSemaphore({});
    }
}

void Renderer::requestResize()
{
    framebufferResized = true;
}

// ───────────────────────────────────────────────────────────────────────────
// Draw frame
// ───────────────────────────────────────────────────────────────────────────
// draw() owns swapchain maintenance: a resize (or a suboptimal / out-of-date
// present result) rebuilds the swapchain in place and skips the frame rather
// than pushing the problem onto the caller. It returns false only when the
// device is gone — i.e. waitForFences, acquire or present failed with a
// result that is neither eSuccess, eSuboptimalKHR nor eErrorOutOfDateKHR
// (typically eErrorDeviceLostKHR / eErrorSurfaceLostKHR), which no amount
// of recreating local state can fix.

bool Renderer::draw()
{
    // A resize was reported by the window layer before we touched the
    // swapchain — rebuild first so the extent and drawable agree.
    if (framebufferResized) {
        recreateSwapchain();
        currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
        return true;
    }

    // Wait for the previous frame using this slot
    vk::Result waitResult = device.waitForFences(
        inFlightFences[currentFrame], VK_TRUE, UINT64_MAX);

    if (waitResult != vk::Result::eSuccess) {
        std::cerr << "[Ignis] waitForFences failed: "
                  << vk::to_string(waitResult) << std::endl;
        return false;   // device lost — no swapchain work will help
    }

    // Acquire next swapchain image
    uint32_t imageIndex = 0;
    vk::Result acquireResult = device.acquireNextImageKHR(
        swapchain, UINT64_MAX,
        imageAvailableSemaphores[currentFrame], nullptr, &imageIndex);

    if (acquireResult == vk::Result::eErrorOutOfDateKHR) {
        // Surface changed under us (resize, minimize, restore). The acquire
        // did not signal the semaphore and never touched a fence, so it is
        // safe to just rebuild and skip this frame.
        recreateSwapchain();
        currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
        return true;
    }
    if (acquireResult != vk::Result::eSuccess &&
        acquireResult != vk::Result::eSuboptimalKHR) {
        std::cerr << "[Ignis] Failed to acquire swapchain image: "
                  << vk::to_string(acquireResult) << std::endl;
        currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
        return false;
    }

    // Suboptimal means the image is usable but the swapchain no longer
    // matches the surface: present this frame, then rebuild.
    const bool recreateAfterPresent =
        (acquireResult == vk::Result::eSuboptimalKHR);

    // Only reset the fence if we're about to submit work
    device.resetFences(inFlightFences[currentFrame]);

    // Record the command buffer for this frame's image. Re-recording every
    // frame is what keeps it valid across a recreation: the recorded
    // framebuffer / render pass handles are always the current ones.
    commandBuffers[currentFrame].reset();
    recordCommandBuffer(commandBuffers[currentFrame], imageIndex);

    // Submit
    vk::PipelineStageFlags waitStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
    vk::SubmitInfo submitInfo(imageAvailableSemaphores[currentFrame], waitStage,
                              commandBuffers[currentFrame],
                              renderFinishedSemaphores[imageIndex]);   // per-image

    graphicsQueue.submit(submitInfo, inFlightFences[currentFrame]);

    // Present
    vk::PresentInfoKHR presentInfo(renderFinishedSemaphores[imageIndex],  // per-image
                                    swapchain, imageIndex);

    vk::Result presentResult = presentQueue.presentKHR(&presentInfo);

    // Advance unconditionally: a slot must never stay pinned to an image of
    // a swapchain that is about to be destroyed.
    currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;

    if (presentResult == vk::Result::eErrorOutOfDateKHR ||
        presentResult == vk::Result::eSuboptimalKHR || recreateAfterPresent) {
        // The swapchain is stale but the submission completed; rebuild and
        // let the next draw() present into the new one.
        recreateSwapchain();
        return true;
    }
    if (presentResult != vk::Result::eSuccess) {
        std::cerr << "[Ignis] Failed to present: "
                  << vk::to_string(presentResult) << std::endl;
        return false;
    }

    return true;
}

// ───────────────────────────────────────────────────────────────────────────
// Swapchain recreation
// ───────────────────────────────────────────────────────────────────────────

void Renderer::recreateSwapchain()
{
    // A minimized window reports a 0x0 pixel size. There is nothing valid to
    // build, so leave the old swapchain alone and let draw() skip frames
    // until the window comes back with a real extent.
    int pixelWidth  = 0;
    int pixelHeight = 0;
    SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight);
    if (pixelWidth == 0 || pixelHeight == 0)
        return;

    // Quiesce the device before tearing down anything it may still read.
    device.waitIdle();

    // Everything below depends on the swapchain images, so it is destroyed
    // and rebuilt in dependency order.
    for (auto fb : framebuffers)            device.destroyFramebuffer(fb);
    for (auto iv : swapchainImageViews)     device.destroyImageView(iv);
    device.destroyPipeline(graphicsPipeline);
    device.destroyPipelineLayout(pipelineLayout);
    device.destroyRenderPass(renderPass);
    for (auto sem : renderFinishedSemaphores) device.destroySemaphore(sem);

    framebuffers.clear();
    swapchainImageViews.clear();
    renderFinishedSemaphores.clear();

    // Pass the retired swapchain as oldSwapchain so the driver can recycle
    // its images, then destroy the handle once the new one exists.
    vk::SwapchainKHR oldSwapchain = swapchain;
    createSwapchain(static_cast<uint32_t>(pixelWidth),
                    static_cast<uint32_t>(pixelHeight),
                    oldSwapchain);
    device.destroySwapchainKHR(oldSwapchain);

    createImageViews();
    createRenderPass();
    createGraphicsPipeline();
    createFramebuffers();
    createRenderFinishedSemaphores();

    framebufferResized = false;
}

// ───────────────────────────────────────────────────────────────────────────
// Cleanup helpers
// ───────────────────────────────────────────────────────────────────────────

void Renderer::cleanupSwapchain()
{
    for (auto fb : framebuffers)      device.destroyFramebuffer(fb);
    for (auto iv : swapchainImageViews) device.destroyImageView(iv);
    device.destroyPipeline(graphicsPipeline);
    device.destroyPipelineLayout(pipelineLayout);
    device.destroyRenderPass(renderPass);
    device.destroySwapchainKHR(swapchain);
}

void Renderer::destroy()
{
    device.waitIdle();

    cleanupSwapchain();

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        device.destroySemaphore(imageAvailableSemaphores[i]);
        device.destroyFence(inFlightFences[i]);
    }
    for (auto& sem : renderFinishedSemaphores) {
        device.destroySemaphore(sem);
    }

    device.destroyCommandPool(commandPool);
    device.destroy();

#ifndef NDEBUG
    if (debugMessenger) {
        instance.destroyDebugUtilsMessengerEXT(debugMessenger);
    }
#endif

    instance.destroySurfaceKHR(surface);
    instance.destroy();

    std::cout << "[Ignis] Renderer destroyed cleanly." << std::endl;
}

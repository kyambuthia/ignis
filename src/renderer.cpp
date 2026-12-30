#define VMA_IMPLEMENTATION
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1

#include "renderer.hpp"
#include "water_sim.hpp"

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
// ---------------------------------------------------------------------------
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

namespace {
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

void Renderer::init(SDL_Window* win, uint32_t width, uint32_t height)
{
    this->window = win;

    VULKAN_HPP_DEFAULT_DISPATCHER.init(vkGetInstanceProcAddr);

    createInstance();
    VULKAN_HPP_DEFAULT_DISPATCHER.init(instance);

    setupDebugMessenger();
    createSurface(win);
    pickPhysicalDevice();
    createLogicalDevice();
    VULKAN_HPP_DEFAULT_DISPATCHER.init(device);

    createAllocator();
    createSwapchain(width, height);
    createImageViews();
    createRenderPass();
    createDescriptorSetLayout();
    createFieldResources();
    createDescriptorPoolAndSets();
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
    uint32_t apiVersion = VK_API_VERSION_1_0;
    if (vkGetInstanceProcAddr(nullptr, "vkEnumerateInstanceVersion") != nullptr) {
        uint32_t loaderVersion = vk::enumerateInstanceVersion();
        if (loaderVersion != 0)
            apiVersion = std::min(loaderVersion, kIgnisApiVersion);
    }
    vulkanApiVersion = apiVersion;

    std::cout << "[Ignis] Using Vulkan API "
              << VK_API_VERSION_MAJOR(apiVersion) << "."
              << VK_API_VERSION_MINOR(apiVersion) << "."
              << VK_API_VERSION_PATCH(apiVersion) << std::endl;

    const char* validationLayer = "VK_LAYER_KHRONOS_validation";
    std::vector<const char*> enabledLayers;
#ifndef NDEBUG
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
    } else {
        std::cout << "[Ignis] Validation layer not found; continuing without it." << std::endl;
    }
#endif

    uint32_t sdlExtCount = 0;
    const char* const* sdlExts = SDL_Vulkan_GetInstanceExtensions(&sdlExtCount);
    if (!sdlExts || sdlExtCount == 0)
        throw std::runtime_error("SDL_Vulkan_GetInstanceExtensions failed.");

    std::vector<const char*> extensions(sdlExts, sdlExts + sdlExtCount);
    auto availableExts = vk::enumerateInstanceExtensionProperties();

#ifndef NDEBUG
    debugUtilsEnabled = false;
    for (const auto& ext : availableExts) {
        if (std::strcmp(ext.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0) {
            debugUtilsEnabled = true;
            break;
        }
    }
    if (debugUtilsEnabled) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    } else {
        std::cout << "[Ignis] " << VK_EXT_DEBUG_UTILS_EXTENSION_NAME
                  << " not available; debug messenger disabled." << std::endl;
    }
#endif

    vk::ApplicationInfo appInfo("Ignis", VK_MAKE_VERSION(0, 2, 0),
                                "Ignis Engine", VK_MAKE_VERSION(0, 2, 0),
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
    if (!debugUtilsEnabled) return;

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

void Renderer::createSurface(SDL_Window* win)
{
    VkSurfaceKHR rawSurface;
    if (!SDL_Vulkan_CreateSurface(win, instance, nullptr, &rawSurface)) {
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
        if (!indices.graphics.has_value() &&
            (families[i].queueFlags & vk::QueueFlagBits::eGraphics))
            indices.graphics = i;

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

    auto support = querySwapchainSupport(dev);
    if (support.formats.empty() || support.presentModes.empty()) return false;

    auto props = dev.getProperties();
    std::cout << "[Ignis] Picked GPU: " << props.deviceName
              << " (type: " << vk::to_string(props.deviceType) << ")" << std::endl;

    return true;
}

void Renderer::pickPhysicalDevice()
{
    auto devices = instance.enumeratePhysicalDevices();
    if (devices.empty())
        throw std::runtime_error("No Vulkan-capable GPU found.");

    for (auto& dev : devices) {
        if (dev.getProperties().deviceType == vk::PhysicalDeviceType::eDiscreteGpu &&
            isDeviceSuitable(dev)) {
            physicalDevice = dev;
            return;
        }
    }

    for (auto& dev : devices) {
        if (isDeviceSuitable(dev)) {
            physicalDevice = dev;
            return;
        }
    }

    throw std::runtime_error("No suitable GPU found.");
}

// ───────────────────────────────────────────────────────────────────────────
// 5. Logical device & VMA allocator
// ───────────────────────────────────────────────────────────────────────────

void Renderer::createLogicalDevice()
{
    auto indices = findQueueFamilies(physicalDevice);

    std::set<uint32_t> uniqueFamilies = { indices.graphics.value(), indices.present.value() };
    float queuePriority = 1.0f;

    std::vector<vk::DeviceQueueCreateInfo> queueInfos;
    for (uint32_t family : uniqueFamilies) {
        queueInfos.push_back(vk::DeviceQueueCreateInfo({}, family, 1, &queuePriority));
    }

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
                "GPU " + std::string(physicalDevice.getProperties().deviceName) +
                " does not support required device extension " + required);
        }
    }

    vk::DeviceCreateInfo createInfo({}, queueInfos, {}, deviceExtensions, nullptr);
    device = physicalDevice.createDevice(createInfo);

    graphicsQueue = device.getQueue(indices.graphics.value(), 0);
    presentQueue  = device.getQueue(indices.present.value(),  0);

    std::cout << "[Ignis] Logical device created." << std::endl;
}

void Renderer::createAllocator()
{
    VmaVulkanFunctions vulkanFunctions{};
    vulkanFunctions.vkGetInstanceProcAddr = VULKAN_HPP_DEFAULT_DISPATCHER.vkGetInstanceProcAddr;
    vulkanFunctions.vkGetDeviceProcAddr   = VULKAN_HPP_DEFAULT_DISPATCHER.vkGetDeviceProcAddr;

    VmaAllocatorCreateInfo allocInfo{};
    allocInfo.vulkanApiVersion = vulkanApiVersion;
    allocInfo.physicalDevice   = physicalDevice;
    allocInfo.device           = device;
    allocInfo.instance         = instance;
    allocInfo.pVulkanFunctions = &vulkanFunctions;

    if (vmaCreateAllocator(&allocInfo, &allocator) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create VMA allocator.");
    }
}

// ───────────────────────────────────────────────────────────────────────────
// 6. Swapchain
// ───────────────────────────────────────────────────────────────────────────

vk::SurfaceFormatKHR Renderer::chooseSwapSurfaceFormat(
    const std::vector<vk::SurfaceFormatKHR>& available) const
{
    if (available.empty())
        throw std::runtime_error("chooseSwapSurfaceFormat: no surface formats available.");

    for (auto& fmt : available) {
        if (fmt.format == vk::Format::eB8G8R8A8Srgb &&
            fmt.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear)
            return fmt;
    }

    for (auto& fmt : available) {
        if (fmt.colorSpace != vk::ColorSpaceKHR::eSrgbNonlinear) continue;
        switch (fmt.format) {
            case vk::Format::eR8G8B8A8Srgb:
            case vk::Format::eB8G8R8A8Srgb:
            case vk::Format::eA8B8G8R8SrgbPack32:
                return fmt;
            default:
                break;
        }
    }

    for (auto& fmt : available) {
        if (fmt.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear)
            return fmt;
    }

    return available[0];
}

vk::PresentModeKHR Renderer::chooseSwapPresentMode(
    const std::vector<vk::PresentModeKHR>& available) const
{
    for (auto& mode : available) {
        if (mode == vk::PresentModeKHR::eMailbox)
            return mode;
    }
    return vk::PresentModeKHR::eFifo;
}

vk::Extent2D Renderer::chooseSwapExtent(
    const vk::SurfaceCapabilitiesKHR& caps, uint32_t width, uint32_t height) const
{
    if (caps.currentExtent.width != UINT32_MAX) {
        return caps.currentExtent;
    }
    vk::Extent2D actual(width, height);
    actual.width  = std::clamp(actual.width,  caps.minImageExtent.width,  caps.maxImageExtent.width);
    actual.height = std::clamp(actual.height, caps.minImageExtent.height, caps.maxImageExtent.height);
    return actual;
}

void Renderer::createSwapchain(uint32_t width, uint32_t height,
                               vk::SwapchainKHR oldSwapchain)
{
    auto support = querySwapchainSupport(physicalDevice);

    auto surfaceFormat = chooseSwapSurfaceFormat(support.formats);
    auto presentMode   = chooseSwapPresentMode(support.presentModes);
    auto extent        = chooseSwapExtent(support.capabilities, width, height);

    uint32_t imageCount = support.capabilities.minImageCount + 1;
    if (support.capabilities.maxImageCount > 0 &&
        imageCount > support.capabilities.maxImageCount) {
        imageCount = support.capabilities.maxImageCount;
    }

    vk::CompositeAlphaFlagBitsKHR compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque;
    const vk::CompositeAlphaFlagBitsKHR alphaCandidates[] = {
        vk::CompositeAlphaFlagBitsKHR::eOpaque,
        vk::CompositeAlphaFlagBitsKHR::ePreMultiplied,
        vk::CompositeAlphaFlagBitsKHR::ePostMultiplied,
        vk::CompositeAlphaFlagBitsKHR::eInherit,
    };
    for (auto candidate : alphaCandidates) {
        if (support.capabilities.supportedCompositeAlpha & candidate) {
            compositeAlpha = candidate;
            break;
        }
    }

    vk::SwapchainCreateInfoKHR createInfo(
        {},
        surface,
        imageCount,
        surfaceFormat.format,
        surfaceFormat.colorSpace,
        extent,
        1,
        vk::ImageUsageFlagBits::eColorAttachment,
        vk::SharingMode::eExclusive,
        {},
        support.capabilities.currentTransform,
        compositeAlpha,
        presentMode,
        VK_TRUE,
        oldSwapchain);

    auto indices = findQueueFamilies(physicalDevice);
    uint32_t queueFamilyIndices[] = { indices.graphics.value(), indices.present.value() };

    if (indices.graphics != indices.present) {
        createInfo.imageSharingMode      = vk::SharingMode::eConcurrent;
        createInfo.queueFamilyIndexCount = 2;
        createInfo.pQueueFamilyIndices   = queueFamilyIndices;
    }

    swapchain            = device.createSwapchainKHR(createInfo);
    swapchainImages      = device.getSwapchainImagesKHR(swapchain);
    swapchainImageFormat = surfaceFormat.format;
    swapchainExtent      = extent;

    std::cout << "[Ignis] Swapchain created: "
              << swapchainImages.size() << " images, "
              << swapchainExtent.width << "x" << swapchainExtent.height << std::endl;
}

// ───────────────────────────────────────────────────────────────────────────
// 7. Image views & Render pass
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
            {},
            vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));

        swapchainImageViews[i] = device.createImageView(viewInfo);
    }
}

void Renderer::createRenderPass()
{
    vk::AttachmentDescription colorAttachment(
        {},
        swapchainImageFormat,
        vk::SampleCountFlagBits::e1,
        vk::AttachmentLoadOp::eClear,
        vk::AttachmentStoreOp::eStore,
        vk::AttachmentLoadOp::eDontCare,
        vk::AttachmentStoreOp::eDontCare,
        vk::ImageLayout::eUndefined,
        vk::ImageLayout::ePresentSrcKHR);

    vk::AttachmentReference colorRef(0, vk::ImageLayout::eColorAttachmentOptimal);

    vk::SubpassDescription subpass(
        {},
        vk::PipelineBindPoint::eGraphics,
        {},
        colorRef);

    vk::SubpassDependency dependency(
        VK_SUBPASS_EXTERNAL, 0,
        vk::PipelineStageFlagBits::eColorAttachmentOutput,
        vk::PipelineStageFlagBits::eColorAttachmentOutput,
        {},
        vk::AccessFlagBits::eColorAttachmentWrite);

    vk::RenderPassCreateInfo rpInfo({}, colorAttachment, subpass, dependency);
    renderPass = device.createRenderPass(rpInfo);
}

// ───────────────────────────────────────────────────────────────────────────
// 8. Descriptors & Water Field Texture Resources
// ───────────────────────────────────────────────────────────────────────────

void Renderer::createDescriptorSetLayout()
{
    vk::DescriptorSetLayoutBinding samplerBinding(
        0,
        vk::DescriptorType::eCombinedImageSampler,
        1,
        vk::ShaderStageFlagBits::eFragment);

    descriptorSetLayout = device.createDescriptorSetLayout(
        vk::DescriptorSetLayoutCreateInfo({}, samplerBinding));
}

void Renderer::createFieldResources()
{
    fieldFrames.resize(MAX_FRAMES_IN_FLIGHT);
    const vk::DeviceSize bufferSize =
        static_cast<vk::DeviceSize>(WaterSim::GRID_W) * WaterSim::GRID_H * 4 * sizeof(uint16_t);

    for (auto& f : fieldFrames) {
        // Staging buffer (host visible, persistently mapped)
        VkBufferCreateInfo bufInfo{};
        bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufInfo.size  = bufferSize;
        bufInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;

        VmaAllocationCreateInfo bufAllocInfo{};
        bufAllocInfo.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;
        bufAllocInfo.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VkBuffer rawBuf = VK_NULL_HANDLE;
        VmaAllocationInfo mappedInfo{};
        if (vmaCreateBuffer(allocator, &bufInfo, &bufAllocInfo, &rawBuf, &f.stagingAlloc, &mappedInfo) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create field staging buffer.");
        }
        f.stagingBuffer = vk::Buffer(rawBuf);
        f.mapped        = mappedInfo.pMappedData;

        // Device-local R16G16B16A16_SFLOAT texture
        VkImageCreateInfo imgInfo{};
        imgInfo.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imgInfo.imageType     = VK_IMAGE_TYPE_2D;
        imgInfo.format        = VK_FORMAT_R16G16B16A16_SFLOAT;
        imgInfo.extent        = { WaterSim::GRID_W, WaterSim::GRID_H, 1 };
        imgInfo.mipLevels     = 1;
        imgInfo.arrayLayers   = 1;
        imgInfo.samples       = VK_SAMPLE_COUNT_1_BIT;
        imgInfo.tiling        = VK_IMAGE_TILING_OPTIMAL;
        imgInfo.usage         = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        VmaAllocationCreateInfo imgAllocInfo{};
        imgAllocInfo.usage = VMA_MEMORY_USAGE_GPU_ONLY;

        VkImage rawImg = VK_NULL_HANDLE;
        if (vmaCreateImage(allocator, &imgInfo, &imgAllocInfo, &rawImg, &f.imageAlloc, nullptr) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create field image.");
        }
        f.image = vk::Image(rawImg);

        vk::ImageViewCreateInfo viewInfo(
            {},
            f.image,
            vk::ImageViewType::e2D,
            vk::Format::eR16G16B16A16Sfloat,
            {},
            vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));
        f.imageView = device.createImageView(viewInfo);
        f.layoutInitialized = false;
    }

    vk::SamplerCreateInfo samplerInfo(
        {},
        vk::Filter::eLinear,
        vk::Filter::eLinear,
        vk::SamplerMipmapMode::eNearest,
        vk::SamplerAddressMode::eClampToEdge,
        vk::SamplerAddressMode::eClampToEdge,
        vk::SamplerAddressMode::eClampToEdge);
    fieldSampler = device.createSampler(samplerInfo);
}

void Renderer::createDescriptorPoolAndSets()
{
    vk::DescriptorPoolSize poolSize(
        vk::DescriptorType::eCombinedImageSampler,
        static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT));

    descriptorPool = device.createDescriptorPool(
        vk::DescriptorPoolCreateInfo({}, static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT), poolSize));

    std::vector<vk::DescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT, descriptorSetLayout);
    descriptorSets = device.allocateDescriptorSets(
        vk::DescriptorSetAllocateInfo(descriptorPool, layouts));

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        vk::DescriptorImageInfo imgInfo(
            fieldSampler,
            fieldFrames[i].imageView,
            vk::ImageLayout::eShaderReadOnlyOptimal);

        vk::WriteDescriptorSet write(
            descriptorSets[i],
            0, 0,
            vk::DescriptorType::eCombinedImageSampler,
            imgInfo);
        device.updateDescriptorSets(write, {});
    }
}

// ───────────────────────────────────────────────────────────────────────────
// 9. Graphics pipeline
// ───────────────────────────────────────────────────────────────────────────

std::vector<uint8_t> Renderer::readShaderFile(const std::string& filename)
{
    std::vector<std::string> candidates = {
        std::string(SHADER_DIR) + filename,
        std::string("shaders/") + filename,
    };
    if (const char* base = SDL_GetBasePath()) {
        candidates.push_back(std::string(base) + "shaders/" + filename);
        candidates.push_back(std::string(base) + "../shaders/" + filename);
    }

    for (const auto& path : candidates) {
        std::ifstream file(path, std::ios::ate | std::ios::binary);
        if (!file.is_open()) continue;

        size_t fileSize = static_cast<size_t>(file.tellg());
        std::vector<uint8_t> buffer(fileSize);
        file.seekg(0);
        file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(fileSize));
        return buffer;
    }

    throw std::runtime_error("Failed to open shader: " + filename);
}

vk::ShaderModule Renderer::createShaderModule(const std::vector<uint8_t>& code)
{
    vk::ShaderModuleCreateInfo createInfo(
        {},
        code.size(),
        reinterpret_cast<const uint32_t*>(code.data()));
    return device.createShaderModule(createInfo);
}

void Renderer::createGraphicsPipeline()
{
    auto vertCode = readShaderFile("water.vert.spv");
    auto fragCode = readShaderFile("water.frag.spv");

    vk::ShaderModule vertModule = createShaderModule(vertCode);
    vk::ShaderModule fragModule = createShaderModule(fragCode);

    vk::PipelineShaderStageCreateInfo stages[] = {
        vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex,   vertModule, "main"),
        vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, fragModule, "main"),
    };

    vk::PipelineVertexInputStateCreateInfo vertexInput;
    vk::PipelineInputAssemblyStateCreateInfo inputAssembly(
        {}, vk::PrimitiveTopology::eTriangleList, VK_FALSE);

    std::vector<vk::DynamicState> dynamicStates = {
        vk::DynamicState::eViewport,
        vk::DynamicState::eScissor,
    };
    vk::PipelineDynamicStateCreateInfo dynamicState({}, dynamicStates);

    vk::Viewport viewport(0.0f, 0.0f,
                          static_cast<float>(swapchainExtent.width),
                          static_cast<float>(swapchainExtent.height),
                          0.0f, 1.0f);
    vk::Rect2D scissor({0, 0}, swapchainExtent);
    vk::PipelineViewportStateCreateInfo viewportState({}, viewport, scissor);

    vk::PipelineRasterizationStateCreateInfo rasterizer(
        {},
        VK_FALSE,
        VK_FALSE,
        vk::PolygonMode::eFill,
        vk::CullModeFlagBits::eNone,
        vk::FrontFace::eClockwise,
        VK_FALSE, 0.0f, 0.0f, 0.0f, 1.0f);

    vk::PipelineMultisampleStateCreateInfo multisample(
        {}, vk::SampleCountFlagBits::e1, VK_FALSE);

    vk::PipelineColorBlendAttachmentState colorBlendAttachment(VK_FALSE);
    colorBlendAttachment.colorWriteMask =
        vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
        vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;

    vk::PipelineColorBlendStateCreateInfo colorBlend(
        {}, VK_FALSE, vk::LogicOp::eCopy, colorBlendAttachment);

    vk::PushConstantRange pushRange(
        vk::ShaderStageFlagBits::eFragment,
        0,
        sizeof(WaterPushConstants));

    pipelineLayout = device.createPipelineLayout(
        vk::PipelineLayoutCreateInfo({}, descriptorSetLayout, pushRange));

    vk::GraphicsPipelineCreateInfo pipelineInfo(
        {},
        2, stages,
        &vertexInput,
        &inputAssembly,
        nullptr,
        &viewportState,
        &rasterizer,
        &multisample,
        nullptr,
        &colorBlend,
        &dynamicState,
        pipelineLayout,
        renderPass,
        0);

    auto result = device.createGraphicsPipeline(nullptr, pipelineInfo);
    if (result.result != vk::Result::eSuccess)
        throw std::runtime_error("Failed to create graphics pipeline.");

    graphicsPipeline = result.value;

    device.destroyShaderModule(vertModule);
    device.destroyShaderModule(fragModule);

    std::cout << "[Ignis] Water graphics pipeline created." << std::endl;
}

// ───────────────────────────────────────────────────────────────────────────
// 10. Framebuffers & Command buffers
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

void Renderer::createCommandPool()
{
    auto indices = findQueueFamilies(physicalDevice);

    commandPool = device.createCommandPool(
        vk::CommandPoolCreateInfo(
            vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
            indices.graphics.value()));
}

void Renderer::createCommandBuffers()
{
    commandBuffers.resize(MAX_FRAMES_IN_FLIGHT);

    vk::CommandBufferAllocateInfo allocInfo(commandPool,
                                            vk::CommandBufferLevel::ePrimary,
                                            static_cast<uint32_t>(commandBuffers.size()));
    commandBuffers = device.allocateCommandBuffers(allocInfo);
}

void Renderer::recordCommandBuffer(vk::CommandBuffer cmd, uint32_t imageIndex,
                                     const WaterPushConstants& push)
{
    cmd.begin(vk::CommandBufferBeginInfo{});

    FieldFrame& ff = fieldFrames[currentFrame];

    // Transition field image -> TransferDstOptimal
    vk::ImageLayout oldLayout = ff.layoutInitialized
        ? vk::ImageLayout::eShaderReadOnlyOptimal
        : vk::ImageLayout::eUndefined;
    vk::PipelineStageFlags srcStage = ff.layoutInitialized
        ? vk::PipelineStageFlagBits::eFragmentShader
        : vk::PipelineStageFlagBits::eTopOfPipe;
    vk::AccessFlags srcAccess = ff.layoutInitialized
        ? vk::AccessFlagBits::eShaderRead
        : vk::AccessFlags{};

    vk::ImageMemoryBarrier toDst(
        srcAccess,
        vk::AccessFlagBits::eTransferWrite,
        oldLayout,
        vk::ImageLayout::eTransferDstOptimal,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
        ff.image,
        vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));

    cmd.pipelineBarrier(
        srcStage, vk::PipelineStageFlagBits::eTransfer,
        {}, {}, {}, toDst);

    vk::BufferImageCopy region(
        0, 0, 0,
        vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
        vk::Offset3D{0, 0, 0},
        vk::Extent3D{WaterSim::GRID_W, WaterSim::GRID_H, 1});

    cmd.copyBufferToImage(
        ff.stagingBuffer, ff.image,
        vk::ImageLayout::eTransferDstOptimal, region);

    // Transition field image -> ShaderReadOnlyOptimal
    vk::ImageMemoryBarrier toRead(
        vk::AccessFlagBits::eTransferWrite,
        vk::AccessFlagBits::eShaderRead,
        vk::ImageLayout::eTransferDstOptimal,
        vk::ImageLayout::eShaderReadOnlyOptimal,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
        ff.image,
        vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));

    cmd.pipelineBarrier(
        vk::PipelineStageFlagBits::eTransfer,
        vk::PipelineStageFlagBits::eFragmentShader,
        {}, {}, {}, toRead);

    ff.layoutInitialized = true;

    vk::ClearValue clearColor(vk::ClearColorValue(0.0f, 0.0f, 0.0f, 1.0f));
    vk::RenderPassBeginInfo rpInfo(
        renderPass,
        framebuffers[imageIndex],
        vk::Rect2D({0, 0}, swapchainExtent),
        clearColor);

    cmd.beginRenderPass(rpInfo, vk::SubpassContents::eInline);
    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, graphicsPipeline);
    cmd.bindDescriptorSets(
        vk::PipelineBindPoint::eGraphics,
        pipelineLayout, 0, descriptorSets[currentFrame], {});
    cmd.pushConstants(
        pipelineLayout,
        vk::ShaderStageFlagBits::eFragment,
        0,
        vk::ArrayProxy<const WaterPushConstants>(push));

    vk::Viewport viewport(0.0f, 0.0f,
                          static_cast<float>(swapchainExtent.width),
                          static_cast<float>(swapchainExtent.height),
                          0.0f, 1.0f);
    cmd.setViewport(0, viewport);
    cmd.setScissor(0, vk::Rect2D({0, 0}, swapchainExtent));

    cmd.draw(3, 1, 0, 0);

    cmd.endRenderPass();
    cmd.end();
}

// ───────────────────────────────────────────────────────────────────────────
// 11. Sync objects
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
// Draw
// ───────────────────────────────────────────────────────────────────────────

bool Renderer::draw(const WaterSim& sim, const WaterPushConstants& push)
{
    if (framebufferResized) {
        recreateSwapchain();
        if (framebufferResized) {
            return true;
        }
    }

    if (device.waitForFences(inFlightFences[currentFrame], VK_TRUE, UINT64_MAX) != vk::Result::eSuccess) {
        return false;
    }

    uint32_t imageIndex = 0;
    vk::Result acquireResult = device.acquireNextImageKHR(
        swapchain, UINT64_MAX,
        imageAvailableSemaphores[currentFrame],
        nullptr,
        &imageIndex);

    if (acquireResult == vk::Result::eErrorOutOfDateKHR) {
        recreateSwapchain();
        return true;
    }

    bool recreateAfterPresent = false;
    if (acquireResult == vk::Result::eSuboptimalKHR) {
        recreateAfterPresent = true;
    } else if (acquireResult != vk::Result::eSuccess) {
        std::cerr << "[Ignis] Failed to acquire swapchain image: "
                  << vk::to_string(acquireResult) << std::endl;
        return false;
    }

    device.resetFences(inFlightFences[currentFrame]);

    // Upload current simulation state into this frame's staging buffer
    sim.packRGBA16F(static_cast<uint16_t*>(fieldFrames[currentFrame].mapped));

    commandBuffers[currentFrame].reset();
    recordCommandBuffer(commandBuffers[currentFrame], imageIndex, push);

    vk::PipelineStageFlags waitStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
    vk::SubmitInfo submitInfo(
        imageAvailableSemaphores[currentFrame],
        waitStage,
        commandBuffers[currentFrame],
        renderFinishedSemaphores[imageIndex]);

    graphicsQueue.submit(submitInfo, inFlightFences[currentFrame]);

    vk::PresentInfoKHR presentInfo(
        renderFinishedSemaphores[imageIndex],
        swapchain, imageIndex);

    vk::Result presentResult = presentQueue.presentKHR(&presentInfo);

    currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;

    if (presentResult == vk::Result::eErrorOutOfDateKHR ||
        presentResult == vk::Result::eSuboptimalKHR || recreateAfterPresent) {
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
// Swapchain recreation & Cleanup
// ───────────────────────────────────────────────────────────────────────────

void Renderer::recreateSwapchain()
{
    int pixelWidth  = 0;
    int pixelHeight = 0;
    SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight);
    if (pixelWidth == 0 || pixelHeight == 0)
        return;

    device.waitIdle();

    for (auto fb : framebuffers)            device.destroyFramebuffer(fb);
    for (auto iv : swapchainImageViews)     device.destroyImageView(iv);
    device.destroyPipeline(graphicsPipeline);
    device.destroyPipelineLayout(pipelineLayout);
    device.destroyRenderPass(renderPass);
    for (auto sem : renderFinishedSemaphores) device.destroySemaphore(sem);

    framebuffers.clear();
    swapchainImageViews.clear();
    renderFinishedSemaphores.clear();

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

void Renderer::cleanupSwapchain()
{
    for (auto fb : framebuffers)       device.destroyFramebuffer(fb);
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

    for (auto& f : fieldFrames) {
        if (f.imageView) device.destroyImageView(f.imageView);
        if (f.image)     vmaDestroyImage(allocator, f.image, f.imageAlloc);
        if (f.stagingBuffer) vmaDestroyBuffer(allocator, f.stagingBuffer, f.stagingAlloc);
    }
    fieldFrames.clear();

    if (fieldSampler)        device.destroySampler(fieldSampler);
    if (descriptorPool)      device.destroyDescriptorPool(descriptorPool);
    if (descriptorSetLayout) device.destroyDescriptorSetLayout(descriptorSetLayout);
    if (allocator)           vmaDestroyAllocator(allocator);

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

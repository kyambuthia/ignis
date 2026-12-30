#define VMA_IMPLEMENTATION
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1

#include "renderer.hpp"
#include "water_sim.hpp"
#include "banner_tex.hpp"

#include <fstream>
#include <set>
#include <cstring>
#include <cstdlib>
#include <stdexcept>
#include <iostream>
#include <algorithm>
#include <SDL3/SDL_vulkan.h>

VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

namespace {
constexpr uint32_t kIgnisApiVersion = VK_API_VERSION_1_4;
constexpr vk::Format kDepthFormat = vk::Format::eD32Sfloat;
}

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
    createDepthResources();
    createRenderPass();
    createDescriptorSetLayout();
    createFieldResources();
    createDescriptorPoolAndSets();
    createCommandPool();
    createBannerTexture();
    createMeshResources();
    createGraphicsPipelines();
    createFramebuffers();
    createCommandBuffers();
    createSyncObjects();
}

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
    }
#endif

    vk::ApplicationInfo appInfo("Ignis", VK_MAKE_VERSION(0, 3, 0),
                                "Ignis Engine", VK_MAKE_VERSION(0, 3, 0),
                                apiVersion);

    vk::InstanceCreateInfo createInfo({}, &appInfo,
                                      enabledLayers.size(), enabledLayers.data(),
                                      extensions.size(), extensions.data());

    instance = vk::createInstance(createInfo);
    std::cout << "[Ignis] Vulkan instance created." << std::endl;
}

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

void Renderer::createSurface(SDL_Window* win)
{
    VkSurfaceKHR rawSurface;
    if (!SDL_Vulkan_CreateSurface(win, instance, nullptr, &rawSurface)) {
        throw std::runtime_error(std::string("SDL_Vulkan_CreateSurface failed: ") + SDL_GetError());
    }
    surface = vk::SurfaceKHR(rawSurface);
}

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
                std::string("GPU ") + physicalDevice.getProperties().deviceName.data() +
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

void Renderer::createDepthResources()
{
    VkImageCreateInfo imgInfo{};
    imgInfo.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType     = VK_IMAGE_TYPE_2D;
    imgInfo.format        = static_cast<VkFormat>(kDepthFormat);
    imgInfo.extent        = { swapchainExtent.width, swapchainExtent.height, 1 };
    imgInfo.mipLevels     = 1;
    imgInfo.arrayLayers   = 1;
    imgInfo.samples       = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling        = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage         = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VmaAllocationCreateInfo allocInfo{};
    allocInfo.usage = VMA_MEMORY_USAGE_GPU_ONLY;

    VkImage rawImg = VK_NULL_HANDLE;
    if (vmaCreateImage(allocator, &imgInfo, &allocInfo, &rawImg, &depthAlloc, nullptr) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create depth image.");
    }
    depthImage = vk::Image(rawImg);

    vk::ImageViewCreateInfo viewInfo(
        {},
        depthImage,
        vk::ImageViewType::e2D,
        kDepthFormat,
        {},
        vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1));
    depthImageView = device.createImageView(viewInfo);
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

    vk::AttachmentDescription depthAttachment(
        {},
        kDepthFormat,
        vk::SampleCountFlagBits::e1,
        vk::AttachmentLoadOp::eClear,
        vk::AttachmentStoreOp::eDontCare,
        vk::AttachmentLoadOp::eDontCare,
        vk::AttachmentStoreOp::eDontCare,
        vk::ImageLayout::eUndefined,
        vk::ImageLayout::eDepthStencilAttachmentOptimal);

    vk::AttachmentReference colorRef(0, vk::ImageLayout::eColorAttachmentOptimal);
    vk::AttachmentReference depthRef(1, vk::ImageLayout::eDepthStencilAttachmentOptimal);

    vk::SubpassDescription subpass(
        {},
        vk::PipelineBindPoint::eGraphics,
        {},
        colorRef,
        {},
        &depthRef);

    vk::SubpassDependency dependency(
        VK_SUBPASS_EXTERNAL, 0,
        vk::PipelineStageFlagBits::eColorAttachmentOutput | vk::PipelineStageFlagBits::eEarlyFragmentTests,
        vk::PipelineStageFlagBits::eColorAttachmentOutput | vk::PipelineStageFlagBits::eEarlyFragmentTests,
        {},
        vk::AccessFlagBits::eColorAttachmentWrite | vk::AccessFlagBits::eDepthStencilAttachmentWrite);

    vk::AttachmentDescription attachments[] = { colorAttachment, depthAttachment };
    vk::RenderPassCreateInfo rpInfo({}, attachments, subpass, dependency);
    renderPass = device.createRenderPass(rpInfo);
}

void Renderer::createDescriptorSetLayout()
{
    vk::DescriptorSetLayoutBinding samplerBinding(
        0,
        vk::DescriptorType::eCombinedImageSampler,
        1,
        vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment);

    descriptorSetLayout = device.createDescriptorSetLayout(
        vk::DescriptorSetLayoutCreateInfo({}, samplerBinding));
}

void Renderer::createFieldResources()
{
    fieldFrames.resize(MAX_FRAMES_IN_FLIGHT);
    const vk::DeviceSize bufferSize =
        static_cast<vk::DeviceSize>(WaterSim::GRID_W) * WaterSim::GRID_H * 4 * sizeof(uint16_t);

    for (auto& f : fieldFrames) {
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

        VkBufferCreateInfo pBufInfo{};
        pBufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        pBufInfo.size  = 512 * sizeof(ParticleVertex);
        pBufInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        VmaAllocationCreateInfo pAllocInfo{};
        pAllocInfo.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;
        pAllocInfo.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VkBuffer rawPBuf = VK_NULL_HANDLE;
        VmaAllocationInfo pMapped{};
        if (vmaCreateBuffer(allocator, &pBufInfo, &pAllocInfo, &rawPBuf, &f.particleAlloc, &pMapped) != VK_SUCCESS)
            throw std::runtime_error("Failed to create particle buffer.");
        f.particleBuffer = vk::Buffer(rawPBuf);
        f.particleMapped = pMapped.pMappedData;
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
        static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT + 1));

    descriptorPool = device.createDescriptorPool(
        vk::DescriptorPoolCreateInfo({}, static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT + 1), poolSize));

    std::vector<vk::DescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT + 1, descriptorSetLayout);
    auto allSets = device.allocateDescriptorSets(
        vk::DescriptorSetAllocateInfo(descriptorPool, layouts));
    descriptorSets.assign(allSets.begin(), allSets.begin() + MAX_FRAMES_IN_FLIGHT);
    bannerDescriptorSet = allSets[MAX_FRAMES_IN_FLIGHT];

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

Renderer::GpuMesh Renderer::uploadMesh(const MeshData& data)
{
    GpuMesh gpu;
    gpu.indexCount = static_cast<uint32_t>(data.indices.size());

    auto makeBuf = [&](VkDeviceSize sz, VkBufferUsageFlags usage, const void* src,
                       vk::Buffer& outBuf, VmaAllocation& outAlloc) {
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size  = sz;
        info.usage = usage;

        VmaAllocationCreateInfo aInfo{};
        aInfo.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;
        aInfo.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VkBuffer raw = VK_NULL_HANDLE;
        VmaAllocationInfo mapped{};
        if (vmaCreateBuffer(allocator, &info, &aInfo, &raw, &outAlloc, &mapped) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create mesh buffer.");
        }
        std::memcpy(mapped.pMappedData, src, static_cast<size_t>(sz));
        outBuf = vk::Buffer(raw);
    };

    makeBuf(data.vertices.size() * sizeof(MeshVertex),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            data.vertices.data(),
            gpu.vertexBuffer, gpu.vertexAlloc);

    makeBuf(data.indices.size() * sizeof(uint32_t),
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            data.indices.data(),
            gpu.indexBuffer, gpu.indexAlloc);

    return gpu;
}

void Renderer::destroyMesh(GpuMesh& mesh)
{
    if (mesh.indexBuffer)  vmaDestroyBuffer(allocator, mesh.indexBuffer, mesh.indexAlloc);
    if (mesh.vertexBuffer) vmaDestroyBuffer(allocator, mesh.vertexBuffer, mesh.vertexAlloc);
    mesh = GpuMesh{};
}

void Renderer::createBannerTexture()
{
    BannerTextureData tex = buildF1BannerAtlas();
    const vk::DeviceSize sz = tex.rgba.size();

    VkBufferCreateInfo bufInfo{};
    bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufInfo.size  = sz;
    bufInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;

    VmaAllocationCreateInfo bufAllocInfo{};
    bufAllocInfo.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;
    bufAllocInfo.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;

    VkBuffer rawStaging = VK_NULL_HANDLE;
    VmaAllocation stagingAlloc = nullptr;
    VmaAllocationInfo mapped{};
    if (vmaCreateBuffer(allocator, &bufInfo, &bufAllocInfo, &rawStaging, &stagingAlloc, &mapped) != VK_SUCCESS)
        throw std::runtime_error("Failed to create banner staging buffer.");
    std::memcpy(mapped.pMappedData, tex.rgba.data(), static_cast<size_t>(sz));
    vk::Buffer stagingBuf(rawStaging);

    VkImageCreateInfo imgInfo{};
    imgInfo.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType     = VK_IMAGE_TYPE_2D;
    imgInfo.format        = VK_FORMAT_R8G8B8A8_SRGB;
    imgInfo.extent        = { tex.width, tex.height, 1 };
    imgInfo.mipLevels     = 1;
    imgInfo.arrayLayers   = 1;
    imgInfo.samples       = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling        = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage         = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VmaAllocationCreateInfo imgAllocInfo{};
    imgAllocInfo.usage = VMA_MEMORY_USAGE_GPU_ONLY;

    VkImage rawImg = VK_NULL_HANDLE;
    if (vmaCreateImage(allocator, &imgInfo, &imgAllocInfo, &rawImg, &bannerAlloc, nullptr) != VK_SUCCESS)
        throw std::runtime_error("Failed to create banner image.");
    bannerImage = vk::Image(rawImg);

    // One-shot copy to GPU
    auto cmds = device.allocateCommandBuffers(
        vk::CommandBufferAllocateInfo(commandPool, vk::CommandBufferLevel::ePrimary, 1));
    vk::CommandBuffer cmd = cmds[0];
    cmd.begin(vk::CommandBufferBeginInfo(vk::CommandBufferUsageFlagBits::eOneTimeSubmit));

    vk::ImageMemoryBarrier toDst(
        {}, vk::AccessFlagBits::eTransferWrite,
        vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
        bannerImage, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));
    cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe, vk::PipelineStageFlagBits::eTransfer, {}, {}, {}, toDst);

    vk::BufferImageCopy region(
        0, 0, 0,
        vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
        vk::Offset3D{0, 0, 0},
        vk::Extent3D{tex.width, tex.height, 1});
    cmd.copyBufferToImage(stagingBuf, bannerImage, vk::ImageLayout::eTransferDstOptimal, region);

    vk::ImageMemoryBarrier toRead(
        vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
        vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
        bannerImage, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));
    cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, {}, {}, toRead);

    cmd.end();
    graphicsQueue.submit(vk::SubmitInfo({}, {}, cmd), nullptr);
    graphicsQueue.waitIdle();
    device.freeCommandBuffers(commandPool, cmd);
    vmaDestroyBuffer(allocator, stagingBuf, stagingAlloc);

    bannerImageView = device.createImageView(vk::ImageViewCreateInfo(
        {}, bannerImage, vk::ImageViewType::e2D, vk::Format::eR8G8B8A8Srgb, {},
        vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)));

    vk::DescriptorImageInfo descImg(fieldSampler, bannerImageView, vk::ImageLayout::eShaderReadOnlyOptimal);
    device.updateDescriptorSets(vk::WriteDescriptorSet(
        bannerDescriptorSet, 0, 0, vk::DescriptorType::eCombinedImageSampler, descImg), {});
}

void Renderer::createMeshResources()
{
    boatMesh = uploadMesh(buildBoatMesh());
    buoyMesh = uploadMesh(buildBuoyMesh());
    bargeMesh = uploadMesh(buildBargeMesh());
    gantryMesh = uploadMesh(buildGantryMesh());
}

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

void Renderer::createGraphicsPipelines()
{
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

    vk::PipelineInputAssemblyStateCreateInfo inputAssembly(
        {}, vk::PrimitiveTopology::eTriangleList, VK_FALSE);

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

    vk::PipelineDepthStencilStateCreateInfo depthStencil(
        {},
        VK_TRUE,
        VK_TRUE,
        vk::CompareOp::eLess,
        VK_FALSE,
        VK_FALSE);

    vk::PipelineColorBlendAttachmentState colorBlendAttachment(VK_FALSE);
    colorBlendAttachment.colorWriteMask =
        vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
        vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;

    vk::PipelineColorBlendStateCreateInfo colorBlend(
        {}, VK_FALSE, vk::LogicOp::eCopy, colorBlendAttachment);

    // 1. Water 3D heightfield pipeline
    {
        auto vertCode = readShaderFile("water3d.vert.spv");
        auto fragCode = readShaderFile("water3d.frag.spv");
        vk::ShaderModule vertMod = createShaderModule(vertCode);
        vk::ShaderModule fragMod = createShaderModule(fragCode);

        vk::PipelineShaderStageCreateInfo stages[] = {
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex,   vertMod, "main"),
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, fragMod, "main"),
        };

        vk::PipelineVertexInputStateCreateInfo emptyInput;

        vk::PushConstantRange pushRange(
            vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
            0,
            sizeof(WaterPushConstants));

        waterPipelineLayout = device.createPipelineLayout(
            vk::PipelineLayoutCreateInfo({}, descriptorSetLayout, pushRange));

        vk::GraphicsPipelineCreateInfo info(
            {}, 2, stages, &emptyInput, &inputAssembly, nullptr,
            &viewportState, &rasterizer, &multisample, &depthStencil,
            &colorBlend, &dynamicState, waterPipelineLayout, renderPass, 0);

        auto res = device.createGraphicsPipeline(nullptr, info);
        if (res.result != vk::Result::eSuccess)
            throw std::runtime_error("Failed to create water3d pipeline.");
        waterPipeline = res.value;

        device.destroyShaderModule(vertMod);
        device.destroyShaderModule(fragMod);
    }

    // 2. 3D Mesh pipeline (boat & buoy)
    {
        auto vertCode = readShaderFile("mesh.vert.spv");
        auto fragCode = readShaderFile("mesh.frag.spv");
        vk::ShaderModule vertMod = createShaderModule(vertCode);
        vk::ShaderModule fragMod = createShaderModule(fragCode);

        vk::PipelineShaderStageCreateInfo stages[] = {
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex,   vertMod, "main"),
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, fragMod, "main"),
        };

        vk::VertexInputBindingDescription binding(
            0, sizeof(MeshVertex), vk::VertexInputRate::eVertex);

        vk::VertexInputAttributeDescription attrs[] = {
            vk::VertexInputAttributeDescription(0, 0, vk::Format::eR32G32B32Sfloat, offsetof(MeshVertex, pos)),
            vk::VertexInputAttributeDescription(1, 0, vk::Format::eR32G32B32Sfloat, offsetof(MeshVertex, normal)),
            vk::VertexInputAttributeDescription(2, 0, vk::Format::eR32G32B32Sfloat, offsetof(MeshVertex, color)),
            vk::VertexInputAttributeDescription(3, 0, vk::Format::eR32G32Sfloat, offsetof(MeshVertex, uv)),
        };

        vk::PipelineVertexInputStateCreateInfo meshInput({}, binding, attrs);

        vk::PushConstantRange pushRange(
            vk::ShaderStageFlagBits::eVertex,
            0,
            sizeof(MeshPushConstants));

        meshPipelineLayout = device.createPipelineLayout(
            vk::PipelineLayoutCreateInfo({}, descriptorSetLayout, pushRange));

        vk::GraphicsPipelineCreateInfo info(
            {}, 2, stages, &meshInput, &inputAssembly, nullptr,
            &viewportState, &rasterizer, &multisample, &depthStencil,
            &colorBlend, &dynamicState, meshPipelineLayout, renderPass, 0);

        auto res = device.createGraphicsPipeline(nullptr, info);
        if (res.result != vk::Result::eSuccess)
            throw std::runtime_error("Failed to create mesh pipeline.");
        meshPipeline = res.value;

        device.destroyShaderModule(vertMod);
        device.destroyShaderModule(fragMod);
    }


    // 3. Procedural Sky Dome pipeline (depth test/write disabled, drawn first)
    {
        auto vertCode = readShaderFile("sky.vert.spv");
        auto fragCode = readShaderFile("sky.frag.spv");
        vk::ShaderModule vertMod = createShaderModule(vertCode);
        vk::ShaderModule fragMod = createShaderModule(fragCode);

        vk::PipelineShaderStageCreateInfo stages[] = {
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex,   vertMod, "main"),
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, fragMod, "main"),
        };

        vk::PipelineVertexInputStateCreateInfo emptyInput;
        vk::PipelineDepthStencilStateCreateInfo noDepth(
            {}, VK_FALSE, VK_FALSE, vk::CompareOp::eAlways, VK_FALSE, VK_FALSE);

        vk::PushConstantRange pushRange(
            vk::ShaderStageFlagBits::eFragment, 0, sizeof(SkyPushConstants));

        skyPipelineLayout = device.createPipelineLayout(
            vk::PipelineLayoutCreateInfo({}, {}, pushRange));

        vk::GraphicsPipelineCreateInfo info(
            {}, 2, stages, &emptyInput, &inputAssembly, nullptr,
            &viewportState, &rasterizer, &multisample, &noDepth,
            &colorBlend, &dynamicState, skyPipelineLayout, renderPass, 0);

        auto res = device.createGraphicsPipeline(nullptr, info);
        if (res.result != vk::Result::eSuccess)
            throw std::runtime_error("Failed to create sky pipeline.");
        skyPipeline = res.value;

        device.destroyShaderModule(vertMod);
        device.destroyShaderModule(fragMod);
    }

    // 4. 3D Spray Particle pipeline (instanced alpha-blended billboards)
    {
        auto vertCode = readShaderFile("particle.vert.spv");
        auto fragCode = readShaderFile("particle.frag.spv");
        vk::ShaderModule vertMod = createShaderModule(vertCode);
        vk::ShaderModule fragMod = createShaderModule(fragCode);

        vk::PipelineShaderStageCreateInfo stages[] = {
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex,   vertMod, "main"),
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, fragMod, "main"),
        };

        vk::VertexInputBindingDescription binding(
            0, sizeof(ParticleVertex), vk::VertexInputRate::eInstance);

        vk::VertexInputAttributeDescription attrs[] = {
            vk::VertexInputAttributeDescription(0, 0, vk::Format::eR32G32B32Sfloat, offsetof(ParticleVertex, pos)),
            vk::VertexInputAttributeDescription(1, 0, vk::Format::eR32Sfloat,          offsetof(ParticleVertex, size)),
            vk::VertexInputAttributeDescription(2, 0, vk::Format::eR32Sfloat,          offsetof(ParticleVertex, alpha)),
        };

        vk::PipelineVertexInputStateCreateInfo pInput({}, binding, attrs);
        vk::PipelineDepthStencilStateCreateInfo pDepth(
            {}, VK_TRUE, VK_FALSE, vk::CompareOp::eLess, VK_FALSE, VK_FALSE);

        vk::PipelineColorBlendAttachmentState alphaBlend(
            VK_TRUE,
            vk::BlendFactor::eSrcAlpha, vk::BlendFactor::eOneMinusSrcAlpha, vk::BlendOp::eAdd,
            vk::BlendFactor::eOne, vk::BlendFactor::eOneMinusSrcAlpha, vk::BlendOp::eAdd,
            vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
            vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA);
        vk::PipelineColorBlendStateCreateInfo pBlend(
            {}, VK_FALSE, vk::LogicOp::eCopy, alphaBlend);

        vk::PushConstantRange pushRange(
            vk::ShaderStageFlagBits::eVertex, 0, sizeof(ParticlePushConstants));

        particlePipelineLayout = device.createPipelineLayout(
            vk::PipelineLayoutCreateInfo({}, {}, pushRange));

        vk::GraphicsPipelineCreateInfo info(
            {}, 2, stages, &pInput, &inputAssembly, nullptr,
            &viewportState, &rasterizer, &multisample, &pDepth,
            &pBlend, &dynamicState, particlePipelineLayout, renderPass, 0);

        auto res = device.createGraphicsPipeline(nullptr, info);
        if (res.result != vk::Result::eSuccess)
            throw std::runtime_error("Failed to create particle pipeline.");
        particlePipeline = res.value;

        device.destroyShaderModule(vertMod);
        device.destroyShaderModule(fragMod);
    }

    std::cout << "[Ignis] 3D sky, water, mesh & particle pipelines created." << std::endl;
}

void Renderer::createFramebuffers()
{
    framebuffers.resize(swapchainImageViews.size());

    for (size_t i = 0; i < swapchainImageViews.size(); ++i) {
        vk::ImageView attachments[] = { swapchainImageViews[i], depthImageView };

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
                                     const WaterPushConstants& waterPush,
                                     const Mat4& boatModel,
                                     const Mat4& buoyModel,
                                     const Mat4& bargeModel,
                                     const Mat4& gantryModel,
                                     const Vec3& camRight,
                                     const Vec3& camUp,
                                     uint32_t particleCount)
{
    cmd.begin(vk::CommandBufferBeginInfo{});

    FieldFrame& ff = fieldFrames[currentFrame];

    vk::ImageLayout oldLayout = ff.layoutInitialized
        ? vk::ImageLayout::eShaderReadOnlyOptimal
        : vk::ImageLayout::eUndefined;
    vk::PipelineStageFlags srcStage = ff.layoutInitialized
        ? (vk::PipelineStageFlagBits::eVertexShader | vk::PipelineStageFlagBits::eFragmentShader)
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
        vk::PipelineStageFlagBits::eVertexShader | vk::PipelineStageFlagBits::eFragmentShader,
        {}, {}, {}, toRead);

    ff.layoutInitialized = true;

    vk::ClearValue clearValues[2];
    clearValues[0] = vk::ClearValue(vk::ClearColorValue(0.42f, 0.68f, 0.88f, 1.0f));
    clearValues[1] = vk::ClearValue(vk::ClearDepthStencilValue(1.0f, 0));

    vk::RenderPassBeginInfo rpInfo(
        renderPass,
        framebuffers[imageIndex],
        vk::Rect2D({0, 0}, swapchainExtent),
        clearValues);

    cmd.beginRenderPass(rpInfo, vk::SubpassContents::eInline);

    vk::Viewport viewport(0.0f, 0.0f,
                          static_cast<float>(swapchainExtent.width),
                          static_cast<float>(swapchainExtent.height),
                          0.0f, 1.0f);
    cmd.setViewport(0, viewport);
    cmd.setScissor(0, vk::Rect2D({0, 0}, swapchainExtent));

    // 0. Draw Procedural Sky Dome
    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, skyPipeline);
    SkyPushConstants skyPush{Mat4::inverse(waterPush.viewProj)};
    cmd.pushConstants(
        skyPipelineLayout,
        vk::ShaderStageFlagBits::eFragment,
        0,
        vk::ArrayProxy<const SkyPushConstants>(skyPush));
    cmd.draw(3, 1, 0, 0);

    // 1. Draw 3D displaced water & terrain grid
    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, waterPipeline);
    cmd.bindDescriptorSets(
        vk::PipelineBindPoint::eGraphics,
        waterPipelineLayout, 0, descriptorSets[currentFrame], {});
    cmd.pushConstants(
        waterPipelineLayout,
        vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
        0,
        vk::ArrayProxy<const WaterPushConstants>(waterPush));

    uint32_t waterVertexCount = 6u * (WaterSim::GRID_W - 1u) * (WaterSim::GRID_H - 1u);
    cmd.draw(waterVertexCount, 1, 0, 0);

    // 2. Draw 3D Boat & Buoy meshes
    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, meshPipeline);
    cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, meshPipelineLayout, 0, bannerDescriptorSet, {});

    auto drawGpuMesh = [&](const GpuMesh& m, const Mat4& model) {
        MeshPushConstants mp{waterPush.viewProj, model};
        cmd.pushConstants(
            meshPipelineLayout,
            vk::ShaderStageFlagBits::eVertex,
            0,
            vk::ArrayProxy<const MeshPushConstants>(mp));
        vk::DeviceSize offset = 0;
        cmd.bindVertexBuffers(0, m.vertexBuffer, offset);
        cmd.bindIndexBuffer(m.indexBuffer, 0, vk::IndexType::eUint32);
        cmd.drawIndexed(m.indexCount, 1, 0, 0, 0);
    };

    drawGpuMesh(boatMesh, boatModel);
    drawGpuMesh(buoyMesh, buoyModel);
    drawGpuMesh(bargeMesh, bargeModel);
    drawGpuMesh(gantryMesh, gantryModel);

    // 3. Draw 3D Spray & Splash Particles
    if (particleCount > 0) {
        cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, particlePipeline);
        ParticlePushConstants pp{};
        pp.viewProj = waterPush.viewProj;
        pp.camRight[0] = camRight.x; pp.camRight[1] = camRight.y; pp.camRight[2] = camRight.z;
        pp.camUp[0]    = camUp.x;    pp.camUp[1]    = camUp.y;    pp.camUp[2]    = camUp.z;
        cmd.pushConstants(
            particlePipelineLayout,
            vk::ShaderStageFlagBits::eVertex,
            0,
            vk::ArrayProxy<const ParticlePushConstants>(pp));
        vk::DeviceSize pOff = 0;
        cmd.bindVertexBuffers(0, ff.particleBuffer, pOff);
        cmd.draw(6, particleCount, 0, 0);
    }

    cmd.endRenderPass();
    cmd.end();
}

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

bool Renderer::draw(const WaterSim& sim,
                    const WaterPushConstants& waterPush,
                    const Mat4& boatModel,
                    const Mat4& buoyModel,
                    const Mat4& bargeModel,
                    const Mat4& gantryModel,
                    const Vec3& camRight,
                    const Vec3& camUp)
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

    sim.packRGBA16F(static_cast<uint16_t*>(fieldFrames[currentFrame].mapped));

    const auto& pts = sim.particles();
    uint32_t particleCount = static_cast<uint32_t>(std::min<size_t>(pts.size(), 512));
    if (particleCount > 0) {
        auto* dst = static_cast<ParticleVertex*>(fieldFrames[currentFrame].particleMapped);
        for (uint32_t i = 0; i < particleCount; ++i) {
            dst[i].pos[0] = pts[i].x;
            dst[i].pos[1] = pts[i].y;
            dst[i].pos[2] = pts[i].z;
            dst[i].size   = pts[i].size;
            dst[i].alpha  = std::clamp(pts[i].life / pts[i].maxLife, 0.0f, 1.0f) * 0.85f;
        }
    }

    commandBuffers[currentFrame].reset();
    recordCommandBuffer(commandBuffers[currentFrame], imageIndex, waterPush, boatModel, buoyModel, bargeModel, gantryModel, camRight, camUp, particleCount);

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
    if (depthImageView) device.destroyImageView(depthImageView);
    if (depthImage)     vmaDestroyImage(allocator, depthImage, depthAlloc);
    depthImageView = nullptr;
    depthImage = nullptr;
    depthAlloc = nullptr;

    device.destroyPipeline(waterPipeline);
    device.destroyPipelineLayout(waterPipelineLayout);
    device.destroyPipeline(meshPipeline);
    device.destroyPipelineLayout(meshPipelineLayout);
    device.destroyPipeline(skyPipeline);
    device.destroyPipelineLayout(skyPipelineLayout);
    device.destroyPipeline(particlePipeline);
    device.destroyPipelineLayout(particlePipelineLayout);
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
    createDepthResources();
    createRenderPass();
    createGraphicsPipelines();
    createFramebuffers();
    createRenderFinishedSemaphores();

    framebufferResized = false;
}

void Renderer::cleanupSwapchain()
{
    for (auto fb : framebuffers)       device.destroyFramebuffer(fb);
    for (auto iv : swapchainImageViews) device.destroyImageView(iv);
    if (depthImageView) device.destroyImageView(depthImageView);
    if (depthImage)     vmaDestroyImage(allocator, depthImage, depthAlloc);
    device.destroyPipeline(waterPipeline);
    device.destroyPipelineLayout(waterPipelineLayout);
    device.destroyPipeline(meshPipeline);
    device.destroyPipelineLayout(meshPipelineLayout);
    device.destroyPipeline(skyPipeline);
    device.destroyPipelineLayout(skyPipelineLayout);
    device.destroyPipeline(particlePipeline);
    device.destroyPipelineLayout(particlePipelineLayout);
    device.destroyRenderPass(renderPass);
    device.destroySwapchainKHR(swapchain);
}

void Renderer::destroy()
{
    device.waitIdle();

    cleanupSwapchain();

    destroyMesh(boatMesh);
    destroyMesh(buoyMesh);
    destroyMesh(bargeMesh);
    destroyMesh(gantryMesh);
    if (bannerImageView) device.destroyImageView(bannerImageView);
    if (bannerImage)     vmaDestroyImage(allocator, bannerImage, bannerAlloc);

    for (auto& f : fieldFrames) {
        if (f.imageView)     device.destroyImageView(f.imageView);
        if (f.image)         vmaDestroyImage(allocator, f.image, f.imageAlloc);
        if (f.stagingBuffer)  vmaDestroyBuffer(allocator, f.stagingBuffer, f.stagingAlloc);
        if (f.particleBuffer) vmaDestroyBuffer(allocator, f.particleBuffer, f.particleAlloc);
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

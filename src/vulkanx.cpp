#define VMA_IMPLEMENTATION

#include "vulkanx.h"

#define VKX_CHECK(call)                   \
    do {                                  \
        VkResult result = (call);         \
        if (result != VK_SUCCESS) {       \
            return result;                \
        }                                 \
    } while (0)


VKAPI_ATTR VkResult VKAPI_CALL vkxCreateDevice(VkInstance instance, const VkxDeviceCreateInfo *pCreateInfo, VkxDevice *pDevice)
{
    uint32_t adapter_count = 0;
    VKX_CHECK(vkEnumeratePhysicalDevices(instance, &adapter_count, 0));
    VkPhysicalDevice adapters[32];
    VKX_CHECK(vkEnumeratePhysicalDevices(instance, &adapter_count, adapters));

    for(uint32_t i = 0; i < adapter_count; i++)
    {
        VkPhysicalDevice adapter = adapters[i];
        uint32_t queue_fam_prop_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(adapter, &queue_fam_prop_count, 0);
        VkQueueFamilyProperties queue_fam_props[32];
        vkGetPhysicalDeviceQueueFamilyProperties(adapter, &queue_fam_prop_count, queue_fam_props);
        
        bool found_adapter = false;
        for(int j = 0; j < queue_fam_prop_count; j++)
        {
            VkQueueFamilyProperties queue_fam_prop = queue_fam_props[j];
            if((queue_fam_prop.queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)))
            {
                VkBool32 supported = false;
                VKX_CHECK(vkGetPhysicalDeviceSurfaceSupportKHR(adapter, j, pCreateInfo->surface, &supported));
                if(supported)
                {
                    pDevice->queueFamilyIndex = j;
                    found_adapter = true;
                    break;
                }
            }
        }

        if(found_adapter)
        {
            pDevice->physicalDevice = adapter;
            break;
        }
    }

    float queue_priority[1] = {1.0f};
    VkDeviceQueueCreateInfo queue_info = {};
    queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_info.queueCount = 1;
    queue_info.pQueuePriorities = queue_priority;
    queue_info.queueFamilyIndex = pDevice->queueFamilyIndex;

    VkPhysicalDeviceDynamicRenderingFeatures dynamic_rendering = {};
    dynamic_rendering.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES;
    dynamic_rendering.dynamicRendering = VK_TRUE;
    
    VkPhysicalDeviceSynchronization2FeaturesKHR sync2 = {};
    sync2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR;
    sync2.pNext = &dynamic_rendering;
    sync2.synchronization2 = VK_TRUE;
    
    const char *device_enabled_extension[1] = {"VK_KHR_swapchain"};
    VkDeviceCreateInfo dev_info = {};
    dev_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dev_info.pNext = &sync2;
    dev_info.enabledExtensionCount = 1;
    dev_info.ppEnabledExtensionNames = device_enabled_extension;
    dev_info.queueCreateInfoCount = 1;
    dev_info.pQueueCreateInfos = &queue_info;
    
    VKX_CHECK(vkCreateDevice(pDevice->physicalDevice, &dev_info, 0, &pDevice->device));
    vkGetDeviceQueue(pDevice->device, pDevice->queueFamilyIndex, 0, &pDevice->queue);

    VkPipelineCacheCreateInfo cache_info = {};
    cache_info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    
    vkCreatePipelineCache(pDevice->device, &cache_info, 0, &pDevice->pipeCache);

    VmaAllocatorCreateInfo alloc_create_info = {};
    alloc_create_info.vulkanApiVersion = VK_API_VERSION_1_3;
    alloc_create_info.instance = instance;
    alloc_create_info.physicalDevice = pDevice->physicalDevice;
    alloc_create_info.device = pDevice->device;

    VKX_CHECK(vmaCreateAllocator(&alloc_create_info, &pDevice->memAlloc));
    
    VkFenceCreateInfo fence_info = {};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    VkSemaphoreCreateInfo sema_info = {};
    sema_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    for(int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
    {
        VKX_CHECK(vkCreateFence(pDevice->device, &fence_info, 0, &pDevice->fences[i]));
        VKX_CHECK(vkCreateSemaphore(pDevice->device, &sema_info, 0, &pDevice->acqSemas[i]));
        VKX_CHECK(vkCreateSemaphore(pDevice->device, &sema_info, 0, &pDevice->presSemas[i]));
    }
    
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkxCreateSwapchain(VkxDevice device, VkSurfaceKHR surface, VkxSwapchain *pSwapchain)
{
    VkSurfaceCapabilitiesKHR surf_caps = {0};
    VKX_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device.physicalDevice, surface, &surf_caps));
    
    pSwapchain->imageCount = surf_caps.minImageCount + 1;
    if((pSwapchain->imageCount > surf_caps.maxImageCount) && (surf_caps.maxImageCount > 0))
    {
        pSwapchain->imageCount = surf_caps.maxImageCount;
    }

    pSwapchain->extent = surf_caps.currentExtent;
    uint32_t surf_format_count = 0;
    VKX_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(device.physicalDevice, surface, &surf_format_count, 0));
    VkSurfaceFormatKHR surf_formats[32];
    VKX_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(device.physicalDevice, surface, &surf_format_count, surf_formats));
    pSwapchain->format = surf_formats[0].format;

    VkSwapchainCreateInfoKHR swap_info = {};
    swap_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swap_info.surface = surface;
    swap_info.minImageCount = pSwapchain->imageCount;
    swap_info.imageFormat = surf_formats[0].format;
    swap_info.imageColorSpace = surf_formats[0].colorSpace;
    swap_info.imageExtent = surf_caps.currentExtent;
    swap_info.imageArrayLayers = 1;
    swap_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    swap_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swap_info.preTransform = surf_caps.currentTransform;
    swap_info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    swap_info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    swap_info.clipped = VK_TRUE;

    VKX_CHECK(vkCreateSwapchainKHR(device.device, &swap_info, 0, &pSwapchain->swapchain));

    uint32_t swap_img_count = 0;
    VKX_CHECK(vkGetSwapchainImagesKHR(device.device, pSwapchain->swapchain, &swap_img_count, 0));
    VKX_CHECK(vkGetSwapchainImagesKHR(device.device, pSwapchain->swapchain, &swap_img_count, pSwapchain->swapchainImages));

    VkImageViewCreateInfo img_view_info = {};
    img_view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    img_view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    img_view_info.format = surf_formats[0].format;
    img_view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    img_view_info.subresourceRange.levelCount = 1;
    img_view_info.subresourceRange.layerCount = 1;

    for(uint32_t i = 0; i < swap_img_count; i++)
    {
        img_view_info.image = pSwapchain->swapchainImages[i];
        VKX_CHECK(vkCreateImageView(device.device, &img_view_info, 0, &pSwapchain->swapchainImageViews[i]));
    }

    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkxCreateCommandStructs(VkxDevice device, VkxCommandStructs *pCommandStructs)
{
    VkCommandPoolCreateInfo pool_info = {};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = device.queueFamilyIndex;
    
    VKX_CHECK(vkCreateCommandPool(device.device, &pool_info, 0, &pCommandStructs->cmdPool));

    VkCommandBufferAllocateInfo cmd_info = {};
    cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmd_info.commandPool = pCommandStructs->cmdPool;
    cmd_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmd_info.commandBufferCount = MAX_FRAMES_IN_FLIGHT;

    VKX_CHECK(vkAllocateCommandBuffers(device.device, &cmd_info, pCommandStructs->cmdBuffers));
    pCommandStructs->frameIndex = 0;

    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkxCreateBuffer(VkxDevice device, const VkxBufferCreateInfo *pCreateInfo, VkxBuffer *pBuffer)
{
    VkBufferCreateInfo buffer_info = {};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = pCreateInfo->size;
    buffer_info.usage = pCreateInfo->usage;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    
    VmaAllocationCreateInfo buffer_alloc_info = {};
    buffer_alloc_info.preferredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    buffer_alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
    
    if(pCreateInfo->hostVisible)
        buffer_alloc_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;

    VKX_CHECK(vmaCreateBuffer(device.memAlloc, &buffer_info,
                              &buffer_alloc_info, &pBuffer->buffer,
                              &pBuffer->allocation, 0));

    if(pCreateInfo->hostVisible)
        vmaMapMemory(device.memAlloc, pBuffer->allocation, &pBuffer->data);
    
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkxDestroyBuffer(VkxDevice device, VkxBuffer buffer)
{
    if(buffer.data)
    {
        vmaUnmapMemory(device.memAlloc, buffer.allocation);
    }
    vmaDestroyBuffer(device.memAlloc, buffer.buffer, buffer.allocation);
}

VKAPI_ATTR VkResult VKAPI_CALL vkxResetFences(VkxDevice device, VkxCommandStructs commandStructs)
{
    VKX_CHECK(vkWaitForFences(device.device, 1, &device.fences[commandStructs.frameIndex], 0, UINT64_MAX));
    return vkResetFences(device.device, 1, &device.fences[commandStructs.frameIndex]);
}

VKAPI_ATTR VkResult VKAPI_CALL vkxAcquireNextImage(VkxDevice device, VkxCommandStructs commandStructs, VkxSwapchain swapchain, uint32_t *pImageIndex)
{
    /*
    VKX_CHECK(vkWaitForFences(device.device, 1, &device.fences[commandStructs.frameIndex], 0, UINT64_MAX));
    VKX_CHECK(vkResetFences(device.device, 1, &device.fences[commandStructs.frameIndex]));
    */
    return vkAcquireNextImageKHR(device.device, swapchain.swapchain, UINT64_MAX, device.acqSemas[commandStructs.frameIndex], 0, pImageIndex);
}

VKAPI_ATTR void VKAPI_CALL vkxGetRawCommandBuffer(VkxCommandStructs commandStructs, VkCommandBuffer *pCommandBuffer)
{
    *pCommandBuffer = commandStructs.cmdBuffers[commandStructs.frameIndex];
}

VKAPI_ATTR void VKAPI_CALL vkxIncrementCommandStructs(VkxCommandStructs *pCommandStructs)
{
    pCommandStructs->frameIndex = (pCommandStructs->frameIndex + 1) % MAX_FRAMES_IN_FLIGHT;
}

VKAPI_ATTR VkResult VKAPI_CALL vkxBeginCommandBuffer(VkCommandBuffer commandBuffer)
{
    VkCommandBufferBeginInfo begin = {};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    return vkBeginCommandBuffer(commandBuffer, &begin);
}

VKAPI_ATTR VkResult VKAPI_CALL vkxEndCommandBuffer(VkCommandBuffer commandBuffer)
{
    return vkEndCommandBuffer(commandBuffer);
}

VKAPI_ATTR void VKAPI_CALL vkxCmdTransitionImage(VkCommandBuffer cmd, VkxImageTransitionInfo *pImageTransitionInfo)
{
    VkImageMemoryBarrier2 imageBarrier {};
    imageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;

    imageBarrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    imageBarrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    imageBarrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    imageBarrier.dstAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;

    imageBarrier.oldLayout = pImageTransitionInfo->oldLayout;
    imageBarrier.newLayout = pImageTransitionInfo->newLayout;
    imageBarrier.image = pImageTransitionInfo->image;

    VkImageAspectFlags aspectMask = (pImageTransitionInfo->newLayout == VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    imageBarrier.subresourceRange.aspectMask = aspectMask;
    imageBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
    imageBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;

    VkDependencyInfo depInfo {};
    depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;

    depInfo.imageMemoryBarrierCount = 1;
    depInfo.pImageMemoryBarriers = &imageBarrier;

    vkCmdPipelineBarrier2(cmd, &depInfo);   
}

VKAPI_ATTR void VKAPI_CALL vkxCopyImageToImage(VkCommandBuffer cmd, VkImage srcImage, VkImage dstImage, VkExtent2D srcSize, VkExtent2D dstSize)
{
    VkImageBlit2 blitRegion = {};
    blitRegion.sType = VK_STRUCTURE_TYPE_IMAGE_BLIT_2;
    
    blitRegion.srcOffsets[1].x = srcSize.width;
    blitRegion.srcOffsets[1].y = srcSize.height;
    blitRegion.srcOffsets[1].z = 1;
    
    blitRegion.dstOffsets[1].x = dstSize.width;
    blitRegion.dstOffsets[1].y = dstSize.height;
    blitRegion.dstOffsets[1].z = 1;
    
    blitRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blitRegion.srcSubresource.baseArrayLayer = 0;
    blitRegion.srcSubresource.layerCount = 1;
    blitRegion.srcSubresource.mipLevel = 0;
    
    blitRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blitRegion.dstSubresource.baseArrayLayer = 0;
    blitRegion.dstSubresource.layerCount = 1;
    blitRegion.dstSubresource.mipLevel = 0;
    
    VkBlitImageInfo2 blitInfo = {};
    blitInfo.sType = VK_STRUCTURE_TYPE_BLIT_IMAGE_INFO_2;
    blitInfo.dstImage = dstImage;
    blitInfo.dstImageLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    blitInfo.srcImage = srcImage;
    blitInfo.srcImageLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    blitInfo.filter = VK_FILTER_LINEAR;
    blitInfo.regionCount = 1;
    blitInfo.pRegions = &blitRegion;
    
    vkCmdBlitImage2(cmd, &blitInfo);
}


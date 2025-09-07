#ifndef VULKANX_H
#define VULKANX_H

#define MAX_SWAPCHAIN_IMAGES 16
#define MAX_FRAMES_IN_FLIGHT 2

#include <vulkan/vulkan.h>
#include "vk_mem_alloc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct VkxDevice
{
    VkPhysicalDevice physicalDevice;
    VkDevice device;
    VkQueue queue;
    uint32_t queueFamilyIndex;
    VmaAllocator memAlloc;
    VkPipelineCache pipeCache;

    VkFence fences[MAX_FRAMES_IN_FLIGHT];
    VkSemaphore acqSemas[MAX_FRAMES_IN_FLIGHT];
    VkSemaphore presSemas[MAX_FRAMES_IN_FLIGHT];
} VkxDevice;

typedef enum
{
    VKX_PHYSICAL_DEVICE_TYPE_DEFAULT = 0
} VkxPhysicalDeviceType;

typedef struct VkxDeviceCreateInfo
{
    VkxPhysicalDeviceType physicalDeviceType;
    VkSurfaceKHR surface;
} VkxDeviceCreateInfo;

typedef struct VkxSwapchain
{
    VkSwapchainKHR swapchain;
    uint32_t imageCount;
    VkImage swapchainImages[MAX_SWAPCHAIN_IMAGES];
    VkImageView swapchainImageViews[MAX_SWAPCHAIN_IMAGES];
    VkExtent2D extent;
    VkFormat format;
} VkxSwapchain;

typedef struct VkxCommandStructs
{
    VkCommandPool cmdPool;
    VkCommandBuffer cmdBuffers[MAX_FRAMES_IN_FLIGHT];
    uint32_t frameIndex;
} VkxCommandStructs;

typedef struct VkxBuffer
{
    VkBuffer buffer;
    VmaAllocation allocation;
    void *data;
} VkxBuffer;

typedef struct VkxBufferCreateInfo
{
    VkDeviceSize size;
    VkBufferUsageFlags usage;
    VkBool32 hostVisible;
} VkxBufferCreateInfo;

typedef struct VkxImageTransitionInfo
{
    VkImageLayout oldLayout;
    VkImageLayout newLayout;
    VkImage image;
} VkxImageTransitionInfo;

VKAPI_ATTR VkResult VKAPI_CALL vkxCreateDevice(VkInstance instance, const VkxDeviceCreateInfo *pCreateInfo, VkxDevice *pDevice);
VKAPI_ATTR VkResult VKAPI_CALL vkxCreateSwapchain(VkxDevice device, VkSurfaceKHR surface, VkxSwapchain *pSwapchain);
VKAPI_ATTR VkResult VKAPI_CALL vkxCreateCommandStructs(VkxDevice device, VkxCommandStructs *pCommandStructs);
VKAPI_ATTR VkResult VKAPI_CALL vkxCreateBuffer(VkxDevice device, const VkxBufferCreateInfo *pCreateInfo, VkxBuffer *pBuffer);
VKAPI_ATTR void VKAPI_CALL vkxDestroyBuffer(VkxDevice device, VkxBuffer buffer);

VKAPI_ATTR VkResult VKAPI_CALL vkxResetFences(VkxDevice device, VkxCommandStructs commandStructs);
VKAPI_ATTR VkResult VKAPI_CALL vkxAcquireNextImage(VkxDevice device, VkxCommandStructs commandStructs, VkxSwapchain swapchain, uint32_t *pImageIndex);

VKAPI_ATTR void VKAPI_CALL vkxGetRawCommandBuffer(VkxCommandStructs commandStructs, VkCommandBuffer *pCommandBuffer);
VKAPI_ATTR void VKAPI_CALL vkxIncrementCommandStructs(VkxCommandStructs *pCommandStructs);

VKAPI_ATTR VkResult VKAPI_CALL vkxBeginCommandBuffer(VkCommandBuffer commandBuffer);
VKAPI_ATTR VkResult VKAPI_CALL vkxEndCommandBuffer(VkCommandBuffer commandBuffer);

VKAPI_ATTR void VKAPI_CALL vkxCmdTransitionImage(VkCommandBuffer cmd, VkxImageTransitionInfo *pImageTransitionInfo);
VKAPI_ATTR void VKAPI_CALL vkxCopyImageToImage(VkCommandBuffer cmd, VkImage srcImage, VkImage dstImage, VkExtent2D srcSize, VkExtent2D dstSize);

#ifdef __cplusplus
}
#endif

#endif//VULKANX_H

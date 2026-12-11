#include "vk_gtop_hook.h"

namespace gfxstream {
namespace host{
namespace vk {

PFN_vkAllocateMemory origin_vkAllocateMemory_system_loader = nullptr;
PFN_vkFreeMemory origin_vkFreeMemory_system_loader = nullptr;
PFN_vkCreateImage origin_vkCreateImage_system_loader = nullptr;
PFN_vkDestroyImage origin_vkDestroyImage_system_loader = nullptr;
PFN_vkCreateImageView origin_vkCreateImageView_system_loader = nullptr;
PFN_vkDestroyImageView origin_vkDestroyImageView_system_loader = nullptr;
PFN_vkCreateBuffer origin_vkCreateBuffer_system_loader = nullptr;
PFN_vkDestroyBuffer origin_vkDestroyBuffer_system_loader = nullptr;
PFN_vkCreateBufferView origin_vkCreateBufferView_system_loader = nullptr;
PFN_vkDestroyBufferView origin_vkDestroyBufferView_system_loader = nullptr;

PFN_vkAllocateMemory origin_vkAllocateMemory_instance = nullptr;
PFN_vkFreeMemory origin_vkFreeMemory_instance = nullptr;
PFN_vkCreateImage origin_vkCreateImage_instance = nullptr;
PFN_vkDestroyImage origin_vkDestroyImage_instance = nullptr;
PFN_vkCreateImageView origin_vkCreateImageView_instance = nullptr;
PFN_vkDestroyImageView origin_vkDestroyImageView_instance = nullptr;
PFN_vkCreateBuffer origin_vkCreateBuffer_instance = nullptr;
PFN_vkDestroyBuffer origin_vkDestroyBuffer_instance = nullptr;
PFN_vkCreateBufferView origin_vkCreateBufferView_instance = nullptr;
PFN_vkDestroyBufferView origin_vkDestroyBufferView_instance = nullptr;

PFN_vkAllocateMemory origin_vkAllocateMemory_device = nullptr;
PFN_vkFreeMemory origin_vkFreeMemory_device = nullptr;
PFN_vkCreateImage origin_vkCreateImage_device = nullptr;
PFN_vkDestroyImage origin_vkDestroyImage_device = nullptr;
PFN_vkCreateImageView origin_vkCreateImageView_device = nullptr;
PFN_vkDestroyImageView origin_vkDestroyImageView_device = nullptr;
PFN_vkCreateBuffer origin_vkCreateBuffer_device = nullptr;
PFN_vkDestroyBuffer origin_vkDestroyBuffer_device = nullptr;
PFN_vkCreateBufferView origin_vkCreateBufferView_device = nullptr;
PFN_vkDestroyBufferView origin_vkDestroyBufferView_device = nullptr;


std::set<uint32_t> importMemoryFeatures = {
    VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR,
    VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID,
    VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR,
    VK_STRUCTURE_TYPE_IMPORT_MEMORY_METAL_HANDLE_INFO_EXT,
};

bool isImportMemory(const VkMemoryAllocateInfo* pAllocateInfo) {
    if (!pAllocateInfo) return false;

    VkBaseOutStructure* current = (VkBaseOutStructure*)(pAllocateInfo->pNext);
    while (current) {
        if (importMemoryFeatures.count(current->sType)) {
            return true;
        }
        current = (VkBaseOutStructure*)(current->pNext);
    }
    return false;
}


/*************************************************************************************************/

static VkResult VKAPI_CALL gtop_vkAllocateMemory_system_loader(
    VkDevice device, const VkMemoryAllocateInfo *pAllocateInfo,
    const VkAllocationCallbacks *pAllocator, VkDeviceMemory *pMemory) {

    auto res = origin_vkAllocateMemory_system_loader(device, pAllocateInfo, pAllocator, pMemory);
    if (res == VK_SUCCESS && !isImportMemory(pAllocateInfo)) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_MEMORY_VK,
                                0, (int64_t)device, (int64_t)*pMemory, (int64_t)pAllocateInfo->allocationSize);
    }

    return res;
}

static void VKAPI_CALL gtop_vkFreeMemory_system_loader(VkDevice device, VkDeviceMemory memory,
                                    const VkAllocationCallbacks *pAllocator) {
    if (memory == VK_NULL_HANDLE) return;
    origin_vkFreeMemory_system_loader(device, memory, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_MEMORY_VK,
                                0, (int64_t)device, (int64_t)memory, 0);
}

static VkResult VKAPI_CALL gtop_vkCreateImage_system_loader(VkDevice device, const VkImageCreateInfo *pCreateInfo,
              const VkAllocationCallbacks *pAllocator, VkImage *pImage) {

    auto res = origin_vkCreateImage_system_loader(device, pCreateInfo, pAllocator, pImage);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_IMAGE,
                                0, (int64_t)device, (int64_t)*pImage, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyImage_system_loader(VkDevice device, VkImage image,
                                      const VkAllocationCallbacks *pAllocator) {
    if (image == VK_NULL_HANDLE) return;
    origin_vkDestroyImage_system_loader(device, image, pAllocator);

    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_IMAGE,
                                0, (int64_t)device, (int64_t)image, 1);
}

static VkResult VKAPI_CALL gtop_vkCreateImageView_system_loader(VkDevice device, const VkImageViewCreateInfo *pCreateInfo,
              const VkAllocationCallbacks *pAllocator, VkImageView *pImageView) {

    auto res = origin_vkCreateImageView_system_loader(device, pCreateInfo, pAllocator, pImageView);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_IMAGE_VIEW,
                                0, (int64_t)device, (int64_t)*pImageView, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyImageView_system_loader(VkDevice device, VkImageView imageView,
                                      const VkAllocationCallbacks *pAllocator) {
    if (imageView == VK_NULL_HANDLE) return;
    origin_vkDestroyImageView_system_loader(device, imageView, pAllocator);

    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_IMAGE_VIEW,
                                0, (int64_t)device, (int64_t)imageView, 1);
}

static VkResult VKAPI_CALL gtop_vkCreateBuffer_system_loader(VkDevice device, const VkBufferCreateInfo *pCreateInfo,
              const VkAllocationCallbacks *pAllocator, VkBuffer *pBuffer) {

    auto res = origin_vkCreateBuffer_system_loader(device, pCreateInfo, pAllocator, pBuffer);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_BUFFER,
                                0, (int64_t)device, (int64_t)*pBuffer, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyBuffer_system_loader(VkDevice device, VkBuffer buffer,
                                      const VkAllocationCallbacks *pAllocator) {
    if (buffer == VK_NULL_HANDLE) return;
    origin_vkDestroyBuffer_system_loader(device, buffer, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_BUFFER,
                                0, (int64_t)device, (int64_t)buffer, 1);
}

static VkResult VKAPI_CALL gtop_vkCreateBufferView_system_loader(VkDevice device, const VkBufferViewCreateInfo *pCreateInfo,
              const VkAllocationCallbacks *pAllocator, VkBufferView *pBufferView) {

    auto res = origin_vkCreateBufferView_system_loader(device, pCreateInfo, pAllocator, pBufferView);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_BUFFER_VIEW,
                                0, (int64_t)device, (int64_t)*pBufferView, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyBufferView_system_loader(VkDevice device, VkBufferView bufferView,
                                      const VkAllocationCallbacks *pAllocator) {
    if (bufferView == VK_NULL_HANDLE) return;
    origin_vkDestroyBufferView_system_loader(device, bufferView, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_BUFFER_VIEW,
                                0, (int64_t)device, (int64_t)bufferView, 1);
}

/*************************************************************************************************/

static VkResult VKAPI_CALL gtop_vkAllocateMemory_instance(
    VkDevice device, const VkMemoryAllocateInfo *pAllocateInfo,
    const VkAllocationCallbacks *pAllocator, VkDeviceMemory *pMemory) {

    auto res = origin_vkAllocateMemory_instance(device, pAllocateInfo, pAllocator, pMemory);
    if (res == VK_SUCCESS && !isImportMemory(pAllocateInfo)) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_MEMORY_VK,
                                0, (int64_t)device, (int64_t)*pMemory, (int64_t)pAllocateInfo->allocationSize);
    }
    return res;
}

static void VKAPI_CALL gtop_vkFreeMemory_instance(VkDevice device, VkDeviceMemory memory,
                                    const VkAllocationCallbacks *pAllocator) {
    if (memory == VK_NULL_HANDLE) return;
    origin_vkFreeMemory_instance(device, memory, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_MEMORY_VK,
                                0, (int64_t)device, (int64_t)memory, 0);
}

static VkResult VKAPI_CALL gtop_vkCreateImage_instance(VkDevice device, const VkImageCreateInfo *pCreateInfo,
              const VkAllocationCallbacks *pAllocator, VkImage *pImage) {

    auto res = origin_vkCreateImage_instance(device, pCreateInfo, pAllocator, pImage);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_IMAGE,
                                0, (int64_t)device, (int64_t)*pImage, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyImage_instance(VkDevice device, VkImage image,
                                      const VkAllocationCallbacks *pAllocator) {
    if (image == VK_NULL_HANDLE) return;
    origin_vkDestroyImage_instance(device, image, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_IMAGE, 
                                0, (int64_t)device, (int64_t)image, 1);
}


static VkResult VKAPI_CALL gtop_vkCreateImageView_instance(VkDevice device, const VkImageViewCreateInfo *pCreateInfo,
    const VkAllocationCallbacks *pAllocator, VkImageView *pImageView) {

    auto res = origin_vkCreateImageView_instance(device, pCreateInfo, pAllocator, pImageView);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_IMAGE_VIEW,
                                0, (int64_t)device, (int64_t)*pImageView, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyImageView_instance(VkDevice device, VkImageView imageView,
                            const VkAllocationCallbacks *pAllocator) {
    if (imageView == VK_NULL_HANDLE) return;
    origin_vkDestroyImageView_instance(device, imageView, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_IMAGE_VIEW,
                                0, (int64_t)device, (int64_t)imageView, 1);
}

static VkResult VKAPI_CALL gtop_vkCreateBuffer_instance(VkDevice device, const VkBufferCreateInfo *pCreateInfo,
              const VkAllocationCallbacks *pAllocator, VkBuffer *pBuffer) {

    auto res = origin_vkCreateBuffer_system_loader(device, pCreateInfo, pAllocator, pBuffer);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_BUFFER,
                                0, (int64_t)device, (int64_t)*pBuffer, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyBuffer_instance(VkDevice device, VkBuffer buffer,
                                      const VkAllocationCallbacks *pAllocator) {
    if (buffer == VK_NULL_HANDLE) return;
    origin_vkDestroyBuffer_system_loader(device, buffer, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_BUFFER,
                                0, (int64_t)device, (int64_t)buffer, 1);
}

static VkResult VKAPI_CALL gtop_vkCreateBufferView_instance(VkDevice device, const VkBufferViewCreateInfo *pCreateInfo,
              const VkAllocationCallbacks *pAllocator, VkBufferView *pBufferView) {

    auto res = origin_vkCreateBufferView_system_loader(device, pCreateInfo, pAllocator, pBufferView);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_BUFFER_VIEW,
                                0, (int64_t)device, (int64_t)*pBufferView, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyBufferView_instance(VkDevice device, VkBufferView bufferView,
                                      const VkAllocationCallbacks *pAllocator) {
    if (bufferView == VK_NULL_HANDLE) return;
    origin_vkDestroyBufferView_system_loader(device, bufferView, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_BUFFER_VIEW,
                                0, (int64_t)device, (int64_t)bufferView, 1);
}

/*************************************************************************************************/

static VkResult VKAPI_CALL gtop_vkAllocateMemory_device(
    VkDevice device, const VkMemoryAllocateInfo *pAllocateInfo,
    const VkAllocationCallbacks *pAllocator, VkDeviceMemory *pMemory) {

    auto res = origin_vkAllocateMemory_device(device, pAllocateInfo, pAllocator, pMemory);
    if (res == VK_SUCCESS && !isImportMemory(pAllocateInfo)) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_MEMORY_VK,
                                0, (int64_t)device, (int64_t)*pMemory, (int64_t)pAllocateInfo->allocationSize);
    }
    return res;
}

static void VKAPI_CALL gtop_vkFreeMemory_device(VkDevice device, VkDeviceMemory memory,
                                    const VkAllocationCallbacks *pAllocator) {

    if (memory == VK_NULL_HANDLE) return;
    origin_vkFreeMemory_device(device, memory, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_MEMORY_VK,
                                0, (int64_t)device, (int64_t)memory, 0);
}

static VkResult VKAPI_CALL gtop_vkCreateImage_device(VkDevice device, const VkImageCreateInfo *pCreateInfo,
              const VkAllocationCallbacks *pAllocator, VkImage *pImage) {

    auto res = origin_vkCreateImage_device(device, pCreateInfo, pAllocator, pImage);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_IMAGE,
                                0, (int64_t)device, (int64_t)*pImage, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyImage_device(VkDevice device, VkImage image,
                                      const VkAllocationCallbacks *pAllocator) {
    if (image == VK_NULL_HANDLE) return;
    origin_vkDestroyImage_device(device, image, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_IMAGE,
                                0, (int64_t)device, (int64_t)image, 1);
}

static VkResult VKAPI_CALL gtop_vkCreateImageView_device(VkDevice device, const VkImageViewCreateInfo *pCreateInfo,
    const VkAllocationCallbacks *pAllocator, VkImageView *pImageView) {

    auto res = origin_vkCreateImageView_device(device, pCreateInfo, pAllocator, pImageView);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_IMAGE_VIEW,
                                0, (int64_t)device, (int64_t)*pImageView, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyImageView_device(VkDevice device, VkImageView imageView,
                            const VkAllocationCallbacks *pAllocator) {
    if (imageView == VK_NULL_HANDLE) return;
    origin_vkDestroyImageView_device(device, imageView, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_IMAGE_VIEW,
                                0, (int64_t)device, (int64_t)imageView, 1);
}

static VkResult VKAPI_CALL gtop_vkCreateBuffer_device(VkDevice device, const VkBufferCreateInfo *pCreateInfo,
              const VkAllocationCallbacks *pAllocator, VkBuffer *pBuffer) {

    auto res = origin_vkCreateBuffer_system_loader(device, pCreateInfo, pAllocator, pBuffer);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_BUFFER,
                                0, (int64_t)device, (int64_t)*pBuffer, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyBuffer_device(VkDevice device, VkBuffer buffer,
                                      const VkAllocationCallbacks *pAllocator) {
    if (buffer == VK_NULL_HANDLE) return;
    origin_vkDestroyBuffer_system_loader(device, buffer, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_BUFFER,
                                0, (int64_t)device, (int64_t)buffer, 1);
}

static VkResult VKAPI_CALL gtop_vkCreateBufferView_device(VkDevice device, const VkBufferViewCreateInfo *pCreateInfo,
              const VkAllocationCallbacks *pAllocator, VkBufferView *pBufferView) {

    auto res = origin_vkCreateBufferView_system_loader(device, pCreateInfo, pAllocator, pBufferView);
    if (res == VK_SUCCESS) {
        android::base::gtopTraceGraphicResourceCreate(0, android::base::GTOP_VK_BUFFER_VIEW,
                                0, (int64_t)device, (int64_t)*pBufferView, 1);
    }
    return res;
}

static void VKAPI_CALL gtop_vkDestroyBufferView_device(VkDevice device, VkBufferView bufferView,
                                      const VkAllocationCallbacks *pAllocator) {
    if (bufferView == VK_NULL_HANDLE) return;
    origin_vkDestroyBufferView_system_loader(device, bufferView, pAllocator);
    android::base::gtopTraceGraphicResourceDestroy(0, android::base::GTOP_VK_BUFFER_VIEW,
                                0, (int64_t)device, (int64_t)bufferView, 1);
}

/*************************************************************************************************/



void VkGtopHookInitSystemLoader(VulkanDispatch* vk) {
    int gtop_level = android::base::getGtopLevel();
    if (gtop_level == 0) return;
    if (gtop_level >= 1) {
        if (!origin_vkAllocateMemory_system_loader)
            origin_vkAllocateMemory_system_loader = vk->vkAllocateMemory;
        vk->vkAllocateMemory = &gtop_vkAllocateMemory_system_loader;
        if (!origin_vkFreeMemory_system_loader)
            origin_vkFreeMemory_system_loader = vk->vkFreeMemory;
        vk->vkFreeMemory = &gtop_vkFreeMemory_system_loader;
    }
    if (gtop_level >= 2) {
        if (!origin_vkCreateImage_system_loader)
            origin_vkCreateImage_system_loader = vk->vkCreateImage;
        vk->vkCreateImage = &gtop_vkCreateImage_system_loader;
        if (!origin_vkDestroyImage_system_loader)
            origin_vkDestroyImage_system_loader = vk->vkDestroyImage;
        vk->vkDestroyImage = &gtop_vkDestroyImage_system_loader;
        if (!origin_vkCreateImageView_system_loader)
            origin_vkCreateImageView_system_loader = vk->vkCreateImageView;
        vk->vkCreateImageView = &gtop_vkCreateImageView_system_loader;
        if (!origin_vkDestroyImageView_system_loader)
            origin_vkDestroyImageView_system_loader = vk->vkDestroyImageView;
        vk->vkDestroyImageView = &gtop_vkDestroyImageView_system_loader;
        if (!origin_vkCreateBuffer_system_loader)
            origin_vkCreateBuffer_system_loader = vk->vkCreateBuffer;
        vk->vkCreateBuffer = &gtop_vkCreateBuffer_system_loader;
        if (!origin_vkDestroyBuffer_system_loader)
            origin_vkDestroyBuffer_system_loader = vk->vkDestroyBuffer;
        vk->vkDestroyBuffer = &gtop_vkDestroyBuffer_system_loader;
        if (!origin_vkCreateBufferView_system_loader)
            origin_vkCreateBufferView_system_loader = vk->vkCreateBufferView;
        vk->vkCreateBufferView = &gtop_vkCreateBufferView_system_loader;
        if (!origin_vkDestroyBufferView_system_loader)
            origin_vkDestroyBufferView_system_loader = vk->vkDestroyBufferView;
        vk->vkDestroyBufferView = &gtop_vkDestroyBufferView_system_loader;
    }
}

void VkGtopHookInitInstance(VulkanDispatch* vk) {
    int gtop_level = android::base::getGtopLevel();
    if (gtop_level == 0) return;
    if (gtop_level >= 1) {
        if (!origin_vkAllocateMemory_instance)
            origin_vkAllocateMemory_instance = vk->vkAllocateMemory;
        vk->vkAllocateMemory = &gtop_vkAllocateMemory_instance;
        if (!origin_vkFreeMemory_instance)
            origin_vkFreeMemory_instance = vk->vkFreeMemory;
        vk->vkFreeMemory = &gtop_vkFreeMemory_instance;
    }
    if (gtop_level >= 2) {
        if (!origin_vkCreateImage_instance)
            origin_vkCreateImage_instance = vk->vkCreateImage;
        vk->vkCreateImage = &gtop_vkCreateImage_instance;
        if (!origin_vkDestroyImage_instance)
            origin_vkDestroyImage_instance = vk->vkDestroyImage;
        vk->vkDestroyImage = &gtop_vkDestroyImage_instance;
        if (!origin_vkCreateImageView_instance)
            origin_vkCreateImageView_instance = vk->vkCreateImageView;
        vk->vkCreateImageView = &gtop_vkCreateImageView_instance;
        if (!origin_vkDestroyImageView_instance)
            origin_vkDestroyImageView_instance = vk->vkDestroyImageView;
        vk->vkDestroyImageView = &gtop_vkDestroyImageView_instance;
        if (!origin_vkCreateBuffer_instance)
            origin_vkCreateBuffer_instance = vk->vkCreateBuffer;
        vk->vkCreateBuffer = &gtop_vkCreateBuffer_instance;
        if (!origin_vkDestroyBuffer_instance)
            origin_vkDestroyBuffer_instance = vk->vkDestroyBuffer;
        vk->vkDestroyBuffer = &gtop_vkDestroyBuffer_instance;
        if (!origin_vkCreateBufferView_instance)
            origin_vkCreateBufferView_instance = vk->vkCreateBufferView;
        vk->vkCreateBufferView = &gtop_vkCreateBufferView_instance;
        if (!origin_vkDestroyBufferView_instance)
            origin_vkDestroyBufferView_instance = vk->vkDestroyBufferView;
        vk->vkDestroyBufferView = &gtop_vkDestroyBufferView_instance;

    }
}

void VkGtopHookInitDevice(VulkanDispatch* vk) {
    int gtop_level = android::base::getGtopLevel();
    if (gtop_level == 0) return;
    if (gtop_level >= 1) {
        if (!origin_vkAllocateMemory_device)
            origin_vkAllocateMemory_device = vk->vkAllocateMemory;
        vk->vkAllocateMemory = &gtop_vkAllocateMemory_device;
        if (!origin_vkFreeMemory_device)
            origin_vkFreeMemory_device = vk->vkFreeMemory;
        vk->vkFreeMemory = &gtop_vkFreeMemory_device;
    }
    if (gtop_level >= 2) {
        if (!origin_vkCreateImage_device)
            origin_vkCreateImage_device = vk->vkCreateImage;
        vk->vkCreateImage = &gtop_vkCreateImage_device;
        if (!origin_vkDestroyImage_device)
            origin_vkDestroyImage_device = vk->vkDestroyImage;
        vk->vkDestroyImage = &gtop_vkDestroyImage_device;
        if (!origin_vkCreateImageView_device)
            origin_vkCreateImageView_device = vk->vkCreateImageView;
        vk->vkCreateImageView = &gtop_vkCreateImageView_device;
        if (!origin_vkDestroyImageView_device)
            origin_vkDestroyImageView_device = vk->vkDestroyImageView;
        vk->vkDestroyImageView = &gtop_vkDestroyImageView_device;
        if (!origin_vkCreateBuffer_device)
            origin_vkCreateBuffer_device = vk->vkCreateBuffer;
        vk->vkCreateBuffer = &gtop_vkCreateBuffer_device;
        if (!origin_vkDestroyBuffer_device)
            origin_vkDestroyBuffer_device = vk->vkDestroyBuffer;
        vk->vkDestroyBuffer = &gtop_vkDestroyBuffer_device;
        if (!origin_vkCreateBufferView_device)
            origin_vkCreateBufferView_device = vk->vkCreateBufferView;
        vk->vkCreateBufferView = &gtop_vkCreateBufferView_device;
        if (!origin_vkDestroyBufferView_device)
            origin_vkDestroyBufferView_device = vk->vkDestroyBufferView;
        vk->vkDestroyBufferView = &gtop_vkDestroyBufferView_device;

    }
}

}  // namespace vk
}  // namespace host
}  // namespace gfxstream
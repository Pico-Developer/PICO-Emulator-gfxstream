#pragma once

#include <vulkan/vulkan.h>
#include <unordered_map>
#include <set>

#include "aemu/base/gtop.h"
#include "host-common/logging.h"

#include "goldfish_vk_dispatch.h"


namespace gfxstream {
namespace host{
namespace vk {

typedef struct {
    long createThreadId;
    long size;
    int isImportMemory;
} GtopVkMemoryInfo;

bool isImportMemory(const VkMemoryAllocateInfo* pAllocateInfo);

void VkGtopHookInitSystemLoader(VulkanDispatch* vk);
void VkGtopHookInitInstance(VulkanDispatch* vk);
void VkGtopHookInitDevice(VulkanDispatch* vk);

}  // namespace vk
}  // namespace host
}  // namespace gfxstream


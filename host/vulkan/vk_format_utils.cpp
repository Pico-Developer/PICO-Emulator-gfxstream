// Copyright 2022 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either expresso or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "vk_format_utils.h"

#include <unordered_map>

#include "gfxstream/common/logging.h"
#include "gfxstream/host/gfxstream_format.h"
#include "vulkan/vk_enum_string_helper.h"

namespace gfxstream {
namespace host {
namespace vk {
namespace {

struct FormatPlaneLayout {
    uint32_t horizontalSubsampling = 1;
    uint32_t verticalSubsampling = 1;
    uint32_t sampleIncrementBytes = 0;
    VkImageAspectFlags aspectMask = 0;
};

inline uint32_t alignToPower2(uint32_t val, uint32_t align) {
    return (val + (align - 1)) & ~(align - 1);
}

struct FormatPlaneLayouts {
    uint32_t horizontalAlignmentPixels = 1;
    std::vector<FormatPlaneLayout> planeLayouts;
    TransferInfo::PackFunction packFunction = nullptr;
    TransferInfo::UnpackFunction unpackFunction = nullptr;
};

struct CompressedFormatInfo {
    uint32_t blockWidth = 0;
    uint32_t blockHeight = 0;
    uint32_t bytesPerBlock = 0;
};

std::optional<CompressedFormatInfo> getCompressedFormatInfo(VkFormat format) {
    switch (format) {
        case VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK:
        case VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK:
        case VK_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK:
        case VK_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK:
        case VK_FORMAT_EAC_R11_UNORM_BLOCK:
        case VK_FORMAT_EAC_R11_SNORM_BLOCK:
            return CompressedFormatInfo{.blockWidth = 4, .blockHeight = 4, .bytesPerBlock = 8};
        case VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK:
        case VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK:
        case VK_FORMAT_EAC_R11G11_UNORM_BLOCK:
        case VK_FORMAT_EAC_R11G11_SNORM_BLOCK:
        case VK_FORMAT_ASTC_4x4_UNORM_BLOCK:
        case VK_FORMAT_ASTC_4x4_SRGB_BLOCK:
        case VK_FORMAT_ASTC_4x4_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 4, .blockHeight = 4, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_5x4_UNORM_BLOCK:
        case VK_FORMAT_ASTC_5x4_SRGB_BLOCK:
        case VK_FORMAT_ASTC_5x4_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 5, .blockHeight = 4, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_5x5_UNORM_BLOCK:
        case VK_FORMAT_ASTC_5x5_SRGB_BLOCK:
        case VK_FORMAT_ASTC_5x5_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 5, .blockHeight = 5, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_6x5_UNORM_BLOCK:
        case VK_FORMAT_ASTC_6x5_SRGB_BLOCK:
        case VK_FORMAT_ASTC_6x5_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 6, .blockHeight = 5, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_6x6_UNORM_BLOCK:
        case VK_FORMAT_ASTC_6x6_SRGB_BLOCK:
        case VK_FORMAT_ASTC_6x6_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 6, .blockHeight = 6, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_8x5_UNORM_BLOCK:
        case VK_FORMAT_ASTC_8x5_SRGB_BLOCK:
        case VK_FORMAT_ASTC_8x5_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 8, .blockHeight = 5, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_8x6_UNORM_BLOCK:
        case VK_FORMAT_ASTC_8x6_SRGB_BLOCK:
        case VK_FORMAT_ASTC_8x6_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 8, .blockHeight = 6, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_8x8_UNORM_BLOCK:
        case VK_FORMAT_ASTC_8x8_SRGB_BLOCK:
        case VK_FORMAT_ASTC_8x8_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 8, .blockHeight = 8, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_10x5_UNORM_BLOCK:
        case VK_FORMAT_ASTC_10x5_SRGB_BLOCK:
        case VK_FORMAT_ASTC_10x5_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 10, .blockHeight = 5, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_10x6_UNORM_BLOCK:
        case VK_FORMAT_ASTC_10x6_SRGB_BLOCK:
        case VK_FORMAT_ASTC_10x6_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 10, .blockHeight = 6, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_10x8_UNORM_BLOCK:
        case VK_FORMAT_ASTC_10x8_SRGB_BLOCK:
        case VK_FORMAT_ASTC_10x8_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 10, .blockHeight = 8, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_10x10_UNORM_BLOCK:
        case VK_FORMAT_ASTC_10x10_SRGB_BLOCK:
        case VK_FORMAT_ASTC_10x10_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 10, .blockHeight = 10, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_12x10_UNORM_BLOCK:
        case VK_FORMAT_ASTC_12x10_SRGB_BLOCK:
        case VK_FORMAT_ASTC_12x10_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 12, .blockHeight = 10, .bytesPerBlock = 16};
        case VK_FORMAT_ASTC_12x12_UNORM_BLOCK:
        case VK_FORMAT_ASTC_12x12_SRGB_BLOCK:
        case VK_FORMAT_ASTC_12x12_SFLOAT_BLOCK_EXT:
            return CompressedFormatInfo{.blockWidth = 12, .blockHeight = 12, .bytesPerBlock = 16};
        case VK_FORMAT_BC1_RGB_UNORM_BLOCK:
        case VK_FORMAT_BC1_RGB_SRGB_BLOCK:
        case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:
        case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:
        case VK_FORMAT_BC4_UNORM_BLOCK:
        case VK_FORMAT_BC4_SNORM_BLOCK:
            return CompressedFormatInfo{.blockWidth = 4, .blockHeight = 4, .bytesPerBlock = 8};
        case VK_FORMAT_BC2_UNORM_BLOCK:
        case VK_FORMAT_BC2_SRGB_BLOCK:
        case VK_FORMAT_BC3_UNORM_BLOCK:
        case VK_FORMAT_BC3_SRGB_BLOCK:
        case VK_FORMAT_BC5_UNORM_BLOCK:
        case VK_FORMAT_BC5_SNORM_BLOCK:
        case VK_FORMAT_BC6H_UFLOAT_BLOCK:
        case VK_FORMAT_BC6H_SFLOAT_BLOCK:
        case VK_FORMAT_BC7_UNORM_BLOCK:
        case VK_FORMAT_BC7_SRGB_BLOCK:
            return CompressedFormatInfo{.blockWidth = 4, .blockHeight = 4, .bytesPerBlock = 16};
        default:
            return std::nullopt;
    }
}

void PackD16S8(const VkExtent3D& extent, const uint8_t* src, uint8_t* dst) {
    const uint32_t numPixels = extent.width * extent.height * extent.depth;
    const uint32_t plane0Size = numPixels * 2;
    const uint32_t plane1Offset = alignToPower2(plane0Size, 4);
    const uint8_t* srcPixels = src;
    uint8_t* dstDepth = dst;
    uint8_t* dstStencil = dst + plane1Offset;
    for (uint32_t i = 0; i < numPixels; ++i) {
        dstDepth[i * 2 + 0] = srcPixels[i * 3 + 0];
        dstDepth[i * 2 + 1] = srcPixels[i * 3 + 1];
        dstStencil[i] = srcPixels[i * 3 + 2];
    }
}

void UnpackD16S8(const VkExtent3D& extent, const uint8_t* src, uint8_t* dst) {
    const uint32_t numPixels = extent.width * extent.height * extent.depth;
    const uint32_t plane0Size = numPixels * 2;
    const uint32_t plane1Offset = alignToPower2(plane0Size, 4);
    const uint8_t* srcDepth = src;
    const uint8_t* srcStencil = src + plane1Offset;
    uint8_t* dstPixels = dst;
    for (uint32_t i = 0; i < numPixels; ++i) {
        dstPixels[i * 3 + 0] = srcDepth[i * 2 + 0];
        dstPixels[i * 3 + 1] = srcDepth[i * 2 + 1];
        dstPixels[i * 3 + 2] = srcStencil[i];
    }
}

void PackD24S8(const VkExtent3D& extent, const uint8_t* src, uint8_t* dst) {
    const uint32_t numPixels = extent.width * extent.height * extent.depth;
    const uint32_t plane0Size = numPixels * 3;
    const uint32_t plane1Offset = alignToPower2(plane0Size, 4);
    const uint8_t* srcPixels = src;
    uint8_t* dstDepth = dst;
    uint8_t* dstStencil = dst + plane1Offset;
    for (uint32_t i = 0; i < numPixels; ++i) {
        dstDepth[i * 3 + 0] = srcPixels[i * 4 + 0];
        dstDepth[i * 3 + 1] = srcPixels[i * 4 + 1];
        dstDepth[i * 3 + 2] = srcPixels[i * 4 + 2];
        dstStencil[i] = srcPixels[i * 4 + 3];
    }
}

void UnpackD24S8(const VkExtent3D& extent, const uint8_t* src, uint8_t* dst) {
    const uint32_t numPixels = extent.width * extent.height * extent.depth;
    const uint32_t plane0Size = numPixels * 3;
    const uint32_t plane1Offset = alignToPower2(plane0Size, 4);
    const uint8_t* srcDepth = src;
    const uint8_t* srcStencil = src + plane1Offset;
    uint8_t* dstPixels = dst;
    for (uint32_t i = 0; i < numPixels; ++i) {
        dstPixels[i * 4 + 0] = srcDepth[i * 3 + 0];
        dstPixels[i * 4 + 1] = srcDepth[i * 3 + 1];
        dstPixels[i * 4 + 2] = srcDepth[i * 3 + 2];
        dstPixels[i * 4 + 3] = srcStencil[i];
    }
}

void PackD32S8(const VkExtent3D& extent, const uint8_t* src, uint8_t* dst) {
    const uint32_t numPixels = extent.width * extent.height * extent.depth;
    const uint32_t plane0Size = numPixels * 4;
    const uint32_t plane1Offset = alignToPower2(plane0Size, 4);
    const uint8_t* srcPixels = src;
    uint8_t* dstDepth = dst;
    uint8_t* dstStencil = dst + plane1Offset;
    for (uint32_t i = 0; i < numPixels; ++i) {
        dstDepth[i * 4 + 0] = srcPixels[i * 5 + 0];
        dstDepth[i * 4 + 1] = srcPixels[i * 5 + 1];
        dstDepth[i * 4 + 2] = srcPixels[i * 5 + 2];
        dstDepth[i * 4 + 3] = srcPixels[i * 5 + 3];
        dstStencil[i] = srcPixels[i * 5 + 4];
    }
}

void UnpackD32S8(const VkExtent3D& extent, const uint8_t* src, uint8_t* dst) {
    const uint32_t numPixels = extent.width * extent.height * extent.depth;
    const uint32_t plane0Size = numPixels * 4;
    const uint32_t plane1Offset = alignToPower2(plane0Size, 4);
    const uint8_t* srcDepth = src;
    const uint8_t* srcStencil = src + plane1Offset;
    uint8_t* dstPixels = dst;
    for (uint32_t i = 0; i < numPixels; ++i) {
        dstPixels[i * 5 + 0] = srcDepth[i * 4 + 0];
        dstPixels[i * 5 + 1] = srcDepth[i * 4 + 1];
        dstPixels[i * 5 + 2] = srcDepth[i * 4 + 2];
        dstPixels[i * 5 + 3] = srcDepth[i * 4 + 3];
        dstPixels[i * 5 + 4] = srcStencil[i];
    }
}

const std::unordered_map<VkFormat, FormatPlaneLayouts>& getFormatPlaneLayoutsMap() {
    static const auto* kPlaneLayoutsMap = []() {
        auto* map = new std::unordered_map<VkFormat, FormatPlaneLayouts>({
            {VK_FORMAT_G10X6_B10X6R10X6_2PLANE_420_UNORM_3PACK16,
             {
                 .horizontalAlignmentPixels = 2,
                 .planeLayouts =
                     {
                         {
                             .horizontalSubsampling = 1,
                             .verticalSubsampling = 1,
                             .sampleIncrementBytes = 2,
                             .aspectMask = VK_IMAGE_ASPECT_PLANE_0_BIT,
                         },
                         {
                             .horizontalSubsampling = 2,
                             .verticalSubsampling = 2,
                             .sampleIncrementBytes = 4,
                             .aspectMask = VK_IMAGE_ASPECT_PLANE_1_BIT,
                         },
                     },
             }},
            {VK_FORMAT_G8_B8R8_2PLANE_420_UNORM,
             {
                 .horizontalAlignmentPixels = 2,
                 .planeLayouts =
                     {
                         {
                             .horizontalSubsampling = 1,
                             .verticalSubsampling = 1,
                             .sampleIncrementBytes = 1,
                             .aspectMask = VK_IMAGE_ASPECT_PLANE_0_BIT,
                         },
                         {
                             .horizontalSubsampling = 2,
                             .verticalSubsampling = 2,
                             .sampleIncrementBytes = 2,
                             .aspectMask = VK_IMAGE_ASPECT_PLANE_1_BIT,
                         },
                     },
             }},
            {VK_FORMAT_G8_B8_R8_3PLANE_420_UNORM,
             {
                 .horizontalAlignmentPixels = 1,
                 .planeLayouts =
                     {
                         {
                             .horizontalSubsampling = 1,
                             .verticalSubsampling = 1,
                             .sampleIncrementBytes = 1,
                             .aspectMask = VK_IMAGE_ASPECT_PLANE_0_BIT,
                         },
                         {
                             .horizontalSubsampling = 2,
                             .verticalSubsampling = 2,
                             .sampleIncrementBytes = 1,
                             .aspectMask = VK_IMAGE_ASPECT_PLANE_1_BIT,
                         },
                         {
                             .horizontalSubsampling = 2,
                             .verticalSubsampling = 2,
                             .sampleIncrementBytes = 1,
                             .aspectMask = VK_IMAGE_ASPECT_PLANE_2_BIT,
                         },
                     },
             }},
            {VK_FORMAT_D16_UNORM_S8_UINT,
             {
                 .horizontalAlignmentPixels = 1,
                 .planeLayouts =
                     {
                         {
                             .horizontalSubsampling = 1,
                             .verticalSubsampling = 1,
                             .sampleIncrementBytes = 2,
                             .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
                         },
                         {
                             .horizontalSubsampling = 1,
                             .verticalSubsampling = 1,
                             .sampleIncrementBytes = 1,
                             .aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT,
                         },
                     },
                 .packFunction = PackD16S8,
                 .unpackFunction = UnpackD16S8,
             }},
            {VK_FORMAT_D24_UNORM_S8_UINT,
             {
                 .horizontalAlignmentPixels = 1,
                 .planeLayouts =
                     {
                         {
                             .horizontalSubsampling = 1,
                             .verticalSubsampling = 1,
                             .sampleIncrementBytes = 3,
                             .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
                         },
                         {
                             .horizontalSubsampling = 1,
                             .verticalSubsampling = 1,
                             .sampleIncrementBytes = 1,
                             .aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT,
                         },
                     },
                 .packFunction = PackD24S8,
                 .unpackFunction = UnpackD24S8,
             }},
            {VK_FORMAT_D32_SFLOAT_S8_UINT,
             {
                 .horizontalAlignmentPixels = 1,
                 .planeLayouts =
                     {
                         {
                             .horizontalSubsampling = 1,
                             .verticalSubsampling = 1,
                             .sampleIncrementBytes = 4,
                             .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
                         },
                         {
                             .horizontalSubsampling = 1,
                             .verticalSubsampling = 1,
                             .sampleIncrementBytes = 1,
                             .aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT,
                         },
                     },
                 .packFunction = PackD32S8,
                 .unpackFunction = UnpackD32S8,
             }},
        });

#define ADD_SINGLE_PLANE_FORMAT_INFO(format, bpp)           \
    (*map)[format] = FormatPlaneLayouts{                    \
        .horizontalAlignmentPixels = 1,                     \
        .planeLayouts =                                     \
            {                                               \
                {                                           \
                    .horizontalSubsampling = 1,             \
                    .verticalSubsampling = 1,               \
                    .sampleIncrementBytes = bpp,            \
                    .aspectMask = getFormatAspects(format), \
                },                                          \
            },                                              \
    };
        LIST_VK_FORMATS_LINEAR(ADD_SINGLE_PLANE_FORMAT_INFO)
#undef ADD_SINGLE_PLANE_FORMAT_INFO

        return map;
    }();
    return *kPlaneLayoutsMap;
}

}  // namespace

std::optional<VkFormat> ToVkFormat(GfxstreamFormat format) {
    switch (format) {
        case GfxstreamFormat::B4G4R4A4_UNORM:
            return VK_FORMAT_B4G4R4A4_UNORM_PACK16;
        case GfxstreamFormat::B5G5R5A1_UNORM:
            return VK_FORMAT_B5G5R5A1_UNORM_PACK16;
        case GfxstreamFormat::B8G8R8A8_UNORM:
            return VK_FORMAT_B8G8R8A8_UNORM;
        case GfxstreamFormat::BLOB:
            return VK_FORMAT_R8_UNORM;
        case GfxstreamFormat::D16_UNORM:
            return VK_FORMAT_D16_UNORM;
        case GfxstreamFormat::D24_UNORM_S8_UINT:
            return VK_FORMAT_D24_UNORM_S8_UINT;
        case GfxstreamFormat::D24_UNORM:
            return VK_FORMAT_X8_D24_UNORM_PACK32;
        case GfxstreamFormat::D32_FLOAT_S8_UINT:
            return VK_FORMAT_D32_SFLOAT_S8_UINT;
        case GfxstreamFormat::D32_FLOAT:
            return VK_FORMAT_D32_SFLOAT;
        case GfxstreamFormat::NV12:
            return VK_FORMAT_G8_B8R8_2PLANE_420_UNORM;
        case GfxstreamFormat::NV21:
            return VK_FORMAT_G8_B8R8_2PLANE_420_UNORM;
        case GfxstreamFormat::P010:
            return VK_FORMAT_G10X6_B10X6R10X6_2PLANE_420_UNORM_3PACK16;
        case GfxstreamFormat::R10G10B10A2_UNORM:
            return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
        case GfxstreamFormat::R16_UNORM:
            return VK_FORMAT_R16_UNORM;
        case GfxstreamFormat::R16G16B16_FLOAT:
            return VK_FORMAT_R16G16B16_SFLOAT;
        case GfxstreamFormat::R16G16B16A16_FLOAT:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case GfxstreamFormat::R5G6B5_UNORM:
            return VK_FORMAT_R5G6B5_UNORM_PACK16;
        case GfxstreamFormat::R8_UNORM:
            return VK_FORMAT_R8_UNORM;
        case GfxstreamFormat::R8G8_UNORM:
            return VK_FORMAT_R8G8_UNORM;
        case GfxstreamFormat::R8G8B8_UNORM:
            return VK_FORMAT_R8G8B8_UNORM;
        case GfxstreamFormat::R8G8B8A8_UNORM:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case GfxstreamFormat::R8G8B8X8_UNORM:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case GfxstreamFormat::S8_UINT:
            return VK_FORMAT_S8_UINT;
        case GfxstreamFormat::UNKNOWN:
            return std::nullopt;
        case GfxstreamFormat::YV21:
            return VK_FORMAT_G8_B8_R8_3PLANE_420_UNORM;
        case GfxstreamFormat::YV12:
            return VK_FORMAT_G8_B8_R8_3PLANE_420_UNORM;
        case GfxstreamFormat::A1B5G5R5_UNORM:
            return VK_FORMAT_A1B5G5R5_UNORM_PACK16_KHR;
        case GfxstreamFormat::A8_UNORM:
            return VK_FORMAT_A8_UNORM_KHR;
        default:
            return std::nullopt;
    }
}

std::optional<GfxstreamFormat> ToGfxstreamFormat(VkFormat format) {
    switch (format) {
        case VK_FORMAT_B4G4R4A4_UNORM_PACK16:
            return GfxstreamFormat::B4G4R4A4_UNORM;
        case VK_FORMAT_B5G5R5A1_UNORM_PACK16:
            return GfxstreamFormat::B5G5R5A1_UNORM;
        case VK_FORMAT_B8G8R8A8_UNORM:
            return GfxstreamFormat::B8G8R8A8_UNORM;
        case VK_FORMAT_D16_UNORM:
            return GfxstreamFormat::D16_UNORM;
        case VK_FORMAT_D24_UNORM_S8_UINT:
            return GfxstreamFormat::D24_UNORM_S8_UINT;
        case VK_FORMAT_X8_D24_UNORM_PACK32:
            return GfxstreamFormat::D24_UNORM;
        case VK_FORMAT_D32_SFLOAT_S8_UINT:
            return GfxstreamFormat::D32_FLOAT_S8_UINT;
        case VK_FORMAT_D32_SFLOAT:
            return GfxstreamFormat::D32_FLOAT;
        case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
            return GfxstreamFormat::R10G10B10A2_UNORM;
        case VK_FORMAT_R16_UNORM:
            return GfxstreamFormat::R16_UNORM;
        case VK_FORMAT_R16G16B16_SFLOAT:
            return GfxstreamFormat::R16G16B16_FLOAT;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            return GfxstreamFormat::R16G16B16A16_FLOAT;
        case VK_FORMAT_R5G6B5_UNORM_PACK16:
            return GfxstreamFormat::R5G6B5_UNORM;
        case VK_FORMAT_R8_UNORM:
            return GfxstreamFormat::R8_UNORM;
        case VK_FORMAT_R8G8_UNORM:
            return GfxstreamFormat::R8G8_UNORM;
        case VK_FORMAT_R8G8B8_UNORM:
            return GfxstreamFormat::R8G8B8_UNORM;
        case VK_FORMAT_R8G8B8A8_UNORM:
            return GfxstreamFormat::R8G8B8A8_UNORM;
        case VK_FORMAT_S8_UINT:
            return GfxstreamFormat::S8_UINT;
        case VK_FORMAT_UNDEFINED:
            return GfxstreamFormat::UNKNOWN;
        case VK_FORMAT_A1B5G5R5_UNORM_PACK16_KHR:
            return GfxstreamFormat::A1B5G5R5_UNORM;
        case VK_FORMAT_A8_UNORM_KHR:
            return GfxstreamFormat::A8_UNORM;
        default:
            return std::nullopt;
    }
}

const FormatPlaneLayouts* getFormatPlaneLayouts(VkFormat format) {
    const auto& formatPlaneLayoutsMap = getFormatPlaneLayoutsMap();

    auto it = formatPlaneLayoutsMap.find(format);
    if (it == formatPlaneLayoutsMap.end()) {
        return nullptr;
    }
    return &it->second;
}

bool getFormatTransferInfo(VkFormat format, VkExtent3D extent, uint32_t layers,
                           TransferInfo* outTransferInfo, uint32_t mipLevels) {
    if (const auto compressedInfo = getCompressedFormatInfo(format)) {
        uint32_t mipWidth = extent.width;
        uint32_t mipHeight = extent.height;
        uint32_t mipDepth = extent.depth;
        uint32_t cumulativeOffset = 0;

        outTransferInfo->bufferImageCopies.clear();
        for (uint32_t mip = 0; mip < mipLevels; ++mip) {
            const uint32_t blocksWide =
                std::max(1u, (mipWidth + compressedInfo->blockWidth - 1) /
                                 compressedInfo->blockWidth);
            const uint32_t blocksHigh =
                std::max(1u, (mipHeight + compressedInfo->blockHeight - 1) /
                                 compressedInfo->blockHeight);
            const uint32_t planeStrideBytes = blocksWide * compressedInfo->bytesPerBlock;
            const uint32_t planeSize = planeStrideBytes * blocksHigh * mipDepth;

            outTransferInfo->bufferImageCopies.emplace_back(VkBufferImageCopy{
                .bufferOffset = cumulativeOffset,
                .bufferRowLength = 0,
                .bufferImageHeight = 0,
                .imageSubresource =
                    {
                        .aspectMask = getFormatAspects(format),
                        .mipLevel = mip,
                        .baseArrayLayer = 0,
                        .layerCount = layers,
                    },
                .imageOffset =
                    {
                        .x = 0,
                        .y = 0,
                        .z = 0,
                    },
                .imageExtent =
                    {
                        .width = mipWidth,
                        .height = mipHeight,
                        .depth = mipDepth,
                    },
            });

            cumulativeOffset += planeSize;
            mipWidth = std::max(1u, mipWidth >> 1);
            mipHeight = std::max(1u, mipHeight >> 1);
            mipDepth = std::max(1u, mipDepth >> 1);
        }

        outTransferInfo->stagingBufferCopySize = cumulativeOffset;
        outTransferInfo->packFunction = nullptr;
        outTransferInfo->unpackFunction = nullptr;
        return true;
    }

    const FormatPlaneLayouts* formatInfo = getFormatPlaneLayouts(format);
    if (formatInfo == nullptr) {
        GFXSTREAM_ERROR("Unhandled format: %s [%d]", string_VkFormat(format), format);
        return false;
    }

    const uint32_t alignedWidth =
        alignToPower2(extent.width, formatInfo->horizontalAlignmentPixels);
    const uint32_t alignedHeight = extent.height;
    uint32_t cumulativeOffset = 0;

    outTransferInfo->bufferImageCopies.clear();
    for (const FormatPlaneLayout& planeInfo : formatInfo->planeLayouts) {
        uint32_t mipWidth = alignedWidth;
        uint32_t mipHeight = alignedHeight;
        uint32_t mipDepth = extent.depth;

        for (uint32_t mip = 0; mip < mipLevels; ++mip) {
            // Align to 4 for VUID-vkCmdCopyBufferToImage-dstImage-07978.
            const uint32_t planeOffset = (formatInfo->packFunction || formatInfo->unpackFunction)
                                             ? alignToPower2(cumulativeOffset, 4)
                                             : cumulativeOffset;
            const uint32_t planeMipWidth = std::max(1u, mipWidth / planeInfo.horizontalSubsampling);
            const uint32_t planeMipHeight = std::max(1u, mipHeight / planeInfo.verticalSubsampling);

            const uint32_t planeBpp = planeInfo.sampleIncrementBytes;
            const uint32_t planeStrideTexels = planeMipWidth;
            const uint32_t planeStrideBytes = planeStrideTexels * planeBpp;
            const uint32_t planeSize = planeMipHeight * planeStrideBytes * mipDepth * layers;

            outTransferInfo->bufferImageCopies.emplace_back(VkBufferImageCopy{
                .bufferOffset = planeOffset,
                .bufferRowLength = planeStrideTexels,
                .bufferImageHeight = 0,
                .imageSubresource =
                    {
                        .aspectMask = planeInfo.aspectMask,
                        .mipLevel = mip,
                        .baseArrayLayer = 0,
                        .layerCount = layers,
                    },
                .imageOffset =
                    {
                        .x = 0,
                        .y = 0,
                        .z = 0,
                    },
                .imageExtent =
                    {
                        .width = planeMipWidth,
                        .height = planeMipHeight,
                        .depth = mipDepth,
                    },
            });

            cumulativeOffset = planeOffset + planeSize;

            mipWidth = std::max(1u, mipWidth >> 1);
            mipHeight = std::max(1u, mipHeight >> 1);
            mipDepth = std::max(1u, mipDepth >> 1);
        }
    }
    outTransferInfo->stagingBufferCopySize = cumulativeOffset;
    outTransferInfo->packFunction = formatInfo->packFunction;
    outTransferInfo->unpackFunction = formatInfo->unpackFunction;

    return true;
}

}  // namespace vk
}  // namespace host
}  // namespace gfxstream

/*
* Copyright (C) 2011 The Android Open Source Project
*
* Licensed under the Apache License, Version 2.0 (the "License");
* you may not use this file except in compliance with the License.
* You may obtain a copy of the License at
*
* http://www.apache.org/licenses/LICENSE-2.0
*
* Unless required by applicable law or agreed to in writing, software
* distributed under the License is distributed on an "AS IS" BASIS,
* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
* See the License for the specific language governing permissions and
* limitations under the License.
*/
#include "color_buffer_gl.h"

#include <GLES2/gl2ext.h>
#include <stdio.h>
#include <string.h>

#include <cmath>
#include <glm/gtc/type_ptr.hpp>

#include "OpenGLESDispatch/DispatchTables.h"
#include "OpenGLESDispatch/EGLDispatch.h"
#include "borrowed_image_gl.h"
#include "common/gl_utils.h"
#include "debug_gl.h"
#include "gfxstream/host/renderer_operations.h"
#include "gfxstream/host/window_operations.h"
#include "gl/yuv_converter.h"
#include "render_thread_info_gl.h"
#include "texture_draw.h"
#include "texture_resize.h"

#define AHB_IMPORT(l)	((l) == 1 ? GL_TEXTURE_2D : GL_TEXTURE_2D_ARRAY)

extern int replace_x8_d24_glformat;

namespace gfxstream {
namespace host {
bool isFakeMultiviewTargetProcess();
namespace gl {
namespace {

using gfxstream::base::ManagedDescriptor;

// Lazily create and bind a framebuffer object to the current host context.
// |fbo| is the address of the framebuffer object name.
// |tex| is the name of a texture that is attached to the framebuffer object
// on creation only. I.e. all rendering operations will target it.
// returns true in case of success, false on failure.
bool bindFbo(GLuint* fbo, GLuint tex, bool ensureTextureAttached) {
    if (*fbo) {
        // fbo already exist - just bind
        s_gles2.glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
        if (ensureTextureAttached) {
            s_gles2.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0_OES,
                                           GL_TEXTURE_2D, tex, 0);
        }
        return true;
    }

    s_gles2.glGenFramebuffers(1, fbo);
    s_gles2.glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
    s_gles2.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0_OES,
                                   GL_TEXTURE_2D, tex, 0);

    return true;
}

void unbindFbo() {
    s_gles2.glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

std::optional<GLenum> GetSizedInternalFormat(GfxstreamFormat format) {
    switch (format) {
        case GfxstreamFormat::B4G4R4A4_UNORM:
            return GL_RGBA8;
        case GfxstreamFormat::B5G5R5A1_UNORM:
            return GL_RGBA8;
        case GfxstreamFormat::B8G8R8A8_UNORM:
            return GL_BGRA8_EXT;
        case GfxstreamFormat::BLOB:
            return GL_R8;
        case GfxstreamFormat::D16_UNORM:
            return GL_DEPTH_COMPONENT16;
        case GfxstreamFormat::D24_UNORM_S8_UINT:
            return GL_DEPTH24_STENCIL8;
        case GfxstreamFormat::D24_UNORM:
            if (replace_x8_d24_glformat)
                return replace_x8_d24_glformat;
            return GL_DEPTH_COMPONENT24;
        case GfxstreamFormat::D32_FLOAT_S8_UINT:
            return GL_DEPTH32F_STENCIL8;
        case GfxstreamFormat::D32_FLOAT:
            return GL_DEPTH_COMPONENT32F;
        case GfxstreamFormat::NV12:
            return std::nullopt;
        case GfxstreamFormat::NV21:
            return std::nullopt;
        case GfxstreamFormat::P010:
            return std::nullopt;
        case GfxstreamFormat::R10G10B10A2_UNORM:
            return GL_RGB10_A2;
        case GfxstreamFormat::R16_UNORM:
            return GL_R16_EXT;
        case GfxstreamFormat::R16G16B16_FLOAT:
            return GL_RGB16F;
        case GfxstreamFormat::R16G16B16A16_FLOAT:
            return GL_RGBA16F;
        case GfxstreamFormat::R5G6B5_UNORM:
            return GL_RGB565;
        case GfxstreamFormat::R8_UNORM:
            return GL_R8;
        case GfxstreamFormat::R8G8_UNORM:
            return GL_RG8;
        case GfxstreamFormat::R8G8B8_UNORM:
            return GL_RGB8;
        case GfxstreamFormat::R8G8B8A8_UNORM:
            return GL_RGBA8;
        case GfxstreamFormat::R8G8B8X8_UNORM:
            return GL_RGBA8;
        case GfxstreamFormat::S8_UINT:
            return GL_STENCIL_INDEX8;
        case GfxstreamFormat::UNKNOWN:
            return std::nullopt;
        case GfxstreamFormat::YV21:
            return std::nullopt;
        case GfxstreamFormat::YV12:
            return std::nullopt;
        case GfxstreamFormat::A1B5G5R5_UNORM:
            return std::nullopt;
        case GfxstreamFormat::A8_UNORM:
            return std::nullopt;
        default:
            return std::nullopt;
    }
}

std::optional<GLenum> GetPixelComponents(GfxstreamFormat format) {
    switch (format) {
        case GfxstreamFormat::B4G4R4A4_UNORM:
            return GL_RGBA;
        case GfxstreamFormat::B5G5R5A1_UNORM:
            return GL_RGBA;
        case GfxstreamFormat::B8G8R8A8_UNORM:
            return GL_BGRA_EXT;
        case GfxstreamFormat::BLOB:
            return GL_RED;
        case GfxstreamFormat::D16_UNORM:
            return GL_DEPTH_COMPONENT;
        case GfxstreamFormat::D24_UNORM_S8_UINT:
            return GL_DEPTH_STENCIL;
        case GfxstreamFormat::D24_UNORM:
            switch (replace_x8_d24_glformat) {
                case GL_DEPTH24_STENCIL8:
                case GL_DEPTH32F_STENCIL8:
                    return GL_DEPTH_STENCIL;
                default:
                    return GL_DEPTH_COMPONENT;
            }
        case GfxstreamFormat::D32_FLOAT_S8_UINT:
            return GL_DEPTH_STENCIL;
        case GfxstreamFormat::D32_FLOAT:
            return GL_DEPTH_COMPONENT;
        case GfxstreamFormat::NV12:
            return std::nullopt;
        case GfxstreamFormat::NV21:
            return std::nullopt;
        case GfxstreamFormat::P010:
            return std::nullopt;
        case GfxstreamFormat::R10G10B10A2_UNORM:
            return GL_RGBA;
        case GfxstreamFormat::R16_UNORM:
            return GL_RED;
        case GfxstreamFormat::R16G16B16_FLOAT:
            return GL_RGB;
        case GfxstreamFormat::R16G16B16A16_FLOAT:
            return GL_RGBA;
        case GfxstreamFormat::R5G6B5_UNORM:
            return GL_RGB;
        case GfxstreamFormat::R8_UNORM:
            return GL_RED;
        case GfxstreamFormat::R8G8_UNORM:
            return GL_RG;
        case GfxstreamFormat::R8G8B8_UNORM:
            return GL_RGB;
        case GfxstreamFormat::R8G8B8A8_UNORM:
            return GL_RGBA;
        case GfxstreamFormat::R8G8B8X8_UNORM:
            return GL_RGBA;
        case GfxstreamFormat::S8_UINT:
            return GL_STENCIL_INDEX;
        case GfxstreamFormat::UNKNOWN:
            return std::nullopt;
        case GfxstreamFormat::YV21:
            return std::nullopt;
        case GfxstreamFormat::YV12:
            return std::nullopt;
        case GfxstreamFormat::A1B5G5R5_UNORM:
            return std::nullopt;
        case GfxstreamFormat::A8_UNORM:
            return std::nullopt;
        default:
            return std::nullopt;
    }
}

std::optional<GLenum> GetPixelDataType(GfxstreamFormat format) {
    switch (format) {
        case GfxstreamFormat::B4G4R4A4_UNORM:
            return GL_UNSIGNED_SHORT_4_4_4_4;
        case GfxstreamFormat::B5G5R5A1_UNORM:
            return GL_UNSIGNED_SHORT_5_5_5_1;
        case GfxstreamFormat::B8G8R8A8_UNORM:
            return GL_UNSIGNED_BYTE;
        case GfxstreamFormat::BLOB:
            return GL_UNSIGNED_BYTE;
        case GfxstreamFormat::D16_UNORM:
            return GL_UNSIGNED_SHORT;
        case GfxstreamFormat::D24_UNORM_S8_UINT:
            return GL_UNSIGNED_INT_24_8;
        case GfxstreamFormat::D24_UNORM:
            switch (replace_x8_d24_glformat) {
                case GL_DEPTH24_STENCIL8:
                    return GL_UNSIGNED_INT_24_8;
                case GL_DEPTH_COMPONENT32F:
                    return GL_FLOAT;
                case GL_DEPTH32F_STENCIL8:
                    return GL_FLOAT_32_UNSIGNED_INT_24_8_REV;
                default:
                    return GL_UNSIGNED_INT_24_8;
            }
        case GfxstreamFormat::D32_FLOAT_S8_UINT:
            return GL_FLOAT_32_UNSIGNED_INT_24_8_REV;
        case GfxstreamFormat::D32_FLOAT:
            return GL_FLOAT;
        case GfxstreamFormat::NV12:
            return std::nullopt;
        case GfxstreamFormat::NV21:
            return std::nullopt;
        case GfxstreamFormat::P010:
            return std::nullopt;
        case GfxstreamFormat::R10G10B10A2_UNORM:
            return GL_UNSIGNED_INT_2_10_10_10_REV;
        case GfxstreamFormat::R16_UNORM:
            return GL_UNSIGNED_SHORT;
        case GfxstreamFormat::R16G16B16_FLOAT:
            return GL_HALF_FLOAT;
        case GfxstreamFormat::R16G16B16A16_FLOAT:
            return GL_HALF_FLOAT;
        case GfxstreamFormat::R5G6B5_UNORM:
            return GL_UNSIGNED_SHORT_5_6_5;
        case GfxstreamFormat::R8_UNORM:
            return GL_UNSIGNED_BYTE;
        case GfxstreamFormat::R8G8_UNORM:
            return GL_UNSIGNED_BYTE;
        case GfxstreamFormat::R8G8B8_UNORM:
            return GL_UNSIGNED_BYTE;
        case GfxstreamFormat::R8G8B8A8_UNORM:
            return GL_UNSIGNED_BYTE;
        case GfxstreamFormat::R8G8B8X8_UNORM:
            return GL_UNSIGNED_BYTE;
        case GfxstreamFormat::S8_UINT:
            return GL_UNSIGNED_BYTE;
        case GfxstreamFormat::UNKNOWN:
            return std::nullopt;
        case GfxstreamFormat::YV21:
            return std::nullopt;
        case GfxstreamFormat::YV12:
            return std::nullopt;
        case GfxstreamFormat::A1B5G5R5_UNORM:
            return std::nullopt;
        case GfxstreamFormat::A8_UNORM:
            return std::nullopt;
        default:
            return std::nullopt;
    }
}

struct FormatOpenglParams {
    // Used for texture specification (e.g. `glTexImage2D()`).
    GLint internalFormat;
    GLenum pixelDataComponents;
    GLenum pixelDataType;
    int bpp = 0;
};

std::optional<FormatOpenglParams> GetFormatOpenglParameters(GfxstreamFormat format) {
    // YUV formats are handled by internally having an RGBA texture and
    // performing additional conversions when performing transfers.
    if (IsYuvFormat(format)) {
        return GetFormatOpenglParameters(GfxstreamFormat::R8G8B8A8_UNORM);
    }

    auto internalFormatOpt = GetSizedInternalFormat(format);
    if (!internalFormatOpt) {
        return std::nullopt;
    }
    const GLint internalFormat = *internalFormatOpt;

    auto pixelDataComponentsOpt = GetPixelComponents(format);
    if (!pixelDataComponentsOpt) {
        return std::nullopt;
    }
    const GLenum pixelDataComponents = *pixelDataComponentsOpt;

    auto pixelDataTypeOpt = GetPixelDataType(format);
    if (!pixelDataTypeOpt) {
        return std::nullopt;
    }
    const GLenum pixelDataType = *pixelDataTypeOpt;

    auto bppOpt = GetBpp(format);
    if (!bppOpt) {
        return std::nullopt;
    }
    const int bpp = *bppOpt;

    return FormatOpenglParams{
        .internalFormat = internalFormat,
        .pixelDataComponents = pixelDataComponents,
        .pixelDataType = pixelDataType,
        .bpp = bpp,
    };
}

std::optional<FormatOpenglParams> GetFormatOpenglParameters(
    GfxstreamFormat format, GLenum internalFormatOverride) {
    auto paramsOpt = GetFormatOpenglParameters(format);
    if (!paramsOpt) {
        return std::nullopt;
    }
    if (internalFormatOverride == GL_SRGB8_ALPHA8) {
        paramsOpt->internalFormat = GL_SRGB8_ALPHA8;
    }
    return paramsOpt;
}

}  // namespace

bool shouldUseTightPackAlignment(GfxstreamFormat format) {
    auto pixelDataTypeOpt = GetPixelDataType(format);
    if (!pixelDataTypeOpt) {
        return false;
    }
    const GLenum pixelDataType = *pixelDataTypeOpt;
    if (pixelDataType == GL_UNSIGNED_SHORT_5_6_5 ||
        pixelDataType == GL_UNSIGNED_SHORT_4_4_4_4 ||
        pixelDataType == GL_UNSIGNED_SHORT_5_5_5_1) {
        return true;
    }

    auto pixelComponentsOpt = GetPixelComponents(format);
    if (!pixelComponentsOpt) {
        return false;
    }
    const GLenum pixelComponents = *pixelComponentsOpt;

    int components = 0;
    switch (pixelComponents) {
        case GL_RED:
        case GL_LUMINANCE:
            components = 1; break;
        case GL_RG:
        case GL_LUMINANCE_ALPHA:
            components = 2; break;
        case GL_RGB:
            components = 3; break;
        case GL_RGBA:
        case GL_BGRA_EXT:
            components = 4; break;
        default:
            return true;
    }

    int bytesPerComponent = 0;
    switch (pixelDataType) {
        case GL_UNSIGNED_BYTE:
        case GL_BYTE:
            bytesPerComponent = 1; break;
        case GL_UNSIGNED_SHORT:
        case GL_SHORT:
        case GL_HALF_FLOAT:
            bytesPerComponent = 2; break;
        case GL_FLOAT:
        case GL_INT:
        case GL_UNSIGNED_INT:
            bytesPerComponent = 4; break;
        default:
            return true;
    }

    int rowStride = components * bytesPerComponent;
    return (rowStride % 4) != 0;
}

// static
std::unique_ptr<ColorBufferGl> ColorBufferGl::create(
        EGLDisplay p_display, int p_width, int p_height, uint32_t p_layer, uint32_t p_mipLevels,
        gfxstream::host::GfxstreamFormat format, HandleType hndl, ContextHelper* helper,
        TextureDraw* textureDraw, bool fastBlitSupported, const gfxstream::host::FeatureSet& features,
        PixelReadFormats& pixelReadFormats) {
    auto formatOpenglParamsOpt = GetFormatOpenglParameters(format);
    int effectiveLayer = p_layer;
    GLenum textureTarget = AHB_IMPORT(p_layer);
    if (p_layer == 2 && isFakeMultiviewTargetProcess()) {
        effectiveLayer = 1;
        textureTarget = GL_TEXTURE_2D_ARRAY;
    }

    if (!formatOpenglParamsOpt) {
        const std::string formatString = ToString(format);
        GFXSTREAM_ERROR("ColorBufferGl::create(format:%s) unsupported.", formatString.c_str());
        return nullptr;
    }
    FormatOpenglParams& formatOpenglParams = *formatOpenglParamsOpt;

    // Multiview layer validation
    if (effectiveLayer <= 0 || effectiveLayer > 8) {
        GFXSTREAM_ERROR("ColorBufferGl::create invalid layer count %d", effectiveLayer);
        return nullptr;
    }

    const unsigned long bufsize = ((unsigned long)formatOpenglParams.bpp) * p_width * p_height *
                                  effectiveLayer;

    // This constructor is private, so std::make_unique can't be used.
    std::unique_ptr<ColorBufferGl> cb{new ColorBufferGl(
        p_display, hndl, p_width, p_height, effectiveLayer, p_mipLevels, textureTarget, helper,
        textureDraw, pixelReadFormats)};
    cb->m_format = format;
    cb->m_fastBlitSupported = fastBlitSupported;
    cb->m_numBytes = (size_t)bufsize;

    RecursiveScopedContextBind context(helper);
    if (!context.isOk()) {
        return nullptr;
    }

    GL_SCOPED_DEBUG_GROUP("ColorBufferGl::create(handle:%d)", hndl);

    GLint prevUnpackAlignment;
    s_gles2.glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevUnpackAlignment);
    s_gles2.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    s_gles2.glGenTextures(1, &cb->m_tex);
    s_gles2.glBindTexture(textureTarget, cb->m_tex);

    for (GLint level = 0; level < p_mipLevels; ++level) {
        GLsizei levelWidth = std::max(1, (int)p_width >> level);
        GLsizei levelHeight = std::max(1, (int)p_height >> level);
        if (textureTarget == GL_TEXTURE_2D) {
            s_gles2.glTexImage2D(GL_TEXTURE_2D, 
                                 /*level=*/level,
                                 /*internalFormat=*/formatOpenglParams.internalFormat,
                                 levelWidth,
                                 levelHeight,
                                 /*border=*/0,
                                 formatOpenglParams.pixelDataComponents,
                                 formatOpenglParams.pixelDataType, 
                                 /*pixel data=*/nullptr);
        } else {
            s_gles2.glTexImage3D(GL_TEXTURE_2D_ARRAY, level, formatOpenglParams.internalFormat,
                                 levelWidth, levelHeight, effectiveLayer, 0,
                                 formatOpenglParams.pixelDataComponents,
                                 formatOpenglParams.pixelDataType, nullptr);
        }
    }

    s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (p_mipLevels > 1) {
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_MAX_LEVEL, p_mipLevels - 1);
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_BASE_LEVEL, 0);
    } else {
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // Swizzle B/R channel for BGR10_A2 images.
    if (format == GfxstreamFormat::B10G10R10A2_UNORM) {
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_SWIZZLE_B, GL_RED);
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
        cb->m_BRSwizzle = true;
    }

    //
    // create another texture for that colorbuffer for blit
    //
    s_gles2.glGenTextures(1, &cb->m_blitTex);
    s_gles2.glBindTexture(textureTarget, cb->m_blitTex);
    for (GLint level = 0; level < p_mipLevels; ++level) {
        GLsizei levelWidth = std::max(1, (int)p_width >> level);
        GLsizei levelHeight = std::max(1, (int)p_height >> level);
        if (textureTarget == GL_TEXTURE_2D) {
            s_gles2.glTexImage2D(GL_TEXTURE_2D,
                                 /*level=*/level,
                                 /*internalFormat=*/formatOpenglParams.internalFormat,
                                 levelWidth,
                                 levelHeight,
                                 /*border=*/0,
                                 formatOpenglParams.pixelDataComponents,
                                 formatOpenglParams.pixelDataType, 
                                 /*pixel data=*/nullptr);
        } else {
            s_gles2.glTexImage3D(GL_TEXTURE_2D_ARRAY, level, formatOpenglParams.internalFormat,
                                 levelWidth, levelHeight, effectiveLayer, 0,
                                 formatOpenglParams.pixelDataComponents,
                                 formatOpenglParams.pixelDataType, nullptr);
        }
    }

    if (p_mipLevels > 1) {
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_MIN_FILTER,
                                GL_NEAREST_MIPMAP_NEAREST);
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_MAX_LEVEL, p_mipLevels - 1);
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_BASE_LEVEL, 0);
    } else {
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    }
    s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // Swizzle B/R channel for BGR10_A2 images.
    if (format == GfxstreamFormat::B10G10R10A2_UNORM) {
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_SWIZZLE_B, GL_RED);
        s_gles2.glTexParameteri(textureTarget, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
        cb->m_BRSwizzle = true;
    }

    cb->m_blitEGLImage = s_egl.eglCreateImageKHR(
            p_display, s_egl.eglGetCurrentContext(), EGL_GL_TEXTURE_2D_KHR,
            (EGLClientBuffer)SafePointerFromUInt(cb->m_blitTex), NULL);

    cb->m_resizer = new TextureResize(p_width, p_height);

    if (IsYuvFormat(format)) {
        if (effectiveLayer > 1)
            GFXSTREAM_ERROR("[%s:%d] GET HERE? layerCount != 1 ?", __func__, __LINE__);
        cb->m_yuv_converter.reset(new YUVConverter(p_width, p_height, format));
    }

    // desktop GL only: use GL_UNSIGNED_INT_8_8_8_8_REV for faster readback.
    if (get_gfxstream_renderer() == SELECTED_RENDERER_HOST) {
#define GL_UNSIGNED_INT_8_8_8_8           0x8035
#define GL_UNSIGNED_INT_8_8_8_8_REV       0x8367
        cb->m_asyncReadbackType = GL_UNSIGNED_INT_8_8_8_8_REV;
    }

    cb->m_eglImage =
        s_egl.eglCreateImageKHR(p_display, s_egl.eglGetCurrentContext(), EGL_GL_TEXTURE_2D_KHR,
                                (EGLClientBuffer)SafePointerFromUInt(cb->m_tex),
                                (const EGLint*)(uint64_t)hndl);

    s_gles2.glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpackAlignment);

    s_gles2.glGenBuffers(1, &cb->m_screenshotPbo);

    s_gles2.glFinish();

    GFXSTREAM_VERBOSE("ColorbufferGL %d, dimensions: %dx%dx%d, internal_format: %x, tex_format: %x, type: %x", 
        hndl, p_width, p_height, p_layer, formatOpenglParams.internalFormat, formatOpenglParams.pixelDataComponents, formatOpenglParams.pixelDataType);
    return cb;
}

ColorBufferGl::ColorBufferGl(EGLDisplay display, HandleType hndl, GLuint width, GLuint height, GLuint layer,
                             GLuint mipLevels, GLenum textureTarget, ContextHelper* helper,
                             TextureDraw* textureDraw, PixelReadFormats& pixelReadFormats)
    : m_width(width),
      m_height(height),
      m_layer(layer),
      m_mipLevels(mipLevels),
      m_textureTarget(textureTarget),
      m_display(display),
      m_helper(helper),
      m_textureDraw(textureDraw),
      m_pixelReadFormats(pixelReadFormats),
      mHndl(hndl) {}

ColorBufferGl::~ColorBufferGl() {
    RecursiveScopedContextBind context(m_helper);

    // b/284523053
    // Swiftshader logspam on exit. But it doesn't happen with SwANGLE.
    if (!context.isOk()) {
        GFXSTREAM_DEBUG("Failed to bind context when releasing color buffers\n");
        return;
    }

    if (m_blitEGLImage) {
        s_egl.eglDestroyImageKHR(m_display, m_blitEGLImage);
    }
    if (m_eglImage) {
        s_egl.eglDestroyImageKHR(m_display, m_eglImage);
    }

    if (m_fbo) {
        s_gles2.glDeleteFramebuffers(1, &m_fbo);
    }

    if (m_yuv_conversion_fbo) {
        s_gles2.glDeleteFramebuffers(1, &m_yuv_conversion_fbo);
    }

    if (m_scaleRotationFbo) {
        s_gles2.glDeleteFramebuffers(1, &m_scaleRotationFbo);
    }

    m_yuv_converter.reset();

    GLuint tex[2] = {m_tex, m_blitTex};
    s_gles2.glDeleteTextures(2, tex);

    if (m_memoryObject) {
        s_gles2.glDeleteMemoryObjectsEXT(1, &m_memoryObject);
    }

    delete m_resizer;

    s_gles2.glDeleteBuffers(1, &m_screenshotPbo);
}


static void convertRgbaToRgbPixels(void* dst, const void* src, uint32_t w, uint32_t h,
                                   uint32_t layer, GfxstreamFormat format) {
    const size_t pixelCount = static_cast<size_t>(w) * h * layer;
    const uint32_t* srcPixels = reinterpret_cast<const uint32_t*>(src);

    if (format == GfxstreamFormat::R8G8B8_UNORM) {
        uint8_t* dstBytes = reinterpret_cast<uint8_t*>(dst);
        for (size_t i = 0; i < pixelCount; ++i) {
            const uint32_t pixel = *(srcPixels++);
            *(dstBytes++) = (pixel & 0xff);
            *(dstBytes++) = ((pixel >> 8) & 0xff);
            *(dstBytes++) = ((pixel >> 16) & 0xff);
        }
    } else if (format == GfxstreamFormat::R5G6B5_UNORM) {
        // A8B8G8R8 TO R5G6B5
        // Check validity with
        // testBasicBufferImportAndRenderingExternalFormat[AHARDWAREBUFFER_FORMAT_R5G6B5_UNORM]
        uint16_t* dstPixel = reinterpret_cast<uint16_t*>(dst);
        for (size_t i = 0; i < pixelCount; ++i) {
            const uint32_t pixel = *(srcPixels++);
            // uint16_t r5 = (uint16_t)((pixel & 0xff) >> 3);
            // uint16_t g6 = (uint16_t)(((pixel >> 8) & 0xff) >> 2);
            // uint16_t b5 = (uint16_t) (((pixel >> 16) & 0xff) >> 3);
            // *(dstPixel++) = (r5 << 11) | (g6 << 5) | b5;
            *(dstPixel++) =
                ((pixel & 0xf8) << 8) // r5 (upper 5-bits of r8 channel) shifted to upper bits 11-15
                | ((pixel & 0xfc00) >> 5)  // g6 (upper 6-bits of g8 channel) shifted to bits 5-10
                | ((pixel & 0xf80000) >> 19); // b5 (upper 5-bits of b8 channel) shifted to bits 0-4
        }
    }
}

bool ColorBufferGl::isReadbackToFormatSupported(GfxstreamFormat outputFormat) {
    auto colorBufferParamsOpt = GetFormatOpenglParameters(m_format);
    if (!colorBufferParamsOpt) {
        const std::string formatString = ToString(m_format);
        GFXSTREAM_ERROR("ColorBufferGl::create(format:%s) unsupported.", formatString.c_str());
        return false;
    }
    const FormatOpenglParams& colorBufferParams = *colorBufferParamsOpt;

    auto outputParamsOpt = GetFormatOpenglParameters(m_format);
    if (!outputParamsOpt) {
        const std::string formatString = ToString(m_format);
        GFXSTREAM_ERROR("ColorBufferGl::create(format:%s) unsupported.", formatString.c_str());
        return false;
    }
    const FormatOpenglParams& outputParams = *outputParamsOpt;

    return m_pixelReadFormats.isSupported(
        colorBufferParams.internalFormat,
        colorBufferParams.pixelDataComponents,
        colorBufferParams.pixelDataType,
        outputParams.pixelDataComponents,
        outputParams.pixelDataType);
}

bool ColorBufferGl::readPixels(int x, int y, int width, int height, GfxstreamFormat pixelFormat,
                               void* pixels, uint32_t pixelsSize) {
    RecursiveScopedContextBind context(m_helper);
    if (!context.isOk()) {
        return false;
    }

    GL_SCOPED_DEBUG_GROUP("ColorBufferGl::readPixels(handle:%d fbo:%d tex:%d)", mHndl, m_fbo,
                          m_tex);

    auto formatParamsOpt = GetFormatOpenglParameters(pixelFormat);
    if (!formatParamsOpt) {
        const std::string formatString = ToString(pixelFormat);
        GFXSTREAM_ERROR("Format %s unsupported.", formatString.c_str());
        return false;
    }
    const FormatOpenglParams& formatParams = *formatParamsOpt;

    uint32_t sizeNeeded = width * height * formatParams.bpp;
    if (pixelsSize < sizeNeeded) {
        GFXSTREAM_ERROR("Insufficiently sized buffer for glReadPixels().");
        return false;
    }

    waitSync();
    if (s_gles2.glGetTexImage) {
        if (m_textureTarget == GL_TEXTURE_2D) {
            GLint currentIdx;
            s_gles2.glGetIntegerv(GL_TEXTURE_BINDING_2D, &currentIdx);

            s_gles2.glBindTexture(GL_TEXTURE_2D, m_tex);

            s_gles2.glGetTexImage(GL_TEXTURE_2D, 0, formatParams.pixelDataComponents, formatParams.pixelDataType, pixels);
            s_gles2.glBindTexture(GL_TEXTURE_2D, currentIdx);
        } else if (m_textureTarget == GL_TEXTURE_2D_ARRAY) {
            GLint currentIdx;
            s_gles2.glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &currentIdx);
            s_gles2.glBindTexture(GL_TEXTURE_2D_ARRAY, m_tex);
            s_gles2.glGetTexImage(GL_TEXTURE_2D_ARRAY, 0, formatParams.pixelDataComponents, formatParams.pixelDataType, pixels);
            s_gles2.glBindTexture(GL_TEXTURE_2D_ARRAY, currentIdx);

        } else {
            GFXSTREAM_ERROR("[%s:%d] GET HERE? layer count >= 2 ?", __func__, __LINE__);
            return false;
        }

        if(!isReadbackToFormatSupported(pixelFormat)) {
            if (pixelFormat == GfxstreamFormat::R5G6B5_UNORM ||
                pixelFormat == GfxstreamFormat::R8G8B8_UNORM) {
                    uint8_t* tmpPixels = new uint8_t[width * height * m_layer * 4];
                    convertRgbaToRgbPixels(pixels, tmpPixels, width, height, m_layer, pixelFormat);
                }
        }
            
        return true;

    } else {
        GFXSTREAM_ERROR("[%s:%d] GET HERE? glGetTexImage NOT EXIST!", __func__, __LINE__);
        return false;
    }

    if (!bindFbo(&m_fbo, m_tex, m_needFboReattach)) {
        return false;
    }

    m_needFboReattach = false;
    GLint prevAlignment = 0;
    bool res = true;
    s_gles2.glGetIntegerv(GL_PACK_ALIGNMENT, &prevAlignment);
    s_gles2.glPixelStorei(GL_PACK_ALIGNMENT, 1);

    if (isReadbackToFormatSupported(pixelFormat)) {
        s_gles2.glReadPixels(x, y, width, height, formatParams.pixelDataComponents,
                             formatParams.pixelDataType, pixels);
    } else {
        // Software readback. All GL drivers support RGBA readback. We try our best here to
        // support conversions from RGBA to some commonly requested formats.
        if (pixelFormat == GfxstreamFormat::R5G6B5_UNORM ||
            pixelFormat == GfxstreamFormat::R8G8B8_UNORM) {
            std::vector<uint8_t> tmpPixels(width * height * 4);
            s_gles2.glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, tmpPixels.data());
            convertRgbaToRgbPixels(pixels, tmpPixels.data(), width, height, m_layer, pixelFormat);
        } else {
            GFXSTREAM_ERROR(
                "UNIMPLEMENTED: GLES driver doesn't support readback for "
                "(components=0x%x type=0x%x) and no software conversion implemented.",
                formatParams.pixelDataComponents, formatParams.pixelDataType);
            res = false;
        }
    }
    s_gles2.glPixelStorei(GL_PACK_ALIGNMENT, prevAlignment);
    unbindFbo();
    return res;
}

bool ColorBufferGl::readPixelsScaled(int width, int height, int rotation, const Rect& rect,
                                     GfxstreamFormat pixelsFormat, void* pixels,
                                     const std::optional<std::array<float, 16>>& colorTransform) {
    if (m_layer > 1)
        GFXSTREAM_ERROR("[%s:%d] GET HERE? layerCount != 1 ?", __func__, __LINE__);
    RecursiveScopedContextBind context(m_helper);
    if (!context.isOk()) {
        return false;
    }
    bool useSnipping = rect.size.w != 0 && rect.size.h != 0;
    // Boundary check
    if (useSnipping &&
        (rect.pos.x < 0 || rect.pos.y < 0 || rect.pos.x + rect.size.w > width ||
         rect.pos.y + rect.size.h > height)) {
        GFXSTREAM_ERROR(
            "readPixelsScaled failed. Out-of-bound rectangle: (%d, %d) [%d x %d]"
            " with screen [%d x %d]",
            rect.pos.x, rect.pos.y, rect.size.w, rect.size.h);
        return false;
    }

    auto pixelDataComponentsOpt = GetPixelComponents(pixelsFormat);
    if (!pixelDataComponentsOpt) {
        const std::string formatString = ToString(pixelsFormat);
        GFXSTREAM_ERROR("Unsupported format %s", formatString.c_str());
        return false;
    }
    GLenum pixelDataComponents = *pixelDataComponentsOpt;

    auto pixelDataTypeOpt = GetPixelDataType(pixelsFormat);
    if (!pixelDataTypeOpt) {
        const std::string formatString = ToString(pixelsFormat);
        GFXSTREAM_ERROR("Unsupported format %s", formatString.c_str());
        return false;
    }
    const GLenum pixelDataType = *pixelDataTypeOpt;

    waitSync();
    GLuint tex;
    int type = get_gfxstream_window_operations().get_pico_emulator_monocular();
    if(type == 0) {
        tex = m_resizer->update(m_tex, width, height, rotation);
    } else {
        tex = m_resizer->update(m_tex, width * 2, height, rotation);
    }
    if (bindFbo(&m_scaleRotationFbo, tex, m_needFboReattach)) {
        m_needFboReattach = false;
        GLint prevAlignment = 0;
        s_gles2.glGetIntegerv(GL_PACK_ALIGNMENT, &prevAlignment);
        s_gles2.glPixelStorei(GL_PACK_ALIGNMENT, 1);
        // SwANGLE does not suppot glReadPixels with 3 channels.
        // In fact, the spec only require RGBA8888 format support. Supports for
        // other formats are optional.
        bool needConvert4To3Channel =
            pixelDataComponents == GL_RGB && pixelDataType == GL_UNSIGNED_BYTE &&
            (get_gfxstream_renderer() == SELECTED_RENDERER_SWIFTSHADER_INDIRECT ||
             get_gfxstream_renderer() == SELECTED_RENDERER_LAVAPIPE ||
             get_gfxstream_renderer() == SELECTED_RENDERER_ANGLE_INDIRECT);
        std::vector<uint8_t> tmpPixels;
        void* readPixelsDst = pixels;
        if (needConvert4To3Channel) {
            tmpPixels.resize(width * height * 4);
            pixelDataComponents = GL_RGBA;
            readPixelsDst = tmpPixels.data();
        }
        if (useSnipping) {
            s_gles2.glReadPixels(rect.pos.x, rect.pos.y, rect.size.w,
                                 rect.size.h, pixelDataComponents, pixelDataType, readPixelsDst);
            width = rect.size.w;
            height = rect.size.h;
        } else {
            int x = 0;
            if(get_gfxstream_window_operations().get_pico_emulator_monocular() == 2) {
                x = width;
            }
            GLint prevAlignment = 0;
            int size = width * height * (pixelDataComponents == GL_RGBA ? 4 : 3);
            s_gles2.glGetIntegerv(GL_PACK_ALIGNMENT, &prevAlignment);
            s_gles2.glPixelStorei(GL_PACK_ALIGNMENT, 1);
            s_gles2.glBindBuffer(GL_PIXEL_PACK_BUFFER, m_screenshotPbo);
            s_gles2.glBufferData(GL_PIXEL_PACK_BUFFER, size, 0, GL_STREAM_READ);
            s_gles2.glReadPixels(x, 0, width, height, pixelDataComponents, pixelDataType, 0);
            void* p = s_gles2.glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, size, GL_MAP_READ_BIT);
            memcpy(readPixelsDst, p, size);
            s_gles2.glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            s_gles2.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        }
        glm::mat4 colorTransformMat = glm::mat4(1.0f);
        if (colorTransform.has_value()) {
            colorTransformMat = glm::make_mat4(&(colorTransform.value()[0]));
        }
        if (needConvert4To3Channel) {
            uint8_t* src = tmpPixels.data();
            uint8_t* dst = static_cast<uint8_t*>(pixels);
            for (int h = 0; h < height; h++) {
                for (int w = 0; w < width; w++) {
                    if (colorTransform.has_value()) {
                        float r = src[0] / 255.0f;
                        float g = src[1] / 255.0f;
                        float b = src[2] / 255.0f;
                        const glm::vec4 transformed = colorTransformMat * glm::vec4(r,g,b,1.0f);
                        dst[0] = std::clamp(transformed[0] * 255, 0.0f, 255.0f);
                        dst[1] = std::clamp(transformed[1] * 255, 0.0f, 255.0f);
                        dst[2] = std::clamp(transformed[2] * 255, 0.0f, 255.0f);
                    } else {
                        memcpy(dst, src, 3);
                    }

                    dst += 3;
                    src += 4;
                }
            }
        }else if (colorTransform.has_value()) {
            uint8_t* outPixelsBytes = static_cast<uint8_t*>(pixels);
            for (int h = 0; h < height; h++) {
                for (int w = 0; w < width; w++) {
                    float r = outPixelsBytes[0] / 255.0f;
                    float g = outPixelsBytes[1] / 255.0f;
                    float b = outPixelsBytes[2] / 255.0f;
                    const glm::vec4 transformed = colorTransformMat * glm::vec4(r,g,b,1.0f);
                    outPixelsBytes[0] = std::clamp(transformed[0] * 255, 0.0f, 255.0f);
                    outPixelsBytes[1] = std::clamp(transformed[1] * 255, 0.0f, 255.0f);
                    outPixelsBytes[2] = std::clamp(transformed[2] * 255, 0.0f, 255.0f);
                    outPixelsBytes += 3;
                }
            }
        }
        s_gles2.glPixelStorei(GL_PACK_ALIGNMENT, prevAlignment);
        unbindFbo();
        return true;
    }

    return false;
}

bool ColorBufferGl::readPixelsYUVCached(int x, int y, int width, int height, void* pixels,
                                        uint32_t pixels_size) {
    if (m_layer > 1)
        GFXSTREAM_ERROR("[%s:%d] GET HERE? layerCount != 1 ?", __func__, __LINE__);
    RecursiveScopedContextBind context(m_helper);
    if (!context.isOk()) {
        return false;
    }

    waitSync();

    if (!m_yuv_converter) {
        return false;
    }

    m_yuv_converter->readPixels((uint8_t*)pixels, pixels_size);

    return true;
}

void ColorBufferGl::reformat(GfxstreamFormat format) {
    auto formatOpenglParamsOpt = GetFormatOpenglParameters(format, mInternalFormatOverride);
    if (!formatOpenglParamsOpt) {
        const std::string formatString = ToString(format);
        GFXSTREAM_ERROR("Unsupported format:%s.", formatString.c_str());
        return;
    }
    const FormatOpenglParams& formatOpenglParams = *formatOpenglParamsOpt;

    s_gles2.glBindTexture(m_textureTarget, m_tex);
    if (m_textureTarget == GL_TEXTURE_2D)
        s_gles2.glTexImage2D(GL_TEXTURE_2D, 0,
                             formatOpenglParams.internalFormat, m_width, m_height,
                             0, formatOpenglParams.pixelDataComponents,
                             formatOpenglParams.pixelDataType, nullptr);
    else
        s_gles2.glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, formatOpenglParams.internalFormat, m_width,
                             m_height, m_layer, 0, formatOpenglParams.pixelDataComponents,
                             formatOpenglParams.pixelDataType, nullptr);

    s_gles2.glBindTexture(m_textureTarget, m_blitTex);
    if (m_textureTarget == GL_TEXTURE_2D)
        s_gles2.glTexImage2D(GL_TEXTURE_2D, 0,
                             formatOpenglParams.internalFormat, m_width, m_height,
                             0, formatOpenglParams.pixelDataComponents,
                             formatOpenglParams.pixelDataType, nullptr);
    else
        s_gles2.glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, formatOpenglParams.internalFormat, m_width,
                             m_height, m_layer, 0, formatOpenglParams.pixelDataComponents,
                             formatOpenglParams.pixelDataType, nullptr);

    // EGL images need to be recreated because the EGL_KHR_image_base spec
    // states that respecifying an image (i.e. glTexImage2D) will generally
    // result in orphaning of the EGL image.
    s_egl.eglDestroyImageKHR(m_display, m_eglImage);
    m_eglImage = s_egl.eglCreateImageKHR(
            m_display, s_egl.eglGetCurrentContext(), EGL_GL_TEXTURE_2D_KHR,
            (EGLClientBuffer)SafePointerFromUInt(m_tex), (const EGLint *)(uint64_t)mHndl);

    s_egl.eglDestroyImageKHR(m_display, m_blitEGLImage);
    m_blitEGLImage = s_egl.eglCreateImageKHR(
            m_display, s_egl.eglGetCurrentContext(), EGL_GL_TEXTURE_2D_KHR,
            (EGLClientBuffer)SafePointerFromUInt(m_blitTex), NULL);

    s_gles2.glBindTexture(m_textureTarget, 0);

    m_format = format;
    mInternalFormatOverride = formatOpenglParams.internalFormat == GL_SRGB8_ALPHA8
                                  ? GL_SRGB8_ALPHA8
                                  : 0;
    m_numBytes = formatOpenglParams.bpp * m_width * m_height * m_layer;
}

void ColorBufferGl::swapYUVTextures(GfxstreamFormat format, uint32_t* textures) {
    if (format == GfxstreamFormat::NV12 && m_yuv_converter) {
        m_yuv_converter->swapTextures(format, textures);
        return;
    }

    const std::string formatString = ToString(format);
    GFXSTREAM_ERROR("Unsupported format %s", formatString.c_str());
}

bool ColorBufferGl::subUpdate(int x, int y, int width, int height,
                              GfxstreamFormat pixelsFormat, const void* pixels,
                              void* metadata) {
    RecursiveScopedContextBind context(m_helper);
    if (!context.isOk()) {
        return false;
    }

    const bool isYuvColorBuffer = IsYuvFormat(m_format);
    GLenum requestedInternalFormat = 0;
    if (metadata) {
        requestedInternalFormat =
            static_cast<const ColorBufferGlUploadMetadata*>(metadata)->guestInternalFormat;
    }
    const bool skipPixelUpload = requestedInternalFormat == GL_SRGB8_ALPHA8;

    if (m_needFormatCheck) {
        const GLenum formatOverride =
            requestedInternalFormat == GL_SRGB8_ALPHA8 ? GL_SRGB8_ALPHA8 : 0;
        if (!isYuvColorBuffer &&
            (m_format != pixelsFormat || mInternalFormatOverride != formatOverride)) {
            std::vector<uint8_t> prevContents;
            if (formatOverride == GL_SRGB8_ALPHA8) {
                prevContents.resize(m_numBytes);
                if (!readContents(&prevContents)) {
                    prevContents.clear();
                }
            }
            mInternalFormatOverride = formatOverride;
            reformat(pixelsFormat);
            m_needFormatCheck = false;
            if (!prevContents.empty()) {
                subUpdate(0, 0, m_width, m_height, m_format, prevContents.data(), nullptr);
            }
        }
        m_needFormatCheck = false;
    }

    // A GL_SRGB8_ALPHA8 update is used to switch the ColorBuffer's storage to sRGB. Preserve the
    // contents that were already produced through the shared image instead of uploading the
    // incoming bytes again. This matches the pre-GfxstreamFormat colorspace path.
    if (!skipPixelUpload && isYuvColorBuffer) {
        // This FBO will convert the YUV frame to RGB and render it to |m_tex|.
        if (m_layer > 1)
            GFXSTREAM_ERROR("[%s:%d] GET Here? layerCount != 1 ?", __func__, __LINE__);
        bindFbo(&m_yuv_conversion_fbo, m_tex, m_needFboReattach);

        // NOTE: using `m_format` seems incorrect but this might preserve some
        // historical behavior. See the
        //
        // * CreateOpenUpdateCloseColorBuffer_ReadNV12
        // * CreateOpenUpdateCloseColorBuffer_ReadNV12TOYUV420
        // * CreateOpenUpdateCloseColorBuffer_ReadYUV420
        // * CreateOpenUpdateCloseColorBuffer_ReadYV12
        //
        // tests which seem to sometimes upload RGB data and sometimes upload
        // YUV data.
        m_yuv_converter->drawConvertFromFormat(m_format, x, y, width, height, (char*)pixels, metadata);

        unbindFbo();

        // |m_tex| still needs to be bound afterwards
        s_gles2.glBindTexture(GL_TEXTURE_2D, m_tex);
    } else if (!skipPixelUpload) {
        auto formatOpenglParamsOpt = GetFormatOpenglParameters(pixelsFormat);
        if (!formatOpenglParamsOpt) {
            const std::string formatString = ToString(pixelsFormat);
            GFXSTREAM_ERROR("Unsupported format:%s.", formatString.c_str());
            return false;
        }
        const FormatOpenglParams& formatOpenglParams = *formatOpenglParamsOpt;

        s_gles2.glBindTexture(m_textureTarget, m_tex);
        s_gles2.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

        if (m_textureTarget == GL_TEXTURE_2D)
            s_gles2.glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, width, height,
                                    formatOpenglParams.pixelDataComponents,
                                    formatOpenglParams.pixelDataType, pixels);
        else
            s_gles2.glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, x, y, 0, width, height, m_layer,
                                    formatOpenglParams.pixelDataComponents,
                                    formatOpenglParams.pixelDataType, pixels);
    }

    if (m_fastBlitSupported) {
        s_gles2.glFlush();
        m_sync = (GLsync)s_egl.eglSetImageFenceANDROID(m_display, m_eglImage);
    }

    return true;
}

bool ColorBufferGl::replaceContents(const void* newContents, size_t numBytes) {
    ColorBufferGlUploadMetadata metadata = {
        .guestInternalFormat = mInternalFormatOverride,
    };
    return subUpdate(0, 0, m_width, m_height, m_format, newContents,
                     mInternalFormatOverride ? &metadata : nullptr);
}

bool ColorBufferGl::readContents(std::vector<uint8_t>* outContents) {
    if (m_yuv_converter) {
        // common code path for vk & gles
        if (m_layer > 1)
            GFXSTREAM_ERROR("[%s:%d] GET Here? layerCount != 1 ?", __func__, __LINE__);
        size_t needed = m_yuv_converter->getDataSize();
        outContents->resize(needed);
        return readPixelsYUVCached(0, 0, 0, 0, outContents->data(), outContents->size());
    } else {
        // Ensure correct memory alignment for tightly packed pixel data to prevent
        // heap corruption on some platforms (e.g., Windows with GL_UNSIGNED_SHORT_5_6_5).
        //
        // According to the OpenGL specification, the default value of GL_PACK_ALIGNMENT
        // is 4, which means each row of pixel data is expected to start on a 4-byte boundary.
        //
        // This default may cause problems if the actual row size (in bytes) is not a
        // multiple of 4. To avoid misaligned access or heap corruption, GL_PACK_ALIGNMENT
        // can be explicitly set to 1, 2, 4, or 8 using glPixelStorei.
        //
        // Setting it to 1 forces tightly packed rows with no padding between them.
        // This is safer when the row size does not naturally align to 4 bytes.
        // In such cases, explicitly setting the alignment to 1 ensures safe and correct memory access.
        if (shouldUseTightPackAlignment(m_format)) {
            s_gles2.glPixelStorei(GL_PACK_ALIGNMENT, 1);
        } else {
            s_gles2.glPixelStorei(GL_PACK_ALIGNMENT, 4); // default
        }
        outContents->resize(m_numBytes);
        return readPixels(0, 0, m_width, m_height, m_format, outContents->data(),
                          outContents->size());
    }
}

bool ColorBufferGl::blitFromCurrentReadBuffer(bool isSRGB) {
    RenderThreadInfoGl* const tInfo = RenderThreadInfoGl::get();
    if (!tInfo) {
        GFXSTREAM_FATAL("Render thread GL not available.");
    }

    if (!tInfo->currContext.get()) {
        // no Current context
        return false;
    }

    if (m_fastBlitSupported) {
        s_egl.eglBlitFromCurrentReadBufferANDROID(m_display, m_eglImage, isSRGB);
        m_sync = (GLsync)s_egl.eglSetImageFenceANDROID(m_display, m_eglImage);
    } else {
        // Copy the content of the current read surface into m_blitEGLImage.
        // This is done by creating a temporary texture, bind it to the EGLImage
        // then call glCopyTexSubImage2D().
        GLuint tmpTex;
        GLint currTexBind;
        if (tInfo->currContext->clientVersion() > GLESApi_CM) {
            if (m_layer > 1)
                GFXSTREAM_ERROR("[%s:%d] GET Here? layerCount != 1 ?", __func__, __LINE__);
            s_gles2.glGetIntegerv(GL_TEXTURE_BINDING_2D, &currTexBind);
            s_gles2.glGenTextures(1, &tmpTex);
            s_gles2.glBindTexture(GL_TEXTURE_2D, tmpTex);
            s_gles2.glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, m_blitEGLImage);

            const bool isGles3 = tInfo->currContext->clientVersion() > GLESApi_2;

            GLint prev_read_fbo = 0;
            if (isGles3) {
                // Make sure that we unbind any existing GL_READ_FRAMEBUFFER
                // before calling glCopyTexSubImage2D, otherwise we may blit
                // from the guest's current read framebuffer instead of the EGL
                // read buffer.
                s_gles2.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prev_read_fbo);
                if (prev_read_fbo != 0) {
                    s_gles2.glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                }
            } else {
                // On GLES 2, there are not separate read/draw framebuffers,
                // only GL_FRAMEBUFFER.  Per the EGL 1.4 spec section 3.9.3,
                // the draw surface must be bound to the calling thread's
                // current context, so GL_FRAMEBUFFER should be 0.  However, the
                // error case is not strongly defined and generating a new error
                // may break existing apps.
                //
                // Instead of the obviously wrong behavior of posting whatever
                // GL_FRAMEBUFFER is currently bound to, fix up the
                // GL_FRAMEBUFFER if it is non-zero.
                s_gles2.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_read_fbo);
                if (prev_read_fbo != 0) {
                    s_gles2.glBindFramebuffer(GL_FRAMEBUFFER, 0);
                }
            }

            // If the read buffer is multisampled, we need to resolve.
            GLint samples;
            s_gles2.glGetIntegerv(GL_SAMPLE_BUFFERS, &samples);
            if (isGles3 && samples > 0) {
                s_gles2.glBindTexture(GL_TEXTURE_2D, 0);

                GLuint resolve_fbo;
                GLint prev_draw_fbo;
                s_gles2.glGenFramebuffers(1, &resolve_fbo);
                s_gles2.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prev_draw_fbo);

                s_gles2.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolve_fbo);
                s_gles2.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,
                        GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                        tmpTex, 0);
                s_gles2.glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width,
                        m_height, GL_COLOR_BUFFER_BIT,
                        GL_NEAREST);
                s_gles2.glBindFramebuffer(GL_DRAW_FRAMEBUFFER,
                        (GLuint)prev_draw_fbo);

                s_gles2.glDeleteFramebuffers(1, &resolve_fbo);
                s_gles2.glBindTexture(GL_TEXTURE_2D, tmpTex);
            } else {
                // If the buffer is not multisampled, perform a normal texture copy.
                s_gles2.glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, m_width,
                        m_height);
            }

            if (prev_read_fbo != 0) {
                if (isGles3) {
                    s_gles2.glBindFramebuffer(GL_READ_FRAMEBUFFER,
                                              (GLuint)prev_read_fbo);
                } else {
                    s_gles2.glBindFramebuffer(GL_FRAMEBUFFER,
                                              (GLuint)prev_read_fbo);
                }
            }

            s_gles2.glDeleteTextures(1, &tmpTex);
            s_gles2.glBindTexture(GL_TEXTURE_2D, currTexBind);

            // clear GL errors, because its possible that the fbo format does not
            // match
            // the format of the read buffer, in the case of OpenGL ES 3.1 and
            // integer
            // RGBA formats.
            s_gles2.glGetError();
            // This is currently for dEQP purposes only; if we actually want these
            // integer FBO formats to actually serve to display something for human
            // consumption,
            // we need to change the egl image to be of the same format,
            // or we get some really psychedelic patterns.
        } else {
            // Like in the GLES 2 path above, correct the case where
            // GL_FRAMEBUFFER_OES is not bound to zero so that we don't blit
            // from arbitrary framebuffers.
            // Use GLES 2 because it internally has the same value as the GLES 1
            // API and it doesn't require GL_OES_framebuffer_object.
            GLint prev_fbo = 0;
            s_gles2.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
            if (prev_fbo != 0) {
                s_gles2.glBindFramebuffer(GL_FRAMEBUFFER, 0);
            }

            s_gles1.glGetIntegerv(GL_TEXTURE_BINDING_2D, &currTexBind);
            s_gles1.glGenTextures(1, &tmpTex);
            s_gles1.glBindTexture(GL_TEXTURE_2D, tmpTex);
            s_gles1.glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, m_blitEGLImage);
            s_gles1.glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, m_width,
                    m_height);
            s_gles1.glDeleteTextures(1, &tmpTex);
            s_gles1.glBindTexture(GL_TEXTURE_2D, currTexBind);

            if (prev_fbo != 0) {
                s_gles2.glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
            }
        }

        RecursiveScopedContextBind context(m_helper);
        if (!context.isOk()) {
            return false;
        }

        if (!bindFbo(&m_fbo, m_tex, m_needFboReattach)) {
            return false;
        }

        // Save current viewport and match it to the current colorbuffer size.
        GLint vport[4] = {
            0,
        };
        s_gles2.glGetIntegerv(GL_VIEWPORT, vport);
        s_gles2.glViewport(0, 0, m_width, m_height);

        // render m_blitTex
        m_textureDraw->draw(m_blitTex, 0., 0, 0, std::nullopt);

        // Restore previous viewport.
        s_gles2.glViewport(vport[0], vport[1], vport[2], vport[3]);
        unbindFbo();
    }

    return true;
}

bool ColorBufferGl::bindToTexture() {
    if (!m_eglImage) {
        return false;
    }

    RenderThreadInfoGl* const tInfo = RenderThreadInfoGl::get();
    if (!tInfo) {
        GFXSTREAM_FATAL("Render thread GL not available.");
    }

    if (!tInfo->currContext.get()) {
        return false;
    }

    if (tInfo->currContext->clientVersion() > GLESApi_CM) {
        s_gles2.glEGLImageTargetTexture2DOES(m_textureTarget, m_eglImage);
    } else {
        s_gles1.glEGLImageTargetTexture2DOES(m_textureTarget, m_eglImage);
    }
    return true;
}

bool ColorBufferGl::bindToTexture2() {
    if (!m_eglImage) {
        return false;
    }

    s_gles2.glEGLImageTargetTexture2DOES(m_textureTarget, m_eglImage);
    return true;
}

bool ColorBufferGl::bindToRenderbuffer() {
    if (!m_eglImage) {
        return false;
    }

    RenderThreadInfoGl* const tInfo = RenderThreadInfoGl::get();
    if (!tInfo) {
        GFXSTREAM_FATAL("Render thread GL not available.");
    }

    if (!tInfo->currContext.get()) {
        return false;
    }

    if (tInfo->currContext->clientVersion() > GLESApi_CM) {
        s_gles2.glEGLImageTargetRenderbufferStorageOES(GL_RENDERBUFFER_OES,
                                                       m_eglImage);
    } else {
        s_gles1.glEGLImageTargetRenderbufferStorageOES(GL_RENDERBUFFER_OES,
                                                       m_eglImage);
    }
    return true;
}

GLuint ColorBufferGl::getViewportScaledTexture() { return m_resizer->update(m_tex); }

void ColorBufferGl::setSync(bool debug) {
    m_sync = (GLsync)s_egl.eglSetImageFenceANDROID(m_display, m_eglImage);
    if (debug) fprintf(stderr, "%s: %u to %p\n", __func__, getHndl(), m_sync);
}

void ColorBufferGl::waitSync(bool debug) {
    if (debug) fprintf(stderr, "%s: %u sync %p\n", __func__, getHndl(), m_sync);
    if (m_sync) {
        s_egl.eglWaitImageFenceANDROID(m_display, m_sync);
    }
}

bool ColorBufferGl::post(GLuint tex, float rotation, float dx, float dy,
                         const std::optional<std::array<float, 16>>& colorTransform) {
    // NOTE: Do not call m_helper->setupContext() here!
    waitSync();
    return m_textureDraw->draw(tex, rotation, dx, dy, colorTransform);
}

bool ColorBufferGl::postViewportScaledWithOverlay(
    float rotation, float dx, float dy, float scaleX, float scaleY,
    const std::optional<std::array<float, 16>>& colorTransform) {
    // NOTE: Do not call m_helper->setupContext() here!
    waitSync();

    return m_textureDraw->drawWithOverlay(getViewportScaledTexture(), rotation, dx, dy, scaleX,
                                          scaleY, colorTransform);
}

bool ColorBufferGl::readback(unsigned char* img, bool readbackBgra) {
    if (m_layer > 1)
        GFXSTREAM_ERROR("[%s:%d] GET Here? layerCount != 1 ?", __func__, __LINE__);
    RecursiveScopedContextBind context(m_helper);
    if (!context.isOk()) {
        return false;
    }

    waitSync();

    if (bindFbo(&m_fbo, m_tex, m_needFboReattach)) {
        m_needFboReattach = false;
        // Flip the readback format if RED/BLUE components are swizzled.
        bool shouldReadbackBgra = m_BRSwizzle ? !readbackBgra : readbackBgra;
        GLenum format = shouldReadbackBgra ? GL_BGRA_EXT : GL_RGBA;
        int type = get_gfxstream_window_operations().get_pico_emulator_monocular();
        int w = m_width;
        if(type != 0) {
            w = w / 2;
        }
        s_gles2.glReadPixels(0, 0, w, m_height, format, GL_UNSIGNED_BYTE, img);
        unbindFbo();
    }
    return true;
}

bool ColorBufferGl::readbackAsync(GLuint buffer, bool readbackBgra) {
    if (m_layer > 1)
        GFXSTREAM_ERROR("[%s:%d] GET Here? layerCount != 1 ?", __func__, __LINE__);
    RecursiveScopedContextBind context(m_helper);
    if (!context.isOk()) {
        return false;
    }

    waitSync();

    if (bindFbo(&m_fbo, m_tex, m_needFboReattach)) {
        m_needFboReattach = false;
        s_gles2.glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
        bool shouldReadbackBgra = m_BRSwizzle ? !readbackBgra : readbackBgra;
        GLenum format = shouldReadbackBgra ? GL_BGRA_EXT : GL_RGBA;
        int type = get_gfxstream_window_operations().get_pico_emulator_monocular();
        int w = m_width;
        if(type != 0) {
            w = w / 2;
        }
        s_gles2.glReadPixels(0, 0, w, m_height, format, m_asyncReadbackType, 0);
        s_gles2.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        unbindFbo();
    }
    return true;
}

HandleType ColorBufferGl::getHndl() const { return mHndl; }

void ColorBufferGl::onSave(gfxstream::Stream* stream) {
    stream->putBe32(getHndl());
    stream->putBe32(static_cast<uint32_t>(m_width));
    stream->putBe32(static_cast<uint32_t>(m_height));
    stream->putBe32(static_cast<uint32_t>(m_layer));
    stream->putBe32(static_cast<uint32_t>(m_mipLevels));
    stream->putBe32(static_cast<uint32_t>(m_format));
    stream->putBe32(static_cast<uint32_t>(mInternalFormatOverride));
    // for debug
    assert(m_eglImage && m_blitEGLImage);
    stream->putBe32(reinterpret_cast<uintptr_t>(m_eglImage));
    stream->putBe32(reinterpret_cast<uintptr_t>(m_blitEGLImage));
    stream->putBe32(m_needFormatCheck);
}

std::unique_ptr<ColorBufferGl> ColorBufferGl::onLoad(gfxstream::Stream* stream,
                                                     EGLDisplay p_display, ContextHelper* helper,
                                                     TextureDraw* textureDraw,
                                                     bool fastBlitSupported,
                                                     const gfxstream::host::FeatureSet& features,
                                                     PixelReadFormats& pixelReadFormats) {
    HandleType hndl = static_cast<HandleType>(stream->getBe32());
    GLuint width = static_cast<GLuint>(stream->getBe32());
    GLuint height = static_cast<GLuint>(stream->getBe32());
    GLuint layer = static_cast<GLuint>(stream->getBe32());
    GLuint mipLevels = static_cast<GLuint>(stream->getBe32());
    GfxstreamFormat format = static_cast<GfxstreamFormat>(stream->getBe32());
    GLenum internalFormatOverride = static_cast<GLenum>(stream->getBe32());

    EGLImageKHR eglImage = reinterpret_cast<EGLImageKHR>(stream->getBe32());
    EGLImageKHR blitEGLImage = reinterpret_cast<EGLImageKHR>(stream->getBe32());
    uint32_t needFormatCheck = stream->getBe32();

    if (!eglImage) {
        return create(p_display, width, height, layer, mipLevels,format, hndl, helper,
                      textureDraw, fastBlitSupported, features, pixelReadFormats);
    }
    GLenum textureTarget = AHB_IMPORT(layer);
    if (layer == 2 && isFakeMultiviewTargetProcess()) {
        layer = 1;
        textureTarget = GL_TEXTURE_2D_ARRAY;
    }
    std::unique_ptr<ColorBufferGl> cb(
        new ColorBufferGl(p_display, hndl, width, height, layer, mipLevels, textureTarget,
                          helper, textureDraw, pixelReadFormats));
    cb->m_eglImage = eglImage;
    cb->m_blitEGLImage = blitEGLImage;
    assert(eglImage && blitEGLImage);
    cb->m_format = format;
    cb->mInternalFormatOverride = internalFormatOverride;
    cb->m_fastBlitSupported = fastBlitSupported;
    cb->m_needFormatCheck = needFormatCheck;

    auto formatOpenglParamsOpt = GetFormatOpenglParameters(format);
    if (!formatOpenglParamsOpt) {
        const std::string formatString = ToString(format);
        GFXSTREAM_ERROR("ColorBufferGl::create(format:%s) unsupported.", formatString.c_str());
        return nullptr;
    }
    FormatOpenglParams& formatOpenglParams = *formatOpenglParamsOpt;

    // TODO: set m_BRSwizzle properly
    cb->m_numBytes = ((unsigned long)formatOpenglParams.bpp) * width * height * layer;
    return cb;
}

void ColorBufferGl::restore() {
    RecursiveScopedContextBind context(m_helper);
    s_gles2.glGenTextures(1, &m_tex);
    s_gles2.glBindTexture(m_textureTarget, m_tex);
    s_gles2.glEGLImageTargetTexture2DOES(m_textureTarget, m_eglImage);

    s_gles2.glGenTextures(1, &m_blitTex);
    s_gles2.glBindTexture(m_textureTarget, m_blitTex);
    s_gles2.glEGLImageTargetTexture2DOES(m_textureTarget, m_blitEGLImage);
    s_gles2.glGenBuffers(1, &m_screenshotPbo);
    m_resizer = new TextureResize(m_width, m_height);
    if (IsYuvFormat(m_format)) {
        if (m_layer > 1)
            GFXSTREAM_ERROR("[%s:%d] GET Here? layerCount != 1 ?", __func__, __LINE__);
        m_yuv_converter.reset(new YUVConverter(m_width, m_height, m_format));
    }
}

void ColorBufferGl::postLayer(const ComposeLayer& l, int frameWidth, int frameHeight,
        const std::optional<std::array<float, 16>>& colorTransform) {
    waitSync();
    m_textureDraw->drawLayer(l, frameWidth, frameHeight, m_width, m_height,
                             getViewportScaledTexture(), colorTransform);
}

bool ColorBufferGl::importMemory(
    #if defined(_WIN32) || defined(__APPLE__)
            void* handle,
    #else
            int handle,
    #endif
            uint64_t size, bool dedicated, bool linearTiling) {
    RecursiveScopedContextBind context(m_helper);
    s_gles2.glCreateMemoryObjectsEXT(1, &m_memoryObject);
    if (dedicated) {
        static const GLint DEDICATED_FLAG = GL_TRUE;
        s_gles2.glMemoryObjectParameterivEXT(m_memoryObject,
                                             GL_DEDICATED_MEMORY_OBJECT_EXT,
                                             &DEDICATED_FLAG);
    }
    if (!handle) {
        GFXSTREAM_FATAL("Uninitialized external descriptor.");
    }

#if defined(_WIN32) || defined(__APPLE__)
    s_gles2.glImportMemoryWin32HandleEXT(m_memoryObject, size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT,
                                         handle);
#else
    s_gles2.glImportMemoryFdEXT(m_memoryObject, size, GL_HANDLE_TYPE_OPAQUE_FD_EXT, handle);
#endif
    GLenum error = s_gles2.glGetError();
    // TODO: fix error happened before importMemoryFdEXT
    if (error != GL_NO_ERROR) {
        GFXSTREAM_ERROR("Import external memory object with error: 0x%x", static_cast<int>(error));
        GFXSTREAM_ERROR("Failed to import external memory object with error: %d",
                        static_cast<int>(error));
        return false;
    }

    GLuint glTiling = linearTiling ? GL_LINEAR_TILING_EXT : GL_OPTIMAL_TILING_EXT;

    std::vector<uint8_t> prevContents;
    readContents(&prevContents);

    // s_gles2.glDeleteTextures(1, &m_tex);
    s_gles2.glDeleteFramebuffers(1, &m_fbo);
    m_fbo = 0;
    s_gles2.glDeleteFramebuffers(1, &m_scaleRotationFbo);
    m_scaleRotationFbo = 0;
    s_gles2.glDeleteFramebuffers(1, &m_yuv_conversion_fbo);
    m_yuv_conversion_fbo = 0;
    s_egl.eglDestroyImageKHR(m_display, m_eglImage);

    // s_gles2.glGenTextures(1, &m_tex);
    s_gles2.glBindTexture(m_textureTarget, m_tex);

    // HOST needed because we do not expose this to guest
    s_gles2.glTexParameteriHOST(m_textureTarget, GL_TEXTURE_TILING_EXT, glTiling);

    s_gles2.glTexParameteri(m_textureTarget, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    s_gles2.glTexParameteri(m_textureTarget, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    s_gles2.glTexParameteri(m_textureTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    s_gles2.glTexParameteri(m_textureTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    auto formatOpenglParamsOpt = GetFormatOpenglParameters(m_format, mInternalFormatOverride);
    if (!formatOpenglParamsOpt) {
        const std::string formatString = ToString(m_format);
        GFXSTREAM_ERROR("Unsupported format:%s.", formatString.c_str());
        return false;
    }
    const FormatOpenglParams& formatOpenglParams = *formatOpenglParamsOpt;

    if (m_format == GfxstreamFormat::B8G8R8A8_UNORM ||
        m_format == GfxstreamFormat::B10G10R10A2_UNORM) {
        if (m_textureTarget == GL_TEXTURE_2D)
            s_gles2.glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, formatOpenglParams.internalFormat,
                                         m_width, m_height, m_memoryObject, 0);
        else
            s_gles2.glTexStorageMem3DEXT(GL_TEXTURE_2D_ARRAY, 1, formatOpenglParams.internalFormat,
                                         m_width, m_height, m_layer, m_memoryObject, 0);
        s_gles2.glTexParameteri(m_textureTarget, GL_TEXTURE_SWIZZLE_B, GL_RED);
        s_gles2.glTexParameteri(m_textureTarget, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
        m_BRSwizzle = true;
    } else {
        if (m_textureTarget == GL_TEXTURE_2D)
            s_gles2.glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, formatOpenglParams.internalFormat,
                                         m_width, m_height, m_memoryObject, 0);
        else
            s_gles2.glTexStorageMem3DEXT(GL_TEXTURE_2D_ARRAY, 1, formatOpenglParams.internalFormat,
                                         m_width, m_height, m_layer, m_memoryObject, 0);
        m_BRSwizzle = false;
    }

    m_eglImage = s_egl.eglCreateImageKHR(
            m_display, s_egl.eglGetCurrentContext(), EGL_GL_TEXTURE_2D_KHR,
            (EGLClientBuffer)SafePointerFromUInt(m_tex), (const EGLint *)(uint64_t)mHndl);

    replaceContents(prevContents.data(), m_numBytes);

#ifdef _WIN32
    // Let the external descriptor close when going out of scope. From the
    // EXT_external_objects_win32 spec: importing a Windows handle does not transfer ownership
    // of the handle to the GL implementation.  For handle types defined as NT handles, the
    // application must release the handle using an appropriate system call when it is no longer
    // needed.
    CloseHandle(handle);
#elif __APPLE__
    // Released in the function freeExternalMemoryLocked
#else
    // Inform ManagedDescriptor not to close the fd, since the owner of the fd is transferred to
    // the GL driver. From the EXT_external_objects_fd spec: a successful import operation
    // transfers ownership of <fd> to the GL implementation, and performing any operation on
    // <fd> in the application after an import results in undefined behavior.
#endif
    return true;
}

bool ColorBufferGl::importYUVMemory(
#if defined(_WIN32) || defined(__APPLE__)
                            void* handle,
#else
                            int handle,
#endif
                            uint64_t size, bool dedicated, bool linearTiling, bool UV){

    RecursiveScopedContextBind context(m_helper);
    s_gles2.glCreateMemoryObjectsEXT(1, &m_memoryObject);
    if (dedicated) {
        static const GLint DEDICATED_FLAG = GL_TRUE;
        s_gles2.glMemoryObjectParameterivEXT(m_memoryObject,
                                             GL_DEDICATED_MEMORY_OBJECT_EXT,
                                             &DEDICATED_FLAG);
    }
    if (!handle) {
        GFXSTREAM_FATAL("Uninitialized external descriptor.");
    }

#if defined(_WIN32) || defined(__APPLE__)
    s_gles2.glImportMemoryWin32HandleEXT(m_memoryObject, size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT,
                                         handle);
#else
    s_gles2.glImportMemoryFdEXT(m_memoryObject, size, GL_HANDLE_TYPE_OPAQUE_FD_EXT, handle);
#endif
    GLenum error = s_gles2.glGetError();
    // TODO: fix error happened before importMemoryFdEXT
    if (error != GL_NO_ERROR) {
        GFXSTREAM_ERROR("Import external memory object with error: 0x%x", static_cast<int>(error));
         return false;
    }

    if (!m_yuv_converter) {
        GFXSTREAM_ERROR("%s: Yuv converter not initialized", __func__);
        return false;
    }

    GLuint glTiling = linearTiling ? GL_LINEAR_TILING_EXT : GL_OPTIMAL_TILING_EXT;
    GLuint texName_out[2];
    m_yuv_converter->getYUVGLTex(texName_out,m_width, m_height, UV);
  //  printf("get mYtex:%d, mUVtex:%d m_depth:%d .\n",texName_out[0],texName_out[1],m_depth);
    if (!UV)
        s_gles2.glBindTexture(GL_TEXTURE_2D, texName_out[0]);
    else
        s_gles2.glBindTexture(GL_TEXTURE_2D, texName_out[1]);

    s_gles2.glTexParameteriHOST(GL_TEXTURE_2D, GL_TEXTURE_TILING_EXT, glTiling);
    s_gles2.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    s_gles2.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    s_gles2.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    s_gles2.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    GLenum err = s_gles2.glGetError();

    if (!UV)
        s_gles2.glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, GL_LUMINANCE8_EXT, m_width, m_height, m_memoryObject, 0);
    else
        s_gles2.glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, GL_LUMINANCE8_ALPHA8_EXT, m_width/2, m_height/2, m_memoryObject, 0);

    err = s_gles2.glGetError();
    if (err){
        printf(" ColorBuffer::import  after  mUVtex gl error 0x%x. \n", err);
        return  false;
    }
    return  true;
}

bool ColorBufferGl::importEglNativePixmap(void* pixmap, bool preserveContent) {
    EGLImageKHR image = s_egl.eglCreateImageKHR(m_display, EGL_NO_CONTEXT, EGL_NATIVE_PIXMAP_KHR, pixmap, nullptr);

    if (image == EGL_NO_IMAGE_KHR) {
        fprintf(stderr, "%s: error: failed to import pixmap\n", __func__);
        return false;
    }

    // Assume pixmap is compatible with ColorBufferGl's current dimensions and internal format.
    // Note: YUV resource formats will automatically be converted by this helper function to their
    // corresponding host format (i.e. RGBA8888) for the internal format. This provides identical
    // behavior to what is set on eglSetImageInfoAndroid() during initial ColorBufferGl creation.
    if (m_layer > 1)
        GFXSTREAM_ERROR("[%s:%d] GET Here? layerCount != 1 ?", __func__, __LINE__);
    auto cbFormatOpenglParamsOpt = GetFormatOpenglParameters(m_format);
    if (!cbFormatOpenglParamsOpt) {
        const std::string formatString = ToString(m_format);
        GFXSTREAM_ERROR("Unsupported format:%s.", formatString.c_str());
        return false;
    }
    FormatOpenglParams& cbFormatOpenglParams = *cbFormatOpenglParamsOpt;

    EGLBoolean setInfoRes = s_egl.eglSetImageInfoANDROID(m_display, image, m_width, m_height,
                                                         cbFormatOpenglParams.internalFormat);
    if (EGL_TRUE != setInfoRes) {
        fprintf(stderr, "%s: error: failed to set image info\n", __func__);
        s_egl.eglDestroyImageKHR(m_display, image);
        return false;
    }

    RecursiveScopedContextBind context(m_helper);

    std::vector<uint8_t> contents;
    if (preserveContent) {
        readContents(&contents);
    }

    s_gles2.glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, (GLeglImageOES)NULL);
    s_egl.eglDestroyImageKHR(m_display, m_eglImage);

    m_eglImage = image;
    s_gles2.glBindTexture(GL_TEXTURE_2D, m_tex);
    s_gles2.glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, (GLeglImageOES)m_eglImage);

    if (preserveContent) {
        replaceContents(contents.data(), m_numBytes);
    }

    return true;
}

std::unique_ptr<BorrowedImageInfo> ColorBufferGl::getBorrowedImageInfo() {
    if (m_layer > 1)
        GFXSTREAM_ERROR("[%s:%d] GET Here? layerCount != 1 ?", __func__, __LINE__);
    auto info = std::make_unique<BorrowedImageInfoGl>();
    info->id = mHndl;
    info->width = m_width;
    info->height = m_height;
    info->texture = m_tex;
    info->onCommandsIssued = [this]() { setSync(); };
    return info;
}

}  // namespace gl
}  // namespace host
}  // namespace gfxstream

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

#include "render_thread_info.h"

#include "gfxstream/synchronization/Lock.h"
#include "frame_buffer.h"

#include <unordered_map>
#include <unordered_set>

namespace gfxstream {
namespace host {

using gfxstream::base::AutoLock;
using gfxstream::Stream;
using gfxstream::base::Lock;
namespace {

bool isFakeMultiviewEnabledByHostEnv() {
    const char* env = std::getenv("ANDROID_EMU_FAKEMV_ENABLE");
    if (!env || !*env) return false;
    if (!std::strcmp(env, "1") || !std::strcmp(env, "true") || !std::strcmp(env, "on")) {
        return true;
    }
    return false;
}

}  // namespace

static thread_local RenderThreadInfo* s_threadInfoPtr;

struct RenderThreadRegistry {
    Lock lock;
    std::unordered_set<RenderThreadInfo*> threadInfos;
};

static RenderThreadRegistry sRegistry;

RenderThreadInfo::RenderThreadInfo() {
    s_threadInfoPtr = this;
    AutoLock lock(sRegistry.lock);
    sRegistry.threadInfos.insert(this);
}

RenderThreadInfo::~RenderThreadInfo() {
    s_threadInfoPtr = nullptr;
    AutoLock lock(sRegistry.lock);
    sRegistry.threadInfos.erase(this);
}

RenderThreadInfo* RenderThreadInfo::get() {
    return s_threadInfoPtr;
}

// Loop over all active render thread infos. Takes the global render thread info lock.
void RenderThreadInfo::forAllRenderThreadInfos(std::function<void(RenderThreadInfo*)> f) {
    AutoLock lock(sRegistry.lock);
    for (auto info: sRegistry.threadInfos) {
        f(info);
    }
}

#if GFXSTREAM_ENABLE_HOST_GLES
void RenderThreadInfo::initGl() {
    m_glInfo.emplace();
}
#endif

void RenderThreadInfo::onSave(Stream* stream) {
    // TODO(b/309858017): remove if when ready to bump snapshot version
    if (FrameBuffer::getFB()->getFeatures().VulkanSnapshots.enabled()) {
        stream->putBe64(m_puid);
    }

#if GFXSTREAM_ENABLE_HOST_GLES
    if (m_glInfo) {
        stream->putBe32(1);
        m_glInfo->onSave(stream);
    } else {
        stream->putBe32(0);
    }
#endif

    if (m_vkInfo) {
        stream->putBe32(1);
        m_vkInfo->onSave(stream);
    } else {
        stream->putBe32(0);
    }
}

bool RenderThreadInfo::onLoad(Stream* stream) {
    // TODO(b/309858017): remove if when ready to bump snapshot version
    if (FrameBuffer::getFB()->getFeatures().VulkanSnapshots.enabled()) {
        m_puid = stream->getBe64();
    }

#if GFXSTREAM_ENABLE_HOST_GLES
    const bool loadGlInfo = stream->getBe32() == 1;
    if (loadGlInfo) {
        if (!m_glInfo) {
            m_glInfo.emplace();
        }
        if (!m_glInfo->onLoad(stream)) {
            return false;
        }
    }
#endif

    const bool loadVkInfo = stream->getBe32() == 1;
    if (loadVkInfo) {
        if (!m_vkInfo) {
            m_vkInfo.emplace();
        }
        if (!m_vkInfo->onLoad(stream)) {
            return false;
        }
    }

    return true;
}

void RenderThreadInfo::postLoadRefreshCurrentContextSurfacePtrs() {
#if GFXSTREAM_ENABLE_HOST_GLES
    if (m_glInfo) {
        m_glInfo->postLoadRefreshCurrentContextSurfacePtrs();
    }
#endif
}

bool isFakeMultiviewTargetProcess() {
    auto* tInfo = RenderThreadInfo::get();
    if (!tInfo) return false;
    if (!isFakeMultiviewEnabledByHostEnv()) return false;
    static constexpr uint32_t kVendorFlagFakeMultiview = 1u << 0;
    if (tInfo->m_fakeMvCbVendorFlagsActive &&
        (tInfo->m_fakeMvCbVendorFlags & kVendorFlagFakeMultiview)) {
        return true;
    }
    if (!tInfo->m_processName.has_value()) return false;

    const std::string& fullName = tInfo->m_processName.value();
    const size_t sep = fullName.find(':');
    const std::string name = (sep == std::string::npos) ? fullName : fullName.substr(sep + 1);

    static constexpr const char* kAllowlist[] = {
        "com.pico.spatial.runtime",
        "com.pico.mrservice",
    };

    for (const char* pkg : kAllowlist) {
        const size_t pkgLen = std::strlen(pkg);
        if (name == pkg) return true;
        if (name.size() > pkgLen && name.compare(0, pkgLen, pkg) == 0 && name[pkgLen] == ':') {
            return true;
        }
    }
    return false;
}

}  // namespace host
}  // namespace gfxstream

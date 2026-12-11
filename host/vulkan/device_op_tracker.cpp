// Copyright 2024 The Android Open Source Project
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

#include "device_op_tracker.h"

#include <algorithm>
#include <type_traits>

#include "gfxstream/common/logging.h"

namespace gfxstream {
namespace host {
namespace vk {
namespace {

constexpr const size_t kSizeLoggingThreshold = 200;
constexpr const auto kSizeLoggingTimeThreshold = std::chrono::seconds(1);

constexpr const auto kAutoDeleteTimeThreshold = std::chrono::seconds(5);

template <typename T>
inline constexpr bool always_false_v [[maybe_unused]] = false;

}  // namespace

DeviceOpTracker::DeviceOpTracker(VkDevice device, VulkanDispatch* deviceDispatch)
    : mDevice(device), mDeviceDispatch(deviceDispatch) {}

void DeviceOpTracker::AddPendingGarbage(DeviceOpWaitable waitable, VkFence fence,
                                        std::shared_ptr<FenceSyncState> fenceSyncState) {
    std::lock_guard<std::mutex> lock(mPendingGarbageMutex);

    mPendingGarbage.push_back(PendingGarbage{
        .waitable = std::move(waitable),
        .obj = fence,
        .fenceSyncState = std::move(fenceSyncState),
        .timepoint = std::chrono::system_clock::now(),
    });

    if (mPendingGarbage.size() > kSizeLoggingThreshold) {
        GFXSTREAM_WARNING("VkDevice:%p has %d pending garbage objects.", mDevice,
                          mPendingGarbage.size());
    }
}

void DeviceOpTracker::AddPendingGarbage(DeviceOpWaitable waitable, VkSemaphore semaphore) {
    std::lock_guard<std::mutex> lock(mPendingGarbageMutex);

    mPendingGarbage.push_back(PendingGarbage{
        .waitable = std::move(waitable),
        .obj = semaphore,
        .timepoint = std::chrono::system_clock::now(),
    });

    if (mPendingGarbage.size() > kSizeLoggingThreshold) {
        GFXSTREAM_WARNING("VkDevice:%p has %d pending garbage objects.", mDevice,
                          mPendingGarbage.size());
    }
}

void DeviceOpTracker::PollAndProcessGarbage() {
    std::lock_guard<std::mutex> executionLock(mPollExecutionMutex);
    if (!mPollingEnabled) {
        return;
    }

    std::deque<PollFunction> pollFunctions;
    {
        std::lock_guard<std::mutex> lock(mPollFunctionsMutex);
        pollFunctions.swap(mPollFunctions);
    }

    std::deque<PollFunction> pendingPollFunctions;
    for (auto& pollingFunc : pollFunctions) {
        if (pollingFunc.func() == DeviceOpStatus::kPending) {
            pendingPollFunctions.push_back(std::move(pollingFunc));
        }
    }

    {
        std::lock_guard<std::mutex> lock(mPollFunctionsMutex);
        while (!mPollFunctions.empty()) {
            pendingPollFunctions.push_back(std::move(mPollFunctions.front()));
            mPollFunctions.pop_front();
        }
        mPollFunctions.swap(pendingPollFunctions);

        if (mPollFunctions.size() > kSizeLoggingThreshold) {
            // Only report old-enough objects to avoid reporting lots of pending waitables
            // when many requests have been done in a small amount of time.
            const auto now = std::chrono::system_clock::now();
            const auto old = now - kSizeLoggingTimeThreshold;
            size_t numOldFuncs = std::count_if(
                mPollFunctions.begin(), mPollFunctions.end(),
                [old](const PollFunction& pollingFunc) {
                    return (pollingFunc.timepoint < old);
                });
            if (numOldFuncs > kSizeLoggingThreshold) {
                GFXSTREAM_WARNING(
                    "VkDevice:%p has %d pending waitables, %d taking more than %d milliseconds.",
                    mDevice, mPollFunctions.size(), numOldFuncs,
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        kSizeLoggingTimeThreshold));
            }
        }
    }

    const auto now = std::chrono::system_clock::now();
    const auto old = now - kAutoDeleteTimeThreshold;
    std::deque<PendingGarbage> garbageToProcess;
    {
        std::lock_guard<std::mutex> lock(mPendingGarbageMutex);

        // Assuming that pending garbage is added to the queue in the roughly the order
        // they are used, encountering an unsignaled/pending waitable likely means that
        // all pending garbage after is also still pending. This might not necessarily
        // always be the case but it is a simple heuristic to try to minimize the amount
        // of work performed here as it is expected that this function will be called
        // while processing other guest vulkan functions.
        auto firstPendingIt = std::find_if(mPendingGarbage.begin(), mPendingGarbage.end(),
                                           [old](const PendingGarbage& pendingGarbage) {
                                               if (pendingGarbage.timepoint < old) {
                                                   return /*still pending=*/false;
                                               }
                                               return !IsDone(pendingGarbage.waitable);
                                           });
        const size_t garbageCount = std::distance(mPendingGarbage.begin(), firstPendingIt);
        for (size_t i = 0; i < garbageCount; ++i) {
            garbageToProcess.push_back(std::move(mPendingGarbage.front()));
            mPendingGarbage.pop_front();
        }
    }

    std::deque<PendingGarbage> retryGarbage;
    for (auto& pendingGarbage : garbageToProcess) {
        if (pendingGarbage.timepoint < old) {
            const auto difference = std::chrono::duration_cast<std::chrono::milliseconds>(
                now - pendingGarbage.timepoint);
            GFXSTREAM_WARNING("VkDevice:%p had a waitable pending for %d milliseconds. "
                              "Leaking object.",
                              mDevice, difference.count());
            continue;
        }

        const bool processed =
            std::visit(
                [this, &pendingGarbage](auto&& arg) -> bool {
                    using T = std::decay_t<decltype(arg)>;
                    if constexpr (std::is_same_v<T, VkFence>) {
                        std::unique_lock<std::mutex> driverLock;
                        if (pendingGarbage.fenceSyncState) {
                            driverLock = std::unique_lock<std::mutex>(
                                pendingGarbage.fenceSyncState->driverMutex, std::try_to_lock);
                            if (!driverLock.owns_lock()) {
                                return false;
                            }
                            if (pendingGarbage.fenceSyncState->state ==
                                FenceSyncState::State::kDriverDestroyed) {
                                return true;
                            }
                            pendingGarbage.fenceSyncState->state =
                                FenceSyncState::State::kDriverDestroyed;
                        }
                        mDeviceDispatch->vkDestroyFence(mDevice, arg, nullptr);
                    } else if constexpr (std::is_same_v<T, VkSemaphore>) {
                        mDeviceDispatch->vkDestroySemaphore(mDevice, arg, nullptr);
                    } else {
                        static_assert(always_false_v<T>, "non-exhaustive visitor!");
                    }
                    return true;
                },
                pendingGarbage.obj);
        if (!processed) {
            retryGarbage.push_back(std::move(pendingGarbage));
        }
    }

    {
        std::lock_guard<std::mutex> lock(mPendingGarbageMutex);
        while (!retryGarbage.empty()) {
            mPendingGarbage.push_front(std::move(retryGarbage.back()));
            retryGarbage.pop_back();
        }
        if (mPendingGarbage.size() > kSizeLoggingThreshold) {
            GFXSTREAM_WARNING("VkDevice:%p has %d pending garbage objects.", mDevice,
                              mPendingGarbage.size());
        }
    }
}

void DeviceOpTracker::OnDestroyDevice() {
    mDeviceDispatch->vkDeviceWaitIdle(mDevice);

    PollAndProcessGarbage();

    std::lock_guard<std::mutex> executionLock(mPollExecutionMutex);
    mPollingEnabled = false;

    {
        std::lock_guard<std::mutex> pollFunctionsLock(mPollFunctionsMutex);
        if (mPollFunctions.size()) {
            // Should not keep polling fences after the device is destroyed
            GFXSTREAM_WARNING("VkDevice:%p has %d pending polling functions.", mDevice,
                                mPollFunctions.size());
            mPollFunctions.clear();
        }
    }

    {
        std::lock_guard<std::mutex> lock(mPendingGarbageMutex);
        if (!mPendingGarbage.empty()) {
            GFXSTREAM_WARNING("VkDevice:%p has %d leaking garbage objects on destruction.", mDevice,
                              mPendingGarbage.size());
        }
    }
}

void DeviceOpTracker::AddPendingDeviceOp(std::function<DeviceOpStatus()> pollFunction) {
    std::lock_guard<std::mutex> lock(mPollFunctionsMutex);
    mPollFunctions.push_back(PollFunction{
        .func = std::move(pollFunction),
        .timepoint = std::chrono::system_clock::now(),
    });
}

DeviceOpBuilder::DeviceOpBuilder(DeviceOpTracker& tracker) : mTracker(tracker) {}

DeviceOpBuilder::~DeviceOpBuilder() {
    if (!mSubmittedFence) {
        GFXSTREAM_FATAL("Invalid usage: failed to call OnQueueSubmittedWithFence().");
    }
}

VkFence DeviceOpBuilder::CreateFenceForOp() {
    const VkFenceCreateInfo fenceCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
    };
    VkFence fence = VK_NULL_HANDLE;
    VkResult result = mTracker.mDeviceDispatch->vkCreateFence(mTracker.mDevice, &fenceCreateInfo,
                                                              nullptr, &fence);

    mCreatedFence = fence;
    if (result != VK_SUCCESS) {
        GFXSTREAM_ERROR("DeviceOpBuilder failed to create VkFence!");
        return VK_NULL_HANDLE;
    }
    return fence;
}

DeviceOpWaitable DeviceOpBuilder::OnQueueSubmittedWithFence(
    VkFence fence, std::shared_ptr<FenceSyncState> fenceSyncState) {
    if (mCreatedFence.has_value() && fence != mCreatedFence) {
        GFXSTREAM_FATAL(
            "Invalid usage: failed to call OnQueueSubmittedWithFence() with the fence "
            "requested from CreateFenceForOp.");
    }
    mSubmittedFence = fence;

    const bool destroyFenceOnCompletion = mCreatedFence.has_value();
    std::shared_ptr<std::promise<void>> promise = std::make_shared<std::promise<void>>();
    DeviceOpWaitable future = promise->get_future().share();

    mTracker.AddPendingDeviceOp([device = mTracker.mDevice,
                                 deviceDispatch = mTracker.mDeviceDispatch, fence,
                                 promise = std::move(promise), destroyFenceOnCompletion,
                                 fenceSyncState = std::move(fenceSyncState)] {
        if (fence == VK_NULL_HANDLE) {
            return DeviceOpStatus::kDone;
        }

        std::unique_lock<std::mutex> driverLock;
        if (fenceSyncState) {
            driverLock =
                std::unique_lock<std::mutex>(fenceSyncState->driverMutex, std::try_to_lock);
            if (!driverLock.owns_lock()) {
                return DeviceOpStatus::kPending;
            }
            if (fenceSyncState->state == FenceSyncState::State::kDriverDestroyed) {
                GFXSTREAM_ERROR("VkFence:%p was destroyed while still tracked", fence);
                return DeviceOpStatus::kFailure;
            }
        }
        VkResult result = deviceDispatch->vkGetFenceStatus(device, fence);
        if (result == VK_NOT_READY) {
            return DeviceOpStatus::kPending;
        }

        if (destroyFenceOnCompletion) {
            deviceDispatch->vkDestroyFence(device, fence, nullptr);
        }
        promise->set_value();

        return result == VK_SUCCESS ? DeviceOpStatus::kDone : DeviceOpStatus::kFailure;
    });

    return future;
}

}  // namespace vk
}  // namespace host
}  // namespace gfxstream

// Copyright (C) 2025 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
#include "dependency_graph.h"

#include <string.h>
#include <algorithm>
#include <unordered_set>

#include "vk_reconstruction.h"
#include "vulkan_boxed_handles.h"

namespace gfxstream {
namespace host {
namespace vk {

#define DEBUG_RECONSTRUCTION 0

#if DEBUG_RECONSTRUCTION

#define DEBUG_RECON(fmt, ...) INFO(fmt, ##__VA_ARGS__);

#else

#define DEBUG_RECON(fmt, ...)

#endif

namespace {

bool hasImportedDeviceMemoryChild(const DependencyGraph& graph,
                                  const std::set<DependencyGraph::NodeId>& children) {
    for (const auto childId : children) {
        if (graph.getNodeIdType(childId) == Tag_VkDeviceMemory) {
            return true;
        }
    }
    return false;
}

bool isSnapshotSyntheticNodeType(uint64_t type) {
    switch (type) {
        case Tag_VkBindMemory:
        case Tag_VkMapMemory:
        case Tag_VkFreeMemory:
        case Tag_VkCmdOp:
        case Tag_VkUpdateDescriptorSets:
            return true;
        default:
            return false;
    }
}

}  // namespace

void DependencyGraph::removeGrandChildren(const NodeId id) {
    auto* nd = getDepNode(id);
    if (nd && !nd->childNodeIds.empty()) {
        std::vector<NodeId> children(nd->childNodeIds.begin(), nd->childNodeIds.end());

        for (auto child : children) {
            removeDescendantsOfHandle(child);
        }
    }
}

void DependencyGraph::removeDescendantsOfHandle(const NodeId id) {
    auto* nd = getDepNode(id);
    if (nd && !nd->childNodeIds.empty()) {
        std::vector<NodeId> children(nd->childNodeIds.begin(), nd->childNodeIds.end());

        for (auto child : children) {
            removeNodeAndDescendants(child);
        }
    }
}

bool DependencyGraph::isDeleteDelayedType(NodeId id) const {
    switch (getNodeIdType(id)) {
        case Tag_VkDescriptorSetLayout:
        case Tag_VkPipelineCache:
        case Tag_VkRenderPass:
        case Tag_VkSampler:
        case Tag_VkSamplerYcbcrConversion:
        case Tag_VkSamplerYcbcrConversionKHR:
        case Tag_VkShaderModule:
            return true;
        default:
            return false;
    }
}

// TODO: b/559186898, This potentially keeps alive many vk objects. Replace
// with proper parent-child object dependencies.
void DependencyGraph::removeNodesAndDescendants(const NodeId* toRemove, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        if (isDeleteDelayedType(toRemove[i])) {
            continue;
        }
        removeNodeAndDescendants(toRemove[i]);
    }
}

void DependencyGraph::removeNodeAndDescendants(NodeId id) {
    auto* nd = getDepNode(id);
    if (!nd) return;
    const auto apiCallId = nd->apiCallId;
    const auto nodeType = getNodeIdType(id);
    // set pendingRelease to PENDING, which means this node is waiting
    // for its children to be released before it can be released;
    if (nodeType == Tag_VkDeviceMemory) {
        if (nd->pendingRelease == PENDING) return;
        if (nd->pendingRelease == INITIAL &&
            hasImportedDeviceMemoryChild(*this, nd->childNodeIds)) {
            nd->pendingRelease = PENDING;
            return;
        }
    }
    // remove all children recursively
    if (!nd->childNodeIds.empty()) {
        std::vector<NodeId> children(nd->childNodeIds.begin(), nd->childNodeIds.end());
        for (auto child : children) {
            removeNodeAndDescendants(child);
        }
    }

    // Remove every reverse edge before erasing this node. A child can depend on
    // multiple Vulkan objects, for example an image view on both device and image.
    const std::vector<NodeId> parentNodeIds = nd->parentNodeIds;
    std::vector<NodeId> parentsToRelease;
    for (const auto parentNodeId : parentNodeIds) {
        if (auto* parentNode = getDepNode(parentNodeId)) {
            parentNode->childNodeIds.erase(id);
            const bool isParentDeviceMemory =
                getNodeIdType(parentNodeId) == Tag_VkDeviceMemory;
            if (isParentDeviceMemory &&
                parentNode->pendingRelease == PENDING &&
                !hasImportedDeviceMemoryChild(*this, parentNode->childNodeIds)) {
                parentNode->pendingRelease = NEEDRELEASE;
                parentsToRelease.push_back(parentNodeId);
            }
        }
    }

    if (apiCallId) {
        VkReconstruction::removeHandleFromApiInfo(apiCallId, id);
    }
    mDepId2DepNode.erase(id);

    if (isSnapshotSyntheticNodeType(nodeType)) {
        sBoxedHandleManager.remove(id);
    }

    for (const auto parentNodeId : parentsToRelease) {
        removeNodeAndDescendants(parentNodeId);
    }
}

void DependencyGraph::addNodes(const NodeId* ids, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        addDepNode(ids[i]);
    }
}

void DependencyGraph::addDepNode(NodeId id) {
    if (getDepNode(id)) {
        // this can happen, e.g.
        // vkGetDeviceQueue, can be called
        // multiple times with same queue
        // or enumerate physical device
        // multiple times
        return;
    }
    ++mTimestamp;
    auto nd = std::make_unique<DepNode>();
    nd->id = id;
    nd->timestamp = mTimestamp;
    mDepId2DepNode[id] = std::move(nd);
}

uint64_t DependencyGraph::getNodeIdType(NodeId nodeId) const { return (nodeId >> 48) & 0xFF; }

void DependencyGraph::addNodeIdDependencies(const NodeId* childrenIds, uint32_t childrenCount,
                                            NodeId parentNodeId) {
    for (uint32_t i = 0; i < childrenCount; ++i) {
        addDep(childrenIds[i], parentNodeId);
    }
}

void DependencyGraph::getIdsByTimestamp(std::vector<NodeId>& uniqApiRefsByTopoOrder) {
    // sort depnodes based on the timestamp
    std::map<uint64_t, DepNode*> time2node;
    for (const auto& [nodeId, item] : mDepId2DepNode) {
        time2node[item->timestamp] = item.get();
    }
    std::unordered_set<uint64_t> apiset;
    for (const auto& [timestamp, item] : time2node) {
        auto apiCallId = item->apiCallId;
        if (auto [_, inserted] = apiset.insert(apiCallId); inserted) {
            uniqApiRefsByTopoOrder.push_back(apiCallId);
        }
    }
}

DependencyGraph::DepNode* DependencyGraph::getDepNode(NodeId id) {
    if (mDepId2DepNode.find(id) == mDepId2DepNode.end()) return nullptr;
    auto& nd = mDepId2DepNode[id];
    return nd.get();
}

void DependencyGraph::clearChildDependencies(NodeId parentId) {
    auto* nd = getDepNode(parentId);
    if (nd) {
        for (const auto childId : nd->childNodeIds) {
            auto* child = getDepNode(childId);
            if (!child) continue;

            auto& parentNodeIds = child->parentNodeIds;
            parentNodeIds.erase(
                std::remove(parentNodeIds.begin(), parentNodeIds.end(), parentId),
                parentNodeIds.end());
        }
        nd->childNodeIds.clear();
    }
}

void DependencyGraph::associateWithApiCall(const NodeId* nodeIds, uint32_t count,
                                           ApiCallId apiCallId) {
    for (uint64_t i = 0; i < count; ++i) {
        auto* nd = getDepNode(nodeIds[i]);
        if (nd) {
            nd->apiCallId = apiCallId;
        }
    }
}

void DependencyGraph::clear() {
    mDepId2DepNode.clear();
}

void DependencyGraph::addDep(NodeId child_id, NodeId parent_id) {
    if (child_id == parent_id) {
        // don't do this, image depends on image, create on bound state
        // ignore; fixeme
        return;
    }
    auto ptype = getNodeIdType(parent_id);
    switch (ptype) {
        case Tag_VkInstance:
        case Tag_VkPhysicalDevice:
        case Tag_VkDevice:
        case Tag_VkDeviceMemory:
        case Tag_VkFramebuffer:
        case Tag_VkImageView:
        case Tag_VkImage:
        case Tag_VkBuffer:
        case Tag_VkBufferView:
        case Tag_VkPipeline:
        case Tag_VkSampler:
        case Tag_VkDescriptorSet:
        case Tag_VkDescriptorPool:
        case Tag_VkCommandPool:
        case Tag_VkCommandBuffer:
            break;
        default:
            return;
    }

    auto* child = getDepNode(child_id);
    auto* parent = getDepNode(parent_id);
    if (!child || !parent) return;

    auto ctype = getNodeIdType(child_id);

    if (ptype == Tag_VkDeviceMemory) {
        if (ctype == Tag_VkBindMemory) {
        } else if (ctype == Tag_VkMapMemory) {
        } else if (ctype == Tag_VkFreeMemory) {
        } else if (ctype == Tag_VkDeviceMemory) {
        } else {
            return;
        }
    }

    const bool inserted = parent->childNodeIds.insert(child_id).second;
    if (inserted) {
        child->parentNodeIds.push_back(parent_id);
    }
}

}  // namespace vk
}  // namespace host
}  // namespace gfxstream

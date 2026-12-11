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
#pragma once

#include <atomic>
#include <memory>
#include <map>
#include <set>
#include <unordered_map>
#include <vector>

namespace gfxstream {
namespace host {
namespace vk {

class DependencyGraph {
   public:
    using ApiCallId = uint64_t;
    using NodeId = uint64_t;
    enum MemoryReleaseState {
        // Default state.
        INITIAL = 0,
        // This VkDeviceMemory is still referenced by imported child VkDeviceMemory nodes.
        // Do not remove it from the graph yet.
        PENDING = 1,
        // All imported children are gone. It is now safe to release/remove the parent.
        NEEDRELEASE = 2,
    };
    struct DepNode {
        static constexpr const uint64_t kInvalidNodeId = 0;
        // id of this depnode, 0 is invalid
        // this id comes from boxed handle manager new_xxx
        // and boxed handle manager use the following format
        // <tag>-<gen>-<index>, this format does not follow
        // the id creation order. we keep it here as is, and
        // introduce timestamp to record the id creation order
        NodeId id{kInvalidNodeId};
        // the api that created this DepNode; 0 is invalid
        ApiCallId apiCallId{0};
        std::set<NodeId> childNodeIds;
        // Replay dependencies form a DAG, so a node can have multiple parents.
        std::vector<NodeId> parentNodeIds;

        // the increasing timestamp when this node is created
        // used by map to sort nodes
        uint64_t timestamp{0};
        // Used by snapshot external-memory teardown ordering.
        MemoryReleaseState pendingRelease{INITIAL};
    };

    void addNodes(const NodeId* ids, uint32_t count);

    void addNodeIdDependencies(const NodeId* nodeIds, uint32_t count, NodeId parentNodeId);

    uint64_t getNodeIdType(NodeId handle) const;

    void associateWithApiCall(const NodeId* nodeIds, uint32_t count, ApiCallId apiCallId);

    void clear();

    void addDep(NodeId child_id, NodeId parent_id);

    DepNode* getDepNode(NodeId id);

    void clearChildDependencies(NodeId id);

    void removeGrandChildren(const NodeId id);
    void removeNodesAndDescendants(const NodeId* toRemove, uint32_t count);
    bool isDeleteDelayedType(NodeId id) const;
    void removeDescendantsOfHandle(const NodeId handle);

    void addDepNode(NodeId id);

    void getIdsByTimestamp(std::vector<ApiCallId>& uniqApiRefsByTimestamp);

   private:
    void removeNodeAndDescendants(NodeId id);
    std::atomic<uint64_t> mTimestamp{DepNode::kInvalidNodeId};
    std::unordered_map<NodeId, std::unique_ptr<DepNode>> mDepId2DepNode;
};

}  // namespace vk
}  // namespace host
}  // namespace gfxstream

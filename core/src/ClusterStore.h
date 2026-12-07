/*
 * Copyright 2026 Fenris Creations
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include "ClusterAllocator.h"
#include "ClusterIndexPool.h"
#include "ClusterKeyTable.h"
#include "ClusterState.h"
#include "ClusterTypes.h"

/// State of the engine: input slots, clusters and the nodes that link them.
/// Everything lives in one memory block, so an update never allocates once the block is large enough.
class ClusterStore
{
public:
    ClusterStore();
    ~ClusterStore();
    ClusterStore(const ClusterStore&) = delete;
    ClusterStore& operator=(const ClusterStore&) = delete;
    bool Init(ClusterAllocator* in_pAllocator, uint32_t in_reserveInputs);
    void Term();
    void ClearState();

    /// Returns false if memory ran out.
    bool EnsureCapacity(uint32_t in_numInputs);

    uint32_t AllocateSlot();
    void FreeSlot(uint32_t in_slot);
    uint32_t AllocateCluster();

    /// The ID is reusable only after FlushReleasedClusters, so no ID names two clusters in one update.
    void ReleaseCluster(uint32_t in_cluster);

    void FlushReleasedClusters();

    /// Node that links an input to its home cluster.
    uint32_t GetPrimaryNode(uint32_t in_slot) const;

    /// Node through which an input fades out of its previous cluster.
    uint32_t GetSourceNode(uint32_t in_slot) const;

    bool IsPrimaryNode(uint32_t in_node) const;
    static uint32_t SlotOfNode(uint32_t in_node);
    void GetNodeGains(uint32_t in_node, float& out_gainStart, float& out_gainEnd) const;
    void AttachNode(uint32_t in_node, uint32_t in_cluster);

    /// Frees the cluster once it is empty.
    void DetachNode(uint32_t in_node);

    /// Marks the cluster as dissolving when no home input is left.
    void DropHomeInput(uint32_t in_cluster);

    ClusterSlot* slots;
    ClusterNode* nodes;           ///< Two per slot.
    ClusterPendingEntry* pending; ///< Inputs that need a cluster in this update.
    ClusterContribution* contributions;
    ClusterData* clusters;        ///< Indexed by cluster ID.
    ClusterInfo* infos;           ///< Clusters reported for this frame.
    ClusterMergeScratch scratch;
    ClusterKeyTable keyTable;

    uint32_t slotCapacity;
    uint32_t clusterCapacity;
    uint32_t slotEnd;        ///< One past the highest active slot.
    uint32_t clusterEnd;     ///< One past the highest used cluster ID.
    uint32_t liveClusters;
    uint32_t pendingCount;
    uint32_t infoCount;
    uint32_t contributionCount;
    uint32_t frame;          ///< Update counter.
    float positionSmoothing; ///< 0 when smoothing is off.

private:
    bool Reserve(uint32_t in_slotCapacity, uint32_t in_clusterCapacity);
    void ClearPointers();
    static void ResetNodes(ClusterNode* io_pNodes, size_t in_first, size_t in_count);
    void RebuildFreeSlots();
    void RebuildFreeClusters();

    /// Adds an aligned array to the block layout and returns its offset.
    static size_t TakeBytes(size_t& io_size, size_t in_bytes);

    ClusterAllocator* m_pAllocator;
    void* m_pBlock;                ///< Holds every array.
    ClusterIndexPool m_freeSlots;
    ClusterIndexPool m_freeClusters;
    uint32_t* m_pReleasedClusters; ///< Cluster IDs freed in this update.
    uint32_t m_releasedCount;
};

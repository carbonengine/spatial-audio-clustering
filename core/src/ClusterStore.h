/*
 * Copyright 2026 CCP ehf.
 *
 * This software was developed by CCP Games for spatial audio object clustering
 * in EVE Online and EVE Frontier.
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
 *
 * This license does not grant any rights to CCP's trademarks or game content.
 * EVE Online and EVE Frontier are registered trademarks of CCP ehf.
 */

#pragma once

#include "ClusterAllocator.h"
#include "ClusterIndexPool.h"
#include "ClusterKeyTable.h"
#include "ClusterState.h"
#include "ClusterTypes.h"

/// Owns the memory and the state of the cluster engine: the input slots, the clusters and the
/// nodes that link them. The other engine classes work on this state.
///
/// All arrays live in one block, so that growing is a single allocation and an update never allocates
/// once the block is large enough.
class ClusterStore
{
public:
    ClusterStore();
    ~ClusterStore();

    ClusterStore(const ClusterStore&) = delete;
    ClusterStore& operator=(const ClusterStore&) = delete;

    /// Sets the allocator and reserves memory for the given number of inputs.
    bool Init(ClusterAllocator* in_pAllocator, uint32_t in_reserveInputs);

    /// Frees all memory.
    void Term();

    /// Forgets all inputs and clusters and keeps the memory.
    void ClearState();

    /// Grows the memory so that the given number of inputs fits, and returns false if memory ran out.
    bool EnsureCapacity(uint32_t in_numInputs);

    /// Takes the lowest free slot.
    uint32_t AllocateSlot();

    /// Returns a slot to the free set.
    void FreeSlot(uint32_t in_slot);

    /// Takes the lowest free cluster.
    uint32_t AllocateCluster();

    /// Frees a cluster. Its ID can be reused only after FlushReleasedClusters, so that no ID names two clusters in one update.
    void ReleaseCluster(uint32_t in_cluster);

    /// Makes the clusters freed in this update available again.
    void FlushReleasedClusters();

    /// Returns the index of the node that links an input to its home cluster.
    uint32_t GetPrimaryNode(uint32_t in_slot) const;

    /// Returns the index of the node through which an input fades out of its previous cluster.
    uint32_t GetSourceNode(uint32_t in_slot) const;

    /// Returns true if the node links its input to its home cluster.
    bool IsPrimaryNode(uint32_t in_node) const;

    /// Returns the slot that owns a node.
    static uint32_t SlotOfNode(uint32_t in_node);

    /// Returns the gain ramp of a node for this frame.
    void GetNodeGains(uint32_t in_node, float& out_gainStart, float& out_gainEnd) const;

    /// Appends a node to the node list of a cluster.
    void AttachNode(uint32_t in_node, uint32_t in_cluster);

    /// Removes a node from its cluster and frees the cluster once it is empty.
    void DetachNode(uint32_t in_node);

    /// Removes one home input from a cluster and marks the cluster as dissolving when none is left.
    void DropHomeInput(uint32_t in_cluster);

    ClusterSlot* slots;                 ///< Input slots.
    ClusterNode* nodes;                 ///< Two nodes per slot.
    ClusterPendingEntry* pending;       ///< Inputs that need a cluster in this update.
    ClusterContribution* contributions; ///< Contributions reported for this frame.
    ClusterData* clusters;            ///< Clusters indexed by ID.
    ClusterInfo* infos;                 ///< Clusters reported for this frame.
    ClusterMergeScratch scratch;        ///< Work arrays of the merge pass.
    ClusterKeyTable keyTable;           ///< Slot of each input key.

    uint32_t slotCapacity;      ///< Number of slots.
    uint32_t clusterCapacity;   ///< Number of clusters.
    uint32_t slotEnd;           ///< One past the highest active slot.
    uint32_t clusterEnd;        ///< One past the highest used cluster ID.
    uint32_t liveClusters;      ///< Number of used clusters.
    uint32_t pendingCount;      ///< Number of inputs that need a cluster in this update.
    uint32_t infoCount;         ///< Number of clusters reported for this frame.
    uint32_t contributionCount; ///< Number of contributions reported for this frame.
    uint32_t frame;             ///< Update counter.
    float positionSmoothing;    ///< Position smoothing coefficient of the current update; 0 when smoothing is off.

private:
    /// Moves all state into one new block with the given capacities.
    bool Reserve(uint32_t in_slotCapacity, uint32_t in_clusterCapacity);

    /// Forgets every array pointer after the block is freed.
    void ClearPointers();

    /// Sets every node to unlinked, starting at the given node.
    static void ResetNodes(ClusterNode* io_pNodes, size_t in_first, size_t in_count);

    /// Marks every inactive slot as free.
    void RebuildFreeSlots();

    /// Marks every unused cluster as free.
    void RebuildFreeClusters();

    /// Adds an aligned array of the given size to a block layout and returns its offset.
    static size_t TakeBytes(size_t& io_size, size_t in_bytes);

    ClusterAllocator* m_pAllocator; ///< Allocator for all engine memory.
    void* m_pBlock;                 ///< Single memory block that holds all arrays.
    ClusterIndexPool m_freeSlots;   ///< Free slots.
    ClusterIndexPool m_freeClusters; ///< Free cluster IDs.
    uint32_t* m_pReleasedClusters;  ///< Cluster IDs freed in this update.
    uint32_t m_releasedCount;       ///< Number of cluster IDs freed in this update.
};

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

#include "ClusterTypes.h"

/// Persistent state of one input.
struct ClusterSlot
{
    uint64_t key;
    float dirX;           ///< Unit direction from the listener.
    float dirY;
    float dirZ;
    float range;          ///< Distance from the listener.
    float logRange;       ///< log2 of range, or 0 when distance does not count.
    double homeShare;     ///< Share the input adds to the sums of its home cluster.
    float fadeStart;      ///< Gain in the home cluster at the start of the frame.
    float fadeEnd;        ///< Gain in the home cluster at the end of the frame.
    uint32_t inputIndex;  ///< Index in this frame's input array.
    uint32_t seenFrame;   ///< Last update in which the input was present.
    uint32_t placedFrame; ///< Last update in which the input was placed as new.
    uint32_t priority;
    uint32_t group;
    uint32_t leaveFrames; ///< Consecutive updates outside the home cluster.
    uint32_t primaryLink; ///< Which of the slot's two nodes, 0 or 1, links to the home cluster.
    bool active;
    bool clusterable;     ///< False for passthrough inputs.
    bool excluded;        ///< Keeps a cluster of its own.
    bool centred;         ///< Too close to the listener to have a direction.
    bool finite;
    bool fading;          ///< Still fading out of its previous cluster.
    bool pending;         ///< Waits to be placed in this update.
};

/// Link of one input into the node list of one cluster. Slot s owns nodes 2s and 2s+1.
struct ClusterNode
{
    uint32_t cluster; ///< kNone while unlinked.
    uint32_t prev;
    uint32_t next;
};

/// Persistent state of one cluster.
struct ClusterData
{
    float dirX;               ///< Unit direction of the decision position.
    float dirY;
    float dirZ;
    float logRange;
    uint32_t group;
    bool used;
    bool dissolving;          ///< Has no home inputs left, or merges into another cluster.
    bool excluded;            ///< Holds an excluded input: nothing joins it and it never merges.
    bool centred;             ///< Takes inputs with no direction.
    bool reported;            ///< Has been reported at least once.
    bool busy;                ///< Took part in a merge in this update.
    bool changed;             ///< Inputs changed since the last refresh.
    float range;              ///< Distance of the decision position.
    float radius;             ///< Largest angle in degrees to a contributing input.
    float homeRadius;         ///< Largest angle in degrees to a home input.
    uint32_t head;            ///< Node list of the contributing inputs.
    uint32_t tail;
    uint32_t nodeCount;
    uint32_t homeCount;       ///< Inputs whose home is this cluster.
    uint32_t priority;
    uint32_t generation;      ///< Tells apart the clusters that used this ID.
    uint32_t mergeTarget;     ///< Cluster this one merges into, or kNone.
    uint32_t mergeTargetGeneration;
    uint32_t candidate;       ///< Nearest mergeable cluster in recent updates, or kNone.
    uint32_t candidateGeneration;
    uint32_t candidateFrames; ///< Consecutive updates with the same candidate.
    uint32_t representative;  ///< Input index of the contributing input with the largest gain.
    double sumX;              ///< Sums over the inputs, each times its gain at the end of the frame.
    double sumY;
    double sumZ;
    double sumRange;
    double sumWeight;
    float homeMetres;         ///< Largest distance to a home input.
    float reportDirX;         ///< Reported position and radius.
    float reportDirY;
    float reportDirZ;
    float reportRange;
    float reportRadius;
    double startX;            ///< The same sums with the gains at the start of the frame.
    double startY;
    double startZ;
    double startRange;
    double startWeight;
    double leftX;             ///< The same sums for inputs that ended in this update.
    double leftY;
    double leftZ;
    double leftRange;
    double leftWeight;
    double offsetX;           ///< Reported minus decision position; settles to 0.
    double offsetY;
    double offsetZ;
    double offsetRange;
    double offsetSpeedX;      ///< Change of the offset per frame.
    double offsetSpeedY;
    double offsetSpeedZ;
    double offsetSpeedRange;
};

/// Input that needs a cluster in this update.
struct ClusterPendingEntry
{
    uint64_t key;
    uint32_t index; ///< Input index before slots are assigned, slot index after.
};

/// Orders pending entries by input key, then by index.
struct ClusterPendingOrder
{
    bool operator()(const ClusterPendingEntry& in_first, const ClusterPendingEntry& in_second) const;
};

/// Work arrays of the merge pass, one entry per listed cluster.
struct ClusterMergeScratch
{
    uint32_t* ids;
    float* dirX;
    float* dirY;
    float* dirZ;
    float* logRange;
    uint64_t* mergeClass; ///< Group and centred flag combined.
    uint32_t* partner;    ///< Best merge partner.
    uint32_t* order;      ///< Listed clusters sorted by direction Z.
    double* distance;     ///< Distance to the best partner.
};

/// ClusterParams checked and converted for internal use.
struct ClusterEngineSettings
{
    explicit ClusterEngineSettings(const ClusterParams& in_params);

    double joinAngle;
    double leaveAngle;      ///< Beyond this angle a home input starts to leave.
    double cosJoin;
    double cosLeave;
    double distanceScale;   ///< Degrees added to the angle per doubling of distance.
    double nearFieldRadius;
    double maxDistance;
    double maxDistanceSq;
    double leaveDistanceSq; ///< Beyond this squared distance a home input starts to leave; 0 means no limit.
    float fadeStep;         ///< Gain change per frame of a crossfade.
    float positionSmoothing;
    double offsetStiffness; ///< Per-frame stiffness of the spring that settles the reported position.
    double offsetDecay;     ///< exp(-offsetStiffness).
    uint32_t dwellFrames;
    uint32_t excludePriorityAbove;
};

/// Set of free indices, one bit per index. Does not own its memory.
class ClusterIndexPool
{
public:
    ClusterIndexPool();

    /// The array must hold WordCount(in_capacity) words.
    void SetStorage(uint64_t* in_pWords, uint32_t in_capacity);

    static uint32_t WordCount(uint32_t in_capacity);

    /// Marks every index as taken.
    void Clear();

    void MarkFree(uint32_t in_index);

    /// Returns kNone if no index is free.
    uint32_t TakeLowest();

private:
    static uint32_t LowestSetBit(uint64_t in_word);

    uint64_t* m_pWords; ///< A set bit means the index is free.
    uint32_t m_capacity;
};

/// Entry of ClusterKeyTable.
struct ClusterHashEntry
{
    uint64_t key;
    uint32_t slot;
};

/// Open addressing hash table from input key to slot index. Does not own its memory.
class ClusterKeyTable
{
public:
    ClusterKeyTable();

    /// The capacity must be a power of two, or 0 with no array.
    void SetStorage(ClusterHashEntry* in_pEntries, uint32_t in_capacity);

    void Clear();

    /// Returns kNone if the key is missing.
    uint32_t Find(uint64_t in_key) const;

    /// The key must not be in the table.
    void Insert(uint64_t in_key, uint32_t in_slot);

    void Remove(uint64_t in_key);

private:
    uint32_t HomeOf(uint64_t in_key) const;

    ClusterHashEntry* m_pEntries;
    uint32_t m_mask; ///< Capacity minus one.
};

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

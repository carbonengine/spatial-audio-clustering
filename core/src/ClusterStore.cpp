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

#include "ClusterStore.h"

#include "ClusterConstants.h"
#include "ClusterMath.h"

#include <cstring>

using namespace ClusterConstants;

ClusterStore::ClusterStore()
    : slots(nullptr)
    , nodes(nullptr)
    , pending(nullptr)
    , contributions(nullptr)
    , clusters(nullptr)
    , infos(nullptr)
    , scratch()
    , keyTable()
    , slotCapacity(0)
    , clusterCapacity(0)
    , slotEnd(0)
    , clusterEnd(0)
    , liveClusters(0)
    , pendingCount(0)
    , infoCount(0)
    , contributionCount(0)
    , frame(0)
    , positionSmoothing(0.f)
    , m_pAllocator(nullptr)
    , m_pBlock(nullptr)
    , m_freeSlots()
    , m_freeClusters()
    , m_pReleasedClusters(nullptr)
    , m_releasedCount(0)
{
}

ClusterStore::~ClusterStore()
{
    Term();
}

bool ClusterStore::Init(ClusterAllocator* in_pAllocator, uint32_t in_reserveInputs)
{
    Term();
    if (in_pAllocator == nullptr || in_reserveInputs > kMaxCapacity)
    {
        return false;
    }
    m_pAllocator = in_pAllocator;
    if (in_reserveInputs == 0)
    {
        return true;
    }
    return Reserve(in_reserveInputs, in_reserveInputs * kClustersPerSlot);
}

void ClusterStore::Term()
{
    if (m_pBlock != nullptr && m_pAllocator != nullptr)
    {
        m_pAllocator->Free(m_pBlock);
    }
    m_pAllocator = nullptr;
    m_pBlock = nullptr;
    ClearPointers();
    slotCapacity = 0;
    clusterCapacity = 0;
    ClearState();
}

void ClusterStore::ClearPointers()
{
    slots = nullptr;
    nodes = nullptr;
    pending = nullptr;
    contributions = nullptr;
    clusters = nullptr;
    infos = nullptr;
    scratch.ids = nullptr;
    scratch.dirX = nullptr;
    scratch.dirY = nullptr;
    scratch.dirZ = nullptr;
    scratch.logRange = nullptr;
    scratch.mergeClass = nullptr;
    scratch.partner = nullptr;
    scratch.order = nullptr;
    scratch.distance = nullptr;
    keyTable.SetStorage(nullptr, 0);
    m_freeSlots.SetStorage(nullptr, 0);
    m_freeClusters.SetStorage(nullptr, 0);
    m_pReleasedClusters = nullptr;
}

void ClusterStore::ClearState()
{
    if (slotCapacity > 0)
    {
        memset(slots, 0, sizeof(ClusterSlot) * slotCapacity);
        ResetNodes(nodes, 0, static_cast<size_t>(slotCapacity) * 2u);
        keyTable.Clear();
    }
    if (clusterCapacity > 0)
    {
        memset(clusters, 0, sizeof(ClusterData) * clusterCapacity);
    }
    slotEnd = 0;
    clusterEnd = 0;
    liveClusters = 0;
    m_releasedCount = 0;
    pendingCount = 0;
    infoCount = 0;
    contributionCount = 0;
    frame = 0;
    RebuildFreeSlots();
    RebuildFreeClusters();
}

bool ClusterStore::EnsureCapacity(uint32_t in_numInputs)
{
    if (in_numInputs > kMaxCapacity)
    {
        return false;
    }
    if (in_numInputs <= slotCapacity && liveClusters + in_numInputs <= clusterCapacity)
    {
        return true;
    }

    uint32_t newSlotCapacity = slotCapacity;
    if (in_numInputs > newSlotCapacity)
    {
        newSlotCapacity = ClusterMath::MaxOf(newSlotCapacity * 2u, kMinGrowth);
        while (newSlotCapacity < in_numInputs)
        {
            newSlotCapacity *= 2u;
        }
    }
    uint32_t newClusterCapacity = ClusterMath::MaxOf(clusterCapacity, newSlotCapacity * kClustersPerSlot);
    if (liveClusters + in_numInputs > newClusterCapacity)
    {
        newClusterCapacity = ClusterMath::MaxOf(newClusterCapacity * 2u, liveClusters + in_numInputs);
    }
    return Reserve(newSlotCapacity, newClusterCapacity);
}

bool ClusterStore::Reserve(uint32_t in_slotCapacity, uint32_t in_clusterCapacity)
{
    if (m_pAllocator == nullptr)
    {
        return false;
    }

    const uint32_t hashCapacity = ClusterMath::NextPowerOfTwo(ClusterMath::MaxOf(in_slotCapacity * 2u, kMinGrowth));
    const uint32_t slotWords = ClusterIndexPool::WordCount(in_slotCapacity);
    const uint32_t clusterWords = ClusterIndexPool::WordCount(in_clusterCapacity);
    const size_t nodeCount = static_cast<size_t>(in_slotCapacity) * 2u;

    size_t size = 0;
    const size_t slotsAt = TakeBytes(size, sizeof(ClusterSlot) * in_slotCapacity);
    const size_t nodesAt = TakeBytes(size, sizeof(ClusterNode) * nodeCount);
    const size_t hashAt = TakeBytes(size, sizeof(ClusterHashEntry) * hashCapacity);
    const size_t freeSlotsAt = TakeBytes(size, sizeof(uint64_t) * slotWords);
    const size_t pendingAt = TakeBytes(size, sizeof(ClusterPendingEntry) * in_slotCapacity);
    const size_t contributionsAt = TakeBytes(size, sizeof(ClusterContribution) * nodeCount);
    const size_t clustersAt = TakeBytes(size, sizeof(ClusterData) * in_clusterCapacity);
    const size_t freeClustersAt = TakeBytes(size, sizeof(uint64_t) * clusterWords);
    const size_t releasedAt = TakeBytes(size, sizeof(uint32_t) * in_clusterCapacity);
    const size_t infosAt = TakeBytes(size, sizeof(ClusterInfo) * in_clusterCapacity);
    const size_t scratchIdsAt = TakeBytes(size, sizeof(uint32_t) * in_clusterCapacity);
    const size_t scratchXAt = TakeBytes(size, sizeof(float) * in_clusterCapacity);
    const size_t scratchYAt = TakeBytes(size, sizeof(float) * in_clusterCapacity);
    const size_t scratchZAt = TakeBytes(size, sizeof(float) * in_clusterCapacity);
    const size_t scratchLogRangeAt = TakeBytes(size, sizeof(float) * in_clusterCapacity);
    const size_t scratchClassAt = TakeBytes(size, sizeof(uint64_t) * in_clusterCapacity);
    const size_t scratchPartnerAt = TakeBytes(size, sizeof(uint32_t) * in_clusterCapacity);
    const size_t scratchOrderAt = TakeBytes(size, sizeof(uint32_t) * in_clusterCapacity);
    const size_t scratchDistanceAt = TakeBytes(size, sizeof(double) * in_clusterCapacity);

    void* pBlock = m_pAllocator->Alloc(size);
    if (pBlock == nullptr)
    {
        return false;
    }
    memset(pBlock, 0, size);
    char* pBase = static_cast<char*>(pBlock);

    ClusterSlot* pSlots = reinterpret_cast<ClusterSlot*>(pBase + slotsAt);
    ClusterNode* pNodes = reinterpret_cast<ClusterNode*>(pBase + nodesAt);
    ClusterData* pClusters = reinterpret_cast<ClusterData*>(pBase + clustersAt);
    const size_t oldNodeCount = static_cast<size_t>(slotCapacity) * 2u;
    if (slotCapacity > 0)
    {
        memcpy(pSlots, slots, sizeof(ClusterSlot) * slotCapacity);
        memcpy(pNodes, nodes, sizeof(ClusterNode) * oldNodeCount);
    }
    ResetNodes(pNodes, oldNodeCount, nodeCount);
    if (clusterCapacity > 0)
    {
        memcpy(pClusters, clusters, sizeof(ClusterData) * clusterCapacity);
    }

    void* pOldBlock = m_pBlock;
    m_pBlock = pBlock;
    slots = pSlots;
    nodes = pNodes;
    clusters = pClusters;
    pending = reinterpret_cast<ClusterPendingEntry*>(pBase + pendingAt);
    contributions = reinterpret_cast<ClusterContribution*>(pBase + contributionsAt);
    infos = reinterpret_cast<ClusterInfo*>(pBase + infosAt);
    scratch.ids = reinterpret_cast<uint32_t*>(pBase + scratchIdsAt);
    scratch.dirX = reinterpret_cast<float*>(pBase + scratchXAt);
    scratch.dirY = reinterpret_cast<float*>(pBase + scratchYAt);
    scratch.dirZ = reinterpret_cast<float*>(pBase + scratchZAt);
    scratch.logRange = reinterpret_cast<float*>(pBase + scratchLogRangeAt);
    scratch.mergeClass = reinterpret_cast<uint64_t*>(pBase + scratchClassAt);
    scratch.partner = reinterpret_cast<uint32_t*>(pBase + scratchPartnerAt);
    scratch.order = reinterpret_cast<uint32_t*>(pBase + scratchOrderAt);
    scratch.distance = reinterpret_cast<double*>(pBase + scratchDistanceAt);
    m_pReleasedClusters = reinterpret_cast<uint32_t*>(pBase + releasedAt);
    slotCapacity = in_slotCapacity;
    clusterCapacity = in_clusterCapacity;
    infoCount = 0;
    contributionCount = 0;

    keyTable.SetStorage(reinterpret_cast<ClusterHashEntry*>(pBase + hashAt), hashCapacity);
    keyTable.Clear();
    for (uint32_t slot = 0; slot < slotEnd; ++slot)
    {
        if (slots[slot].active)
        {
            keyTable.Insert(slots[slot].key, slot);
        }
    }
    m_freeSlots.SetStorage(reinterpret_cast<uint64_t*>(pBase + freeSlotsAt), in_slotCapacity);
    m_freeClusters.SetStorage(reinterpret_cast<uint64_t*>(pBase + freeClustersAt), in_clusterCapacity);
    RebuildFreeSlots();
    RebuildFreeClusters();

    if (pOldBlock != nullptr)
    {
        m_pAllocator->Free(pOldBlock);
    }
    return true;
}

void ClusterStore::ResetNodes(ClusterNode* io_pNodes, size_t in_first, size_t in_count)
{
    for (size_t node = in_first; node < in_count; ++node)
    {
        io_pNodes[node].cluster = kNone;
        io_pNodes[node].prev = kNone;
        io_pNodes[node].next = kNone;
    }
}

void ClusterStore::RebuildFreeSlots()
{
    m_freeSlots.Clear();
    for (uint32_t slot = 0; slot < slotCapacity; ++slot)
    {
        if (!slots[slot].active)
        {
            m_freeSlots.MarkFree(slot);
        }
    }
}

void ClusterStore::RebuildFreeClusters()
{
    m_freeClusters.Clear();
    for (uint32_t cluster = 0; cluster < clusterCapacity; ++cluster)
    {
        if (!clusters[cluster].used)
        {
            m_freeClusters.MarkFree(cluster);
        }
    }
}

size_t ClusterStore::TakeBytes(size_t& io_size, size_t in_bytes)
{
    const size_t offset = io_size;
    io_size = (io_size + in_bytes + kBlockAlignment - 1) & ~(kBlockAlignment - 1);
    return offset;
}

uint32_t ClusterStore::AllocateSlot()
{
    const uint32_t slot = m_freeSlots.TakeLowest();
    if (slot != kNone && slot >= slotEnd)
    {
        slotEnd = slot + 1u;
    }
    return slot;
}

void ClusterStore::FreeSlot(uint32_t in_slot)
{
    slots[in_slot].active = false;
    m_freeSlots.MarkFree(in_slot);
    while (slotEnd > 0 && !slots[slotEnd - 1u].active)
    {
        --slotEnd;
    }
}

uint32_t ClusterStore::AllocateCluster()
{
    const uint32_t cluster = m_freeClusters.TakeLowest();
    if (cluster != kNone && cluster >= clusterEnd)
    {
        clusterEnd = cluster + 1u;
    }
    return cluster;
}

void ClusterStore::ReleaseCluster(uint32_t in_cluster)
{
    ClusterData& cluster = clusters[in_cluster];
    cluster.used = false;
    cluster.dissolving = false;
    --liveClusters;
    m_pReleasedClusters[m_releasedCount++] = in_cluster;
}

void ClusterStore::FlushReleasedClusters()
{
    for (uint32_t index = 0; index < m_releasedCount; ++index)
    {
        m_freeClusters.MarkFree(m_pReleasedClusters[index]);
    }
    m_releasedCount = 0;
    while (clusterEnd > 0 && !clusters[clusterEnd - 1u].used)
    {
        --clusterEnd;
    }
}

uint32_t ClusterStore::GetPrimaryNode(uint32_t in_slot) const
{
    return in_slot * 2u + slots[in_slot].primaryLink;
}

uint32_t ClusterStore::GetSourceNode(uint32_t in_slot) const
{
    return in_slot * 2u + (slots[in_slot].primaryLink ^ 1u);
}

bool ClusterStore::IsPrimaryNode(uint32_t in_node) const
{
    return (in_node & 1u) == slots[SlotOfNode(in_node)].primaryLink;
}

uint32_t ClusterStore::SlotOfNode(uint32_t in_node)
{
    return in_node >> 1u;
}

void ClusterStore::GetNodeGains(uint32_t in_node, float& out_gainStart, float& out_gainEnd) const
{
    const ClusterSlot& slot = slots[SlotOfNode(in_node)];
    if (IsPrimaryNode(in_node))
    {
        out_gainStart = slot.fadeStart;
        out_gainEnd = slot.fadeEnd;
    }
    else
    {
        out_gainStart = 1.f - slot.fadeStart;
        out_gainEnd = 1.f - slot.fadeEnd;
    }
}

void ClusterStore::AttachNode(uint32_t in_node, uint32_t in_cluster)
{
    ClusterData& cluster = clusters[in_cluster];
    ClusterNode& node = nodes[in_node];
    node.cluster = in_cluster;
    node.prev = cluster.tail;
    node.next = kNone;
    if (cluster.tail != kNone)
    {
        nodes[cluster.tail].next = in_node;
    }
    else
    {
        cluster.head = in_node;
    }
    cluster.tail = in_node;
    ++cluster.nodeCount;
}

void ClusterStore::DetachNode(uint32_t in_node)
{
    ClusterNode& node = nodes[in_node];
    const uint32_t clusterIndex = node.cluster;
    ClusterData& cluster = clusters[clusterIndex];
    if (node.prev != kNone)
    {
        nodes[node.prev].next = node.next;
    }
    else
    {
        cluster.head = node.next;
    }
    if (node.next != kNone)
    {
        nodes[node.next].prev = node.prev;
    }
    else
    {
        cluster.tail = node.prev;
    }
    node.cluster = kNone;
    node.prev = kNone;
    node.next = kNone;
    --cluster.nodeCount;
    if (cluster.nodeCount == 0)
    {
        ReleaseCluster(clusterIndex);
    }
}

void ClusterStore::DropHomeInput(uint32_t in_cluster)
{
    ClusterData& cluster = clusters[in_cluster];
    --cluster.homeCount;
    if (cluster.homeCount == 0)
    {
        cluster.dissolving = true;
    }
}

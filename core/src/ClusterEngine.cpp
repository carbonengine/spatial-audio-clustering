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

#include "ClusterEngine.h"

#include "ClusterMath.h"

#include <cfloat>
#include <cmath>
#include <cstring>

using namespace ClusterConstants;

ClusterEngine::ClusterEngine()
    : m_store()
    , m_geometry(m_store)
    , m_membership(m_store, m_geometry)
{
}

ClusterEngine::~ClusterEngine()
{
    Term();
}

bool ClusterEngine::Init(ClusterAllocator* in_pAllocator, uint32_t in_reserveInputs)
{
    return m_store.Init(in_pAllocator, in_reserveInputs);
}

void ClusterEngine::Term()
{
    m_store.Term();
}

void ClusterEngine::Reset()
{
    m_store.ClearState();
}

bool ClusterEngine::Update(const ClusterInput* in_pInputs, uint32_t in_numInputs, const ClusterParams& in_params)
{
    if (in_numInputs > 0 && in_pInputs == nullptr)
    {
        return false;
    }
    if (!m_store.EnsureCapacity(in_numInputs))
    {
        return false;
    }

    const ClusterEngineSettings settings(in_params);
    ++m_store.frame;
    m_store.positionSmoothing = settings.positionSmoothing;

    MapInputs(in_pInputs, in_numInputs);
    UpdateSlots(in_pInputs, settings);
    m_membership.AdvanceFades(settings);
    m_geometry.RefreshClusters();
    m_membership.ProcessLeaves(settings);
    m_membership.PlacePendingInputs(settings);
    m_membership.MergeNearbyClusters(settings);
    BuildReport(settings);
    m_store.FlushReleasedClusters();
    return true;
}

uint32_t ClusterEngine::GetClusterCount() const
{
    return m_store.infoCount;
}

const ClusterInfo& ClusterEngine::GetCluster(uint32_t in_index) const
{
    static const ClusterInfo s_empty = {};
    if (in_index < m_store.infoCount)
    {
        return m_store.infos[in_index];
    }
    return s_empty;
}

uint32_t ClusterEngine::GetContributionCount() const
{
    return m_store.contributionCount;
}

const ClusterContribution& ClusterEngine::GetContribution(uint32_t in_index) const
{
    static const ClusterContribution s_empty = {};
    if (in_index < m_store.contributionCount)
    {
        return m_store.contributions[in_index];
    }
    return s_empty;
}

void ClusterEngine::MapInputs(const ClusterInput* in_pInputs, uint32_t in_numInputs)
{
    m_store.pendingCount = 0;
    for (uint32_t inputIndex = 0; inputIndex < in_numInputs; ++inputIndex)
    {
        const uint64_t key = in_pInputs[inputIndex].key;
        const uint32_t slotIndex = m_store.keyTable.Find(key);
        if (slotIndex == kNone)
        {
            AddPending(key, inputIndex);
            continue;
        }
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (slot.seenFrame == m_store.frame)
        {
            continue;
        }
        slot.seenFrame = m_store.frame;
        slot.inputIndex = inputIndex;
    }

    for (uint32_t slotIndex = 0; slotIndex < m_store.slotEnd; ++slotIndex)
    {
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (!slot.active)
        {
            continue;
        }
        if (slot.seenFrame != m_store.frame)
        {
            m_membership.ReleaseSlot(slotIndex);
            continue;
        }
        const ClusterInput& input = in_pInputs[slot.inputIndex];
        slot.group = input.group;
        if (slot.clusterable != input.clusterable)
        {
            m_membership.DetachSlot(slotIndex);
            slot.clusterable = input.clusterable;
            if (slot.clusterable)
            {
                AddPending(slot.key, slot.inputIndex);
            }
        }
    }

    ClusterMath::HeapSort(m_store.pending, m_store.pendingCount, ClusterPendingOrder());
    AssignPendingSlots(in_pInputs);
}

void ClusterEngine::AddPending(uint64_t in_key, uint32_t in_inputIndex)
{
    ClusterPendingEntry& entry = m_store.pending[m_store.pendingCount];
    entry.key = in_key;
    entry.index = in_inputIndex;
    ++m_store.pendingCount;
}

void ClusterEngine::AssignPendingSlots(const ClusterInput* in_pInputs)
{
    uint32_t written = 0;
    bool hasPrevious = false;
    uint64_t previousKey = 0;
    for (uint32_t read = 0; read < m_store.pendingCount; ++read)
    {
        const uint32_t inputIndex = m_store.pending[read].index;
        const ClusterInput& input = in_pInputs[inputIndex];
        if (hasPrevious && input.key == previousKey)
        {
            continue;
        }
        hasPrevious = true;
        previousKey = input.key;

        uint32_t slotIndex = m_store.keyTable.Find(input.key);
        if (slotIndex == kNone)
        {
            slotIndex = m_store.AllocateSlot();
            InitSlot(slotIndex, inputIndex, input);
            m_store.keyTable.Insert(input.key, slotIndex);
        }
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (!slot.clusterable)
        {
            continue;
        }
        slot.pending = true;
        m_store.pending[written].key = slot.key;
        m_store.pending[written].index = slotIndex;
        ++written;
    }
    m_store.pendingCount = written;
}

void ClusterEngine::InitSlot(uint32_t in_slot, uint32_t in_inputIndex, const ClusterInput& in_input)
{
    ClusterSlot& slot = m_store.slots[in_slot];
    memset(&slot, 0, sizeof(ClusterSlot));
    slot.key = in_input.key;
    slot.dirZ = 1.f;
    slot.fadeStart = 1.f;
    slot.fadeEnd = 1.f;
    slot.inputIndex = in_inputIndex;
    slot.seenFrame = m_store.frame;
    slot.priority = in_input.priority;
    slot.group = in_input.group;
    slot.active = true;
    slot.clusterable = in_input.clusterable;
}

void ClusterEngine::UpdateSlots(const ClusterInput* in_pInputs, const ClusterEngineSettings& in_settings)
{
    for (uint32_t slotIndex = 0; slotIndex < m_store.slotEnd; ++slotIndex)
    {
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (!slot.active)
        {
            continue;
        }
        const ClusterInput& input = in_pInputs[slot.inputIndex];
        slot.priority = input.priority;
        if (!slot.clusterable)
        {
            continue;
        }

        const double range = ReadPosition(slot, input.position, in_settings);

        const bool nearField = in_settings.nearFieldRadius > 0.0 && range < in_settings.nearFieldRadius;
        slot.excluded = !slot.finite || nearField || slot.priority > in_settings.excludePriorityAbove;
    }
}

double ClusterEngine::ReadPosition(ClusterSlot& io_slot, const ClusterVec3& in_position, const ClusterEngineSettings& in_settings)
{
    double range = 0.0;
    io_slot.centred = false;
    io_slot.finite = ClusterMath::IsFinitePosition(in_position);
    if (io_slot.finite)
    {
        const double x = in_position.x;
        const double y = in_position.y;
        const double z = in_position.z;
        range = std::sqrt(x * x + y * y + z * z);
        if (range < kMinRange)
        {
            io_slot.centred = true;
            io_slot.dirX = 0.f;
            io_slot.dirY = 0.f;
            io_slot.dirZ = 1.f;
        }
        else
        {
            io_slot.dirX = static_cast<float>(x / range);
            io_slot.dirY = static_cast<float>(y / range);
            io_slot.dirZ = static_cast<float>(z / range);
        }
    }
    io_slot.range = static_cast<float>(ClusterMath::MinOf(range, static_cast<double>(FLT_MAX)));
    if (in_settings.distanceScale > 0.0)
    {
        io_slot.logRange = ClusterMath::LogRange(io_slot.range);
    }
    else
    {
        io_slot.logRange = 0.f;
    }
    return range;
}

void ClusterEngine::BuildReport(const ClusterEngineSettings& in_settings)
{
    m_store.infoCount = 0;
    m_store.contributionCount = 0;
    for (uint32_t clusterIndex = 0; clusterIndex < m_store.clusterEnd; ++clusterIndex)
    {
        ClusterData& cluster = m_store.clusters[clusterIndex];
        if (!cluster.used)
        {
            continue;
        }
        if (cluster.changed)
        {
            m_geometry.RefreshCluster(clusterIndex);
        }
        m_geometry.SettleReportedPosition(cluster, in_settings);

        WriteInfo(clusterIndex, m_store.infos[m_store.infoCount]);
        cluster.reported = true;
        WriteContributions(cluster, m_store.infoCount);
        ++m_store.infoCount;
    }
}

void ClusterEngine::WriteInfo(uint32_t in_cluster, ClusterInfo& out_info) const
{
    const ClusterData& cluster = m_store.clusters[in_cluster];
    out_info.id = in_cluster;
    out_info.isNew = !cluster.reported;
    if (m_store.positionSmoothing > 0.f)
    {
        out_info.position.x = cluster.reportDirX * cluster.reportRange;
        out_info.position.y = cluster.reportDirY * cluster.reportRange;
        out_info.position.z = cluster.reportDirZ * cluster.reportRange;
        out_info.angularRadius = cluster.reportRadius;
    }
    else
    {
        out_info.position.x = cluster.dirX * cluster.range;
        out_info.position.y = cluster.dirY * cluster.range;
        out_info.position.z = cluster.dirZ * cluster.range;
        out_info.angularRadius = cluster.radius;
    }
    out_info.priority = cluster.priority;
    out_info.memberCount = cluster.nodeCount;
    out_info.representative = cluster.representative;
}

void ClusterEngine::WriteContributions(const ClusterData& in_cluster, uint32_t in_reportIndex)
{
    for (uint32_t node = in_cluster.head; node != kNone; node = m_store.nodes[node].next)
    {
        ClusterContribution& contribution = m_store.contributions[m_store.contributionCount++];
        contribution.input = m_store.slots[ClusterStore::SlotOfNode(node)].inputIndex;
        contribution.cluster = in_reportIndex;
        m_store.GetNodeGains(node, contribution.gainStart, contribution.gainEnd);
    }
}

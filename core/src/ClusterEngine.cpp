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

#include "ClusterEngine.h"

#include "ClusterConstants.h"
#include "ClusterEngineSettings.h"

using namespace ClusterConstants;

ClusterEngine::ClusterEngine()
    : m_store()
    , m_geometry(m_store)
    , m_placement(m_store, m_geometry)
    , m_inputMapper(m_store, m_placement)
    , m_merger(m_store, m_geometry, m_placement)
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

    m_inputMapper.MapInputs(in_pInputs, in_numInputs);
    m_inputMapper.UpdateSlots(in_pInputs, settings);
    m_inputMapper.AdvanceFades(settings);
    m_geometry.RefreshClusters();
    m_placement.ProcessLeaves(settings);
    m_placement.PlacePendingInputs(settings);
    m_merger.MergeNearbyClusters(settings);
    BuildReport();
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

void ClusterEngine::BuildReport()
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

        WriteInfo(clusterIndex, m_store.infos[m_store.infoCount]);
        cluster.reported = true;
        WriteContributions(cluster, m_store.infoCount);
        ++m_store.infoCount;

        FadeGhosts(cluster);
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

void ClusterEngine::FadeGhosts(ClusterData& io_cluster) const
{
    const float smoothing = m_store.positionSmoothing;
    if (smoothing > 0.f)
    {
        io_cluster.ghostX *= smoothing;
        io_cluster.ghostY *= smoothing;
        io_cluster.ghostZ *= smoothing;
        io_cluster.ghostRange *= smoothing;
        io_cluster.ghostWeight *= smoothing;
    }
    if (!(smoothing > 0.f) || io_cluster.ghostWeight <= kSmoothingSnap * io_cluster.reportWeight || io_cluster.ghostWeight < kGhostFloor)
    {
        io_cluster.ghostX = 0.0;
        io_cluster.ghostY = 0.0;
        io_cluster.ghostZ = 0.0;
        io_cluster.ghostRange = 0.0;
        io_cluster.ghostWeight = 0.0;
    }
}

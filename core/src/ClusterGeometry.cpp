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

#include "ClusterGeometry.h"

#include "ClusterConstants.h"
#include "ClusterMath.h"

#include <cfloat>
#include <cmath>

using namespace ClusterConstants;

ClusterGeometry::ClusterGeometry(ClusterStore& in_store)
    : m_store(in_store)
{
}

void ClusterGeometry::RefreshClusters()
{
    for (uint32_t cluster = 0; cluster < m_store.clusterEnd; ++cluster)
    {
        if (m_store.clusters[cluster].used)
        {
            RefreshCluster(cluster);
        }
    }
}

void ClusterGeometry::RefreshCluster(uint32_t in_cluster)
{
    ClusterData& cluster = m_store.clusters[in_cluster];
    const ClusterNode* nodes = m_store.nodes;
    const bool smoothing = m_store.positionSmoothing > 0.f;
    double sumX = 0.0;
    double sumY = 0.0;
    double sumZ = 0.0;
    double sumRange = 0.0;
    double sumWeight = 0.0;
    double reportX = 0.0;
    double reportY = 0.0;
    double reportZ = 0.0;
    double reportRange = 0.0;
    double reportWeight = 0.0;
    uint32_t priority = 0;
    bool excluded = false;
    uint32_t representative = kNone;
    double bestShareEnd = -1.0;
    double bestShareStart = -1.0;

    for (uint32_t node = cluster.head; node != kNone; node = nodes[node].next)
    {
        ClusterSlot& slot = m_store.slots[ClusterStore::SlotOfNode(node)];
        float gainStart = 0.f;
        float gainEnd = 0.f;
        m_store.GetNodeGains(node, gainStart, gainEnd);
        const bool counts = CountsTowardPosition(slot, cluster);
        const bool primary = m_store.IsPrimaryNode(node);
        const double fullShare = static_cast<double>(gainEnd);
        double share = 0.0;
        if (counts)
        {
            share = fullShare;
        }
        if (primary)
        {
            slot.homeShare = share;
        }
        sumX += share * slot.dirX;
        sumY += share * slot.dirY;
        sumZ += share * slot.dirZ;
        sumRange += share * slot.range;
        sumWeight += share;
        priority = ClusterMath::MaxOf(priority, slot.priority);
        excluded = excluded || (slot.excluded && primary);

        const double shareStart = static_cast<double>(gainStart);
        if (fullShare > bestShareEnd || (fullShare == bestShareEnd && shareStart > bestShareStart))
        {
            bestShareEnd = fullShare;
            bestShareStart = shareStart;
            representative = slot.inputIndex;
        }

        if (smoothing && counts && primary)
        {
            const double pull = static_cast<double>(slot.presence);
            reportX += pull * slot.dirX;
            reportY += pull * slot.dirY;
            reportZ += pull * slot.dirZ;
            reportRange += pull * slot.range;
            reportWeight += pull;
        }
    }

    cluster.sumX = sumX;
    cluster.sumY = sumY;
    cluster.sumZ = sumZ;
    cluster.sumRange = sumRange;
    cluster.sumWeight = sumWeight;
    ApplySums(cluster);

    float minDot = 1.f;
    float minHomeDot = 1.f;
    double homeMetresSq = 0.0;
    for (uint32_t node = cluster.head; node != kNone; node = nodes[node].next)
    {
        const ClusterSlot& slot = m_store.slots[ClusterStore::SlotOfNode(node)];
        if (!HasDirection(slot))
        {
            continue;
        }
        const float dot = slot.dirX * cluster.dirX + slot.dirY * cluster.dirY + slot.dirZ * cluster.dirZ;
        minDot = ClusterMath::MinOf(minDot, dot);
        if (m_store.IsPrimaryNode(node))
        {
            minHomeDot = ClusterMath::MinOf(minHomeDot, dot);
            homeMetresSq = ClusterMath::MaxOf(
                homeMetresSq, ClusterMath::SquaredDistance(slot.dirX, slot.dirY, slot.dirZ, slot.range, cluster.dirX,
                                                           cluster.dirY, cluster.dirZ, cluster.range));
        }
    }
    cluster.radius = static_cast<float>(ClusterMath::AngleFromDot(minDot));
    if (minHomeDot == minDot)
    {
        cluster.homeRadius = cluster.radius;
    }
    else
    {
        cluster.homeRadius = static_cast<float>(ClusterMath::AngleFromDot(minHomeDot));
    }
    cluster.homeMetres = static_cast<float>(std::sqrt(homeMetresSq));
    cluster.priority = priority;
    cluster.excluded = excluded;
    cluster.representative = representative;
    cluster.changed = false;

    if (smoothing)
    {
        UpdateReportedPosition(cluster, reportX, reportY, reportZ, reportRange, reportWeight);
    }
    else
    {
        cluster.reportDirX = cluster.dirX;
        cluster.reportDirY = cluster.dirY;
        cluster.reportDirZ = cluster.dirZ;
        cluster.reportRange = cluster.range;
        cluster.reportRadius = cluster.radius;
        cluster.reportWeight = cluster.sumWeight;
    }
}

void ClusterGeometry::UpdateReportedPosition(ClusterData& io_cluster, double in_sumX, double in_sumY, double in_sumZ,
                                             double in_sumRange, double in_sumWeight) const
{
    io_cluster.reportWeight = in_sumWeight;
    const double totalX = in_sumX + io_cluster.ghostX;
    const double totalY = in_sumY + io_cluster.ghostY;
    const double totalZ = in_sumZ + io_cluster.ghostZ;
    const double totalWeight = in_sumWeight + io_cluster.ghostWeight;
    if (totalWeight > 0.0)
    {
        const double length = std::sqrt(totalX * totalX + totalY * totalY + totalZ * totalZ);
        if (length > kCancelRatio * totalWeight)
        {
            io_cluster.reportDirX = static_cast<float>(totalX / length);
            io_cluster.reportDirY = static_cast<float>(totalY / length);
            io_cluster.reportDirZ = static_cast<float>(totalZ / length);
        }
        const double range = ClusterMath::MaxOf((in_sumRange + io_cluster.ghostRange) / totalWeight, 0.0);
        io_cluster.reportRange = static_cast<float>(ClusterMath::MinOf(range, static_cast<double>(FLT_MAX)));
    }

    float minReportDot = 1.f;
    for (uint32_t node = io_cluster.head; node != kNone; node = m_store.nodes[node].next)
    {
        const ClusterSlot& slot = m_store.slots[ClusterStore::SlotOfNode(node)];
        if (HasDirection(slot))
        {
            minReportDot = ClusterMath::MinOf(minReportDot, slot.dirX * io_cluster.reportDirX + slot.dirY * io_cluster.reportDirY +
                                                                slot.dirZ * io_cluster.reportDirZ);
        }
    }
    io_cluster.reportRadius = static_cast<float>(ClusterMath::AngleFromDot(minReportDot));
}

void ClusterGeometry::RefreshHomeRadius(ClusterData& io_cluster) const
{
    float minDot = 1.f;
    double homeMetresSq = 0.0;
    for (uint32_t node = io_cluster.head; node != kNone; node = m_store.nodes[node].next)
    {
        const ClusterSlot& slot = m_store.slots[ClusterStore::SlotOfNode(node)];
        if (m_store.IsPrimaryNode(node) && HasDirection(slot))
        {
            minDot = ClusterMath::MinOf(minDot, slot.dirX * io_cluster.dirX + slot.dirY * io_cluster.dirY + slot.dirZ * io_cluster.dirZ);
            homeMetresSq = ClusterMath::MaxOf(
                homeMetresSq, ClusterMath::SquaredDistance(slot.dirX, slot.dirY, slot.dirZ, slot.range, io_cluster.dirX,
                                                           io_cluster.dirY, io_cluster.dirZ, io_cluster.range));
        }
    }
    io_cluster.homeRadius = static_cast<float>(ClusterMath::AngleFromDot(minDot));
    io_cluster.homeMetres = static_cast<float>(std::sqrt(homeMetresSq));
}

void ClusterGeometry::AddDecisionWeight(ClusterData& io_cluster, ClusterSlot& io_slot) const
{
    double share = 0.0;
    if (CountsTowardPosition(io_slot, io_cluster))
    {
        share = 1.0;
    }
    io_slot.homeShare = share;
    ApplyShare(io_cluster, io_slot, share);
    io_cluster.priority = ClusterMath::MaxOf(io_cluster.priority, io_slot.priority);
}

void ClusterGeometry::RemoveDecisionWeight(ClusterData& io_cluster, ClusterSlot& io_slot) const
{
    ApplyShare(io_cluster, io_slot, -io_slot.homeShare);
}

void ClusterGeometry::ApplyShare(ClusterData& io_cluster, const ClusterSlot& in_slot, double in_share)
{
    io_cluster.changed = true;
    io_cluster.sumX += in_share * in_slot.dirX;
    io_cluster.sumY += in_share * in_slot.dirY;
    io_cluster.sumZ += in_share * in_slot.dirZ;
    io_cluster.sumRange += in_share * in_slot.range;
    io_cluster.sumWeight += in_share;
    if (io_cluster.sumWeight <= kCancelRatio * std::fabs(in_share))
    {
        io_cluster.sumX = 0.0;
        io_cluster.sumY = 0.0;
        io_cluster.sumZ = 0.0;
        io_cluster.sumRange = 0.0;
        io_cluster.sumWeight = 0.0;
    }
    ApplySums(io_cluster);
}

void ClusterGeometry::AddGhost(ClusterData& io_cluster, const ClusterSlot& in_slot) const
{
    if (!CountsTowardPosition(in_slot, io_cluster))
    {
        return;
    }
    const double pull = static_cast<double>(in_slot.presence);
    io_cluster.ghostX += pull * in_slot.dirX;
    io_cluster.ghostY += pull * in_slot.dirY;
    io_cluster.ghostZ += pull * in_slot.dirZ;
    io_cluster.ghostRange += pull * in_slot.range;
    io_cluster.ghostWeight += pull;
    io_cluster.changed = true;
}

bool ClusterGeometry::HasDirection(const ClusterSlot& in_slot)
{
    return in_slot.finite && !in_slot.centred;
}

bool ClusterGeometry::CountsTowardPosition(const ClusterSlot& in_slot, const ClusterData& in_cluster)
{
    if (in_cluster.homeCount <= 1)
    {
        return true;
    }
    return in_slot.finite && in_slot.centred == in_cluster.centred;
}

void ClusterGeometry::ApplySums(ClusterData& io_cluster)
{
    if (!(io_cluster.sumWeight > 0.0))
    {
        return;
    }
    const double length = std::sqrt(io_cluster.sumX * io_cluster.sumX + io_cluster.sumY * io_cluster.sumY +
                                     io_cluster.sumZ * io_cluster.sumZ);
    if (length > kCancelRatio * io_cluster.sumWeight)
    {
        io_cluster.dirX = static_cast<float>(io_cluster.sumX / length);
        io_cluster.dirY = static_cast<float>(io_cluster.sumY / length);
        io_cluster.dirZ = static_cast<float>(io_cluster.sumZ / length);
    }
    const double range = ClusterMath::MaxOf(io_cluster.sumRange / io_cluster.sumWeight, 0.0);
    io_cluster.range = static_cast<float>(ClusterMath::MinOf(range, static_cast<double>(FLT_MAX)));
    io_cluster.logRange = ClusterMath::LogRange(io_cluster.range);
}

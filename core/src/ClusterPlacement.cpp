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

#include "ClusterPlacement.h"

#include "ClusterConstants.h"
#include "ClusterMath.h"

#include <cmath>
#include <cstring>

using namespace ClusterConstants;

ClusterPlacement::ClusterPlacement(ClusterStore& in_store, ClusterGeometry& in_geometry)
    : m_store(in_store)
    , m_geometry(in_geometry)
{
}

void ClusterPlacement::ProcessLeaves(const ClusterEngineSettings& in_settings)
{
    for (uint32_t slotIndex = 0; slotIndex < m_store.slotEnd; ++slotIndex)
    {
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (!slot.active || !slot.clusterable || slot.pending || slot.fading)
        {
            continue;
        }
        const uint32_t clusterIndex = m_store.nodes[m_store.GetPrimaryNode(slotIndex)].cluster;
        if (clusterIndex == kNone)
        {
            continue;
        }
        ClusterData& cluster = m_store.clusters[clusterIndex];
        if (cluster.dissolving)
        {
            StartMove(slotIndex, FindFollowDestination(slotIndex, clusterIndex, in_settings), in_settings);
            continue;
        }
        if (slot.group != cluster.group)
        {
            if (cluster.nodeCount > 1)
            {
                StartMove(slotIndex, FindPlacement(slotIndex, clusterIndex, in_settings), in_settings);
                continue;
            }
            cluster.group = slot.group;
        }
        if (cluster.homeCount <= 1)
        {
            cluster.centred = slot.centred;
        }
        if (!IsOutsideCluster(slot, cluster, in_settings))
        {
            slot.leaveFrames = 0;
            continue;
        }
        if (slot.leaveFrames < kNone)
        {
            ++slot.leaveFrames;
        }
        if (slot.leaveFrames < in_settings.dwellFrames)
        {
            continue;
        }
        StartMove(slotIndex, FindPlacement(slotIndex, clusterIndex, in_settings), in_settings);
    }
}

void ClusterPlacement::PlacePendingInputs(const ClusterEngineSettings& in_settings)
{
    for (uint32_t index = 0; index < m_store.pendingCount; ++index)
    {
        const uint32_t slotIndex = m_store.pending[index].index;
        m_store.slots[slotIndex].pending = false;
        m_store.slots[slotIndex].placedFrame = m_store.frame;
        JoinCluster(slotIndex, FindPlacement(slotIndex, kNone, in_settings));
    }
    m_store.pendingCount = 0;
}

bool ClusterPlacement::IsOutsideCluster(const ClusterSlot& in_slot, const ClusterData& in_cluster,
                                        const ClusterEngineSettings& in_settings) const
{
    if (in_cluster.homeCount <= 1)
    {
        return false;
    }
    if (in_slot.excluded || in_slot.centred != in_cluster.centred)
    {
        return true;
    }
    if (in_settings.leaveDistanceSq > 0.0 &&
        ClusterMath::SquaredDistance(in_slot.dirX, in_slot.dirY, in_slot.dirZ, in_slot.range, in_cluster.dirX, in_cluster.dirY,
                                     in_cluster.dirZ, in_cluster.range) > in_settings.leaveDistanceSq)
    {
        return true;
    }
    return IsBeyondLeaveAngle(in_slot, in_cluster, in_settings);
}

bool ClusterPlacement::IsBeyondLeaveAngle(const ClusterSlot& in_slot, const ClusterData& in_cluster,
                                          const ClusterEngineSettings& in_settings) const
{
    const float dot = in_slot.dirX * in_cluster.dirX + in_slot.dirY * in_cluster.dirY + in_slot.dirZ * in_cluster.dirZ;
    if (in_settings.distanceScale <= 0.0)
    {
        return dot < in_settings.cosLeave;
    }
    const double rangeTerm = in_settings.distanceScale * std::fabs(static_cast<double>(in_slot.logRange) - in_cluster.logRange);
    const double halfChord = std::sqrt(ClusterMath::MaxOf(0.0, 0.5 * (1.0 - dot)));
    if (rangeTerm + kPi * halfChord * kDegreesPerRadian <= in_settings.leaveAngle)
    {
        return false;
    }
    if (rangeTerm + 2.0 * halfChord * kDegreesPerRadian > in_settings.leaveAngle)
    {
        return true;
    }
    return ClusterMath::AngleFromDot(dot) + rangeTerm > in_settings.leaveAngle;
}

uint32_t ClusterPlacement::FindFollowDestination(uint32_t in_slot, uint32_t in_from, const ClusterEngineSettings& in_settings)
{
    const ClusterSlot& slot = m_store.slots[in_slot];
    if (!slot.excluded)
    {
        const uint32_t target = ResolveMergeTarget(in_from);
        if (target != kNone && IsJoinable(m_store.clusters[target], slot.group, slot.centred))
        {
            return target;
        }
    }
    return FindPlacement(in_slot, in_from, in_settings);
}

uint32_t ClusterPlacement::FindPlacement(uint32_t in_slot, uint32_t in_exclude, const ClusterEngineSettings& in_settings)
{
    if (m_store.slots[in_slot].excluded)
    {
        return CreateCluster(in_slot);
    }
    const uint32_t nearest = FindNearestCluster(in_slot, in_exclude, in_settings);
    if (nearest != kNone)
    {
        return nearest;
    }
    return CreateCluster(in_slot);
}

uint32_t ClusterPlacement::ResolveMergeTarget(uint32_t in_cluster) const
{
    uint32_t target = m_store.clusters[in_cluster].mergeTarget;
    uint32_t generation = m_store.clusters[in_cluster].mergeTargetGeneration;
    for (uint32_t step = 0; step < m_store.clusterCapacity && target != kNone; ++step)
    {
        const ClusterData& cluster = m_store.clusters[target];
        if (!cluster.used || cluster.generation != generation)
        {
            return kNone;
        }
        if (!cluster.dissolving)
        {
            return target;
        }
        generation = cluster.mergeTargetGeneration;
        target = cluster.mergeTarget;
    }
    return kNone;
}

uint32_t ClusterPlacement::FindNearestCluster(uint32_t in_slot, uint32_t in_exclude, const ClusterEngineSettings& in_settings) const
{
    const ClusterSlot& slot = m_store.slots[in_slot];
    const bool useDistance = in_settings.distanceScale > 0.0;
    double bestScore = in_settings.cosJoin;
    if (useDistance)
    {
        bestScore = in_settings.joinAngle;
    }
    double cosBest = in_settings.cosJoin;
    uint32_t best = kNone;
    for (uint32_t clusterIndex = 0; clusterIndex < m_store.clusterEnd; ++clusterIndex)
    {
        const ClusterData& cluster = m_store.clusters[clusterIndex];
        if (clusterIndex == in_exclude || !IsJoinable(cluster, slot.group, slot.centred))
        {
            continue;
        }
        const double dot = slot.dirX * cluster.dirX + slot.dirY * cluster.dirY + slot.dirZ * cluster.dirZ;
        if (dot <= cosBest)
        {
            continue;
        }
        if (useDistance)
        {
            const double rangeTerm = in_settings.distanceScale * std::fabs(static_cast<double>(slot.logRange) - cluster.logRange);
            if (rangeTerm >= bestScore)
            {
                continue;
            }
            const double distance = ClusterMath::AngleFromDot(dot) + rangeTerm;
            if (distance < bestScore && IsWithinMaxDistance(slot, cluster, in_settings))
            {
                bestScore = distance;
                cosBest = ClusterMath::CosineLimit(distance);
                best = clusterIndex;
            }
        }
        else if (dot > bestScore && IsWithinMaxDistance(slot, cluster, in_settings))
        {
            bestScore = dot;
            best = clusterIndex;
        }
    }
    return best;
}

bool ClusterPlacement::IsWithinMaxDistance(const ClusterSlot& in_slot, const ClusterData& in_cluster,
                                           const ClusterEngineSettings& in_settings)
{
    if (in_settings.maxDistanceSq <= 0.0)
    {
        return true;
    }
    return ClusterMath::SquaredDistance(in_slot.dirX, in_slot.dirY, in_slot.dirZ, in_slot.range, in_cluster.dirX, in_cluster.dirY,
                                        in_cluster.dirZ, in_cluster.range) <= in_settings.maxDistanceSq;
}

bool ClusterPlacement::IsJoinable(const ClusterData& in_cluster, uint32_t in_group, bool in_centred)
{
    return in_cluster.used && !in_cluster.dissolving && !in_cluster.excluded && in_cluster.group == in_group &&
           in_cluster.centred == in_centred;
}

uint32_t ClusterPlacement::CreateCluster(uint32_t in_slot)
{
    const ClusterSlot& slot = m_store.slots[in_slot];
    const uint32_t clusterIndex = m_store.AllocateCluster();
    ClusterData& cluster = m_store.clusters[clusterIndex];
    const uint32_t generation = cluster.generation + 1u;
    memset(&cluster, 0, sizeof(ClusterData));
    cluster.dirX = slot.dirX;
    cluster.dirY = slot.dirY;
    cluster.dirZ = slot.dirZ;
    cluster.range = slot.range;
    cluster.logRange = ClusterMath::LogRange(slot.range);
    cluster.reportDirX = slot.dirX;
    cluster.reportDirY = slot.dirY;
    cluster.reportDirZ = slot.dirZ;
    cluster.reportRange = slot.range;
    cluster.head = kNone;
    cluster.tail = kNone;
    cluster.group = slot.group;
    cluster.priority = slot.priority;
    cluster.generation = generation;
    cluster.mergeTarget = kNone;
    cluster.candidate = kNone;
    cluster.representative = slot.inputIndex;
    cluster.used = true;
    cluster.excluded = slot.excluded;
    cluster.centred = slot.centred;
    ++m_store.liveClusters;
    return clusterIndex;
}

void ClusterPlacement::JoinCluster(uint32_t in_slot, uint32_t in_cluster)
{
    ClusterSlot& slot = m_store.slots[in_slot];
    ClusterData& cluster = m_store.clusters[in_cluster];
    m_store.AttachNode(m_store.GetPrimaryNode(in_slot), in_cluster);
    ++cluster.homeCount;
    slot.fading = false;
    slot.fadeStart = 1.f;
    slot.fadeEnd = 1.f;
    slot.leaveFrames = 0;
    if (m_store.positionSmoothing > 0.f)
    {
        slot.presence = kPresenceStart;
    }
    else
    {
        slot.presence = 1.f;
    }
    m_geometry.AddDecisionWeight(cluster, slot);
}

void ClusterPlacement::StartMove(uint32_t in_slot, uint32_t in_cluster, const ClusterEngineSettings& in_settings)
{
    ClusterSlot& slot = m_store.slots[in_slot];
    const uint32_t from = m_store.nodes[m_store.GetPrimaryNode(in_slot)].cluster;
    if (m_store.positionSmoothing > 0.f)
    {
        m_geometry.AddGhost(m_store.clusters[from], slot);
        slot.presence = kPresenceStart;
    }
    m_geometry.RemoveDecisionWeight(m_store.clusters[from], slot);
    m_store.DropHomeInput(from);
    slot.primaryLink ^= 1u;
    m_store.AttachNode(m_store.GetPrimaryNode(in_slot), in_cluster);
    ++m_store.clusters[in_cluster].homeCount;
    m_geometry.AddDecisionWeight(m_store.clusters[in_cluster], slot);
    slot.fading = true;
    slot.fadeStart = 0.f;
    slot.fadeEnd = ClusterMath::MinOf(1.f, in_settings.fadeStep);
    slot.leaveFrames = 0;
}

void ClusterPlacement::RehomeNewInput(uint32_t in_slot, uint32_t in_cluster)
{
    const uint32_t primaryNode = m_store.GetPrimaryNode(in_slot);
    const uint32_t from = m_store.nodes[primaryNode].cluster;
    m_geometry.RemoveDecisionWeight(m_store.clusters[from], m_store.slots[in_slot]);
    m_store.DropHomeInput(from);
    m_store.DetachNode(primaryNode);
    JoinCluster(in_slot, in_cluster);
}

void ClusterPlacement::DetachSlot(uint32_t in_slot)
{
    ClusterSlot& slot = m_store.slots[in_slot];
    const uint32_t primaryNode = m_store.GetPrimaryNode(in_slot);
    const uint32_t home = m_store.nodes[primaryNode].cluster;
    if (home != kNone)
    {
        if (m_store.positionSmoothing > 0.f)
        {
            m_geometry.AddGhost(m_store.clusters[home], slot);
        }
        m_store.DropHomeInput(home);
        m_store.DetachNode(primaryNode);
    }
    if (slot.fading)
    {
        m_store.DetachNode(m_store.GetSourceNode(in_slot));
    }
    slot.fading = false;
    slot.pending = false;
    slot.fadeStart = 1.f;
    slot.fadeEnd = 1.f;
    slot.leaveFrames = 0;
}

void ClusterPlacement::ReleaseSlot(uint32_t in_slot)
{
    DetachSlot(in_slot);
    m_store.keyTable.Remove(m_store.slots[in_slot].key);
    m_store.FreeSlot(in_slot);
}

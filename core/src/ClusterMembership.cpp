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

#include "ClusterMembership.h"

#include "ClusterMath.h"

#include <cmath>
#include <cstring>

using namespace ClusterConstants;

ClusterMembership::ClusterMembership(ClusterStore& in_store, ClusterGeometry& in_geometry)
    : m_store(in_store)
    , m_geometry(in_geometry)
{
}

void ClusterMembership::ProcessLeaves(const ClusterEngineSettings& in_settings)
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

void ClusterMembership::PlacePendingInputs(const ClusterEngineSettings& in_settings)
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

bool ClusterMembership::IsOutsideCluster(const ClusterSlot& in_slot, const ClusterData& in_cluster,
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

bool ClusterMembership::IsBeyondLeaveAngle(const ClusterSlot& in_slot, const ClusterData& in_cluster,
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

uint32_t ClusterMembership::FindFollowDestination(uint32_t in_slot, uint32_t in_from, const ClusterEngineSettings& in_settings)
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

uint32_t ClusterMembership::FindPlacement(uint32_t in_slot, uint32_t in_exclude, const ClusterEngineSettings& in_settings)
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

uint32_t ClusterMembership::ResolveMergeTarget(uint32_t in_cluster) const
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

uint32_t ClusterMembership::FindNearestCluster(uint32_t in_slot, uint32_t in_exclude, const ClusterEngineSettings& in_settings) const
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

bool ClusterMembership::IsWithinMaxDistance(const ClusterSlot& in_slot, const ClusterData& in_cluster,
                                            const ClusterEngineSettings& in_settings)
{
    if (in_settings.maxDistanceSq <= 0.0)
    {
        return true;
    }
    return ClusterMath::SquaredDistance(in_slot.dirX, in_slot.dirY, in_slot.dirZ, in_slot.range, in_cluster.dirX, in_cluster.dirY,
                                        in_cluster.dirZ, in_cluster.range) <= in_settings.maxDistanceSq;
}

bool ClusterMembership::IsJoinable(const ClusterData& in_cluster, uint32_t in_group, bool in_centred)
{
    return in_cluster.used && !in_cluster.dissolving && !in_cluster.excluded && in_cluster.group == in_group &&
           in_cluster.centred == in_centred;
}

uint32_t ClusterMembership::CreateCluster(uint32_t in_slot)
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

void ClusterMembership::JoinCluster(uint32_t in_slot, uint32_t in_cluster)
{
    ClusterSlot& slot = m_store.slots[in_slot];
    ClusterData& cluster = m_store.clusters[in_cluster];
    m_store.AttachNode(m_store.GetPrimaryNode(in_slot), in_cluster);
    ++cluster.homeCount;
    slot.fading = false;
    slot.fadeStart = 1.f;
    slot.fadeEnd = 1.f;
    slot.leaveFrames = 0;
    m_geometry.AddDecisionWeight(cluster, slot);
}

void ClusterMembership::StartMove(uint32_t in_slot, uint32_t in_cluster, const ClusterEngineSettings& in_settings)
{
    ClusterSlot& slot = m_store.slots[in_slot];
    const uint32_t from = m_store.nodes[m_store.GetPrimaryNode(in_slot)].cluster;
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

void ClusterMembership::AdvanceFades(const ClusterEngineSettings& in_settings)
{
    for (uint32_t slotIndex = 0; slotIndex < m_store.slotEnd; ++slotIndex)
    {
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (!slot.active || !slot.fading)
        {
            continue;
        }
        if (slot.fadeEnd >= 1.f)
        {
            m_store.DetachNode(m_store.GetSourceNode(slotIndex));
            slot.fading = false;
            slot.fadeStart = 1.f;
            slot.fadeEnd = 1.f;
            continue;
        }
        slot.fadeStart = slot.fadeEnd;
        slot.fadeEnd = ClusterMath::MinOf(1.f, slot.fadeEnd + in_settings.fadeStep);
    }
}

void ClusterMembership::RehomeNewInput(uint32_t in_slot, uint32_t in_cluster)
{
    const uint32_t primaryNode = m_store.GetPrimaryNode(in_slot);
    const uint32_t from = m_store.nodes[primaryNode].cluster;
    m_geometry.RemoveDecisionWeight(m_store.clusters[from], m_store.slots[in_slot]);
    m_store.DropHomeInput(from);
    m_store.DetachNode(primaryNode);
    JoinCluster(in_slot, in_cluster);
}

void ClusterMembership::DetachSlot(uint32_t in_slot)
{
    ClusterSlot& slot = m_store.slots[in_slot];
    const uint32_t primaryNode = m_store.GetPrimaryNode(in_slot);
    const uint32_t home = m_store.nodes[primaryNode].cluster;
    if (home != kNone)
    {
        m_geometry.AddDeparted(m_store.clusters[home], slot, slot.fadeEnd);
        m_store.DropHomeInput(home);
        m_store.DetachNode(primaryNode);
    }
    if (slot.fading)
    {
        const uint32_t sourceNode = m_store.GetSourceNode(in_slot);
        m_geometry.AddDeparted(m_store.clusters[m_store.nodes[sourceNode].cluster], slot, 1.f - slot.fadeEnd);
        m_store.DetachNode(sourceNode);
    }
    slot.fading = false;
    slot.pending = false;
    slot.fadeStart = 1.f;
    slot.fadeEnd = 1.f;
    slot.leaveFrames = 0;
}

void ClusterMembership::ReleaseSlot(uint32_t in_slot)
{
    DetachSlot(in_slot);
    m_store.keyTable.Remove(m_store.slots[in_slot].key);
    m_store.FreeSlot(in_slot);
}

void ClusterMembership::MergeNearbyClusters(const ClusterEngineSettings& in_settings)
{
    const ClusterMergeScratch& scratch = m_store.scratch;
    const uint32_t count = GatherMergeableClusters();
    FindNearestPartners(count, in_settings);

    for (uint32_t index = 0; index < count; ++index)
    {
        ClusterData& cluster = m_store.clusters[scratch.ids[index]];
        if (cluster.busy)
        {
            continue;
        }
        uint32_t partner = scratch.partner[index];
        if (partner != kNone && m_store.clusters[scratch.ids[partner]].busy)
        {
            partner = FindMergePartner(index, count, in_settings);
        }
        if (partner == kNone)
        {
            ClearCandidate(cluster);
            continue;
        }
        TrackPartner(index, partner, in_settings);
    }
}

uint32_t ClusterMembership::GatherMergeableClusters()
{
    ClusterMergeScratch& scratch = m_store.scratch;
    uint32_t count = 0;
    for (uint32_t clusterIndex = 0; clusterIndex < m_store.clusterEnd; ++clusterIndex)
    {
        ClusterData& cluster = m_store.clusters[clusterIndex];
        if (!cluster.used)
        {
            continue;
        }
        cluster.busy = false;
        if (cluster.dissolving || cluster.excluded)
        {
            ClearCandidate(cluster);
            continue;
        }
        if (cluster.changed)
        {
            m_geometry.RefreshHomeRadius(cluster);
        }
        scratch.ids[count] = clusterIndex;
        scratch.dirX[count] = cluster.dirX;
        scratch.dirY[count] = cluster.dirY;
        scratch.dirZ[count] = cluster.dirZ;
        scratch.logRange[count] = cluster.logRange;
        scratch.mergeClass[count] = MergeClass(cluster.group, cluster.centred);
        ++count;
    }
    return count;
}

void ClusterMembership::FindNearestPartners(uint32_t in_count, const ClusterEngineSettings& in_settings)
{
    ClusterMergeScratch& scratch = m_store.scratch;
    for (uint32_t index = 0; index < in_count; ++index)
    {
        scratch.partner[index] = kNone;
        scratch.distance[index] = kAnyDistance;
        scratch.order[index] = index;
    }
    ClusterMath::HeapSort(scratch.order, in_count, ClusterValueOrder(scratch.dirZ));

    const float band = static_cast<float>(2.0 * std::sin(0.5 * in_settings.joinAngle * kRadiansPerDegree)) + kBandSlack;
    for (uint32_t low = 0; low < in_count; ++low)
    {
        const uint32_t first = scratch.order[low];
        for (uint32_t high = low + 1u; high < in_count; ++high)
        {
            const uint32_t second = scratch.order[high];
            if (scratch.dirZ[second] - scratch.dirZ[first] > band)
            {
                break;
            }
            double distance = 0.0;
            if (!CanMergePair(first, second, in_settings, distance))
            {
                continue;
            }
            KeepCloser(first, second, distance);
            KeepCloser(second, first, distance);
        }
    }
}

void ClusterMembership::KeepCloser(uint32_t in_index, uint32_t in_other, double in_distance)
{
    ClusterMergeScratch& scratch = m_store.scratch;
    if (in_distance < scratch.distance[in_index] ||
        (in_distance == scratch.distance[in_index] && in_other < scratch.partner[in_index]))
    {
        scratch.distance[in_index] = in_distance;
        scratch.partner[in_index] = in_other;
    }
}

void ClusterMembership::TrackPartner(uint32_t in_index, uint32_t in_partner, const ClusterEngineSettings& in_settings)
{
    const uint32_t clusterId = m_store.scratch.ids[in_index];
    const uint32_t partnerId = m_store.scratch.ids[in_partner];
    ClusterData& cluster = m_store.clusters[clusterId];
    const uint32_t partnerGeneration = m_store.clusters[partnerId].generation;
    if (cluster.candidate == partnerId && cluster.candidateGeneration == partnerGeneration)
    {
        if (cluster.candidateFrames < kNone)
        {
            ++cluster.candidateFrames;
        }
    }
    else
    {
        cluster.candidate = partnerId;
        cluster.candidateGeneration = partnerGeneration;
        cluster.candidateFrames = 1;
    }
    if (cluster.candidateFrames >= in_settings.dwellFrames)
    {
        MergePair(clusterId, partnerId, in_settings);
    }
}

bool ClusterMembership::CanMergePair(uint32_t in_first, uint32_t in_second, const ClusterEngineSettings& in_settings,
                                     double& out_distance) const
{
    const ClusterMergeScratch& scratch = m_store.scratch;
    if (scratch.mergeClass[in_first] != scratch.mergeClass[in_second])
    {
        return false;
    }
    const double dot = scratch.dirX[in_first] * scratch.dirX[in_second] + scratch.dirY[in_first] * scratch.dirY[in_second] +
                       scratch.dirZ[in_first] * scratch.dirZ[in_second];
    if (dot <= in_settings.cosJoin)
    {
        return false;
    }
    const double distance =
        ClusterMath::AngleFromDot(dot) +
        in_settings.distanceScale * std::fabs(static_cast<double>(scratch.logRange[in_first]) - scratch.logRange[in_second]);
    if (distance >= in_settings.joinAngle)
    {
        return false;
    }
    const ClusterData& first = m_store.clusters[scratch.ids[in_first]];
    const ClusterData& second = m_store.clusters[scratch.ids[in_second]];
    if (PredictMergedRadius(first, second) > in_settings.joinAngle)
    {
        return false;
    }
    if (in_settings.maxDistanceSq > 0.0 &&
        (ClusterMath::SquaredDistance(first.dirX, first.dirY, first.dirZ, first.range, second.dirX, second.dirY, second.dirZ,
                                      second.range) > in_settings.maxDistanceSq ||
         PredictMergedMetres(first, second) > in_settings.maxDistance))
    {
        return false;
    }
    out_distance = distance;
    return true;
}

uint32_t ClusterMembership::FindMergePartner(uint32_t in_index, uint32_t in_count, const ClusterEngineSettings& in_settings) const
{
    uint32_t best = kNone;
    double bestDistance = kAnyDistance;
    for (uint32_t other = 0; other < in_count; ++other)
    {
        if (other == in_index || m_store.clusters[m_store.scratch.ids[other]].busy)
        {
            continue;
        }
        double distance = 0.0;
        if (CanMergePair(in_index, other, in_settings, distance) && distance < bestDistance)
        {
            bestDistance = distance;
            best = other;
        }
    }
    return best;
}

double ClusterMembership::PredictMergedRadius(const ClusterData& in_first, const ClusterData& in_second)
{
    const double sumX = in_first.sumX + in_second.sumX;
    const double sumY = in_first.sumY + in_second.sumY;
    const double sumZ = in_first.sumZ + in_second.sumZ;
    const double length = std::sqrt(sumX * sumX + sumY * sumY + sumZ * sumZ);
    if (!(length > kCancelRatio * (in_first.sumWeight + in_second.sumWeight)))
    {
        return 180.0;
    }
    const double mergedX = sumX / length;
    const double mergedY = sumY / length;
    const double mergedZ = sumZ / length;
    const double firstShift =
        ClusterMath::AngleFromDot(mergedX * in_first.dirX + mergedY * in_first.dirY + mergedZ * in_first.dirZ);
    const double secondShift =
        ClusterMath::AngleFromDot(mergedX * in_second.dirX + mergedY * in_second.dirY + mergedZ * in_second.dirZ);
    return ClusterMath::MaxOf(firstShift + in_first.homeRadius, secondShift + in_second.homeRadius);
}

double ClusterMembership::PredictMergedMetres(const ClusterData& in_first, const ClusterData& in_second)
{
    const double sumX = in_first.sumX + in_second.sumX;
    const double sumY = in_first.sumY + in_second.sumY;
    const double sumZ = in_first.sumZ + in_second.sumZ;
    const double sumWeight = in_first.sumWeight + in_second.sumWeight;
    const double length = std::sqrt(sumX * sumX + sumY * sumY + sumZ * sumZ);
    if (!(sumWeight > 0.0) || !(length > kCancelRatio * sumWeight))
    {
        return kAnyDistance;
    }
    const double range = ClusterMath::MaxOf((in_first.sumRange + in_second.sumRange) / sumWeight, 0.0);
    const float mergedX = static_cast<float>(sumX / length);
    const float mergedY = static_cast<float>(sumY / length);
    const float mergedZ = static_cast<float>(sumZ / length);
    const double firstShift = std::sqrt(ClusterMath::SquaredDistance(mergedX, mergedY, mergedZ, range, in_first.dirX,
                                                                     in_first.dirY, in_first.dirZ, in_first.range));
    const double secondShift = std::sqrt(ClusterMath::SquaredDistance(mergedX, mergedY, mergedZ, range, in_second.dirX,
                                                                      in_second.dirY, in_second.dirZ, in_second.range));
    return ClusterMath::MaxOf(firstShift + in_first.homeMetres, secondShift + in_second.homeMetres);
}

void ClusterMembership::MergePair(uint32_t in_first, uint32_t in_second, const ClusterEngineSettings& in_settings)
{
    ClusterData& first = m_store.clusters[in_first];
    ClusterData& second = m_store.clusters[in_second];
    const bool firstIsLighter =
        first.sumWeight < second.sumWeight || (first.sumWeight == second.sumWeight && in_first > in_second);
    if (firstIsLighter)
    {
        MergeInto(in_first, in_second, in_settings);
    }
    else
    {
        MergeInto(in_second, in_first, in_settings);
    }
    first.busy = true;
    second.busy = true;
    ClearCandidate(first);
    ClearCandidate(second);
}

void ClusterMembership::MergeInto(uint32_t in_source, uint32_t in_target, const ClusterEngineSettings& in_settings)
{
    ClusterData& source = m_store.clusters[in_source];
    source.dissolving = true;
    source.mergeTarget = in_target;
    source.mergeTargetGeneration = m_store.clusters[in_target].generation;
    uint32_t node = source.head;
    while (node != kNone)
    {
        const uint32_t next = m_store.nodes[node].next;
        const uint32_t slotIndex = ClusterStore::SlotOfNode(node);
        const ClusterSlot& slot = m_store.slots[slotIndex];
        if (m_store.IsPrimaryNode(node) && !slot.fading)
        {
            if (slot.placedFrame == m_store.frame)
            {
                RehomeNewInput(slotIndex, in_target);
            }
            else
            {
                StartMove(slotIndex, in_target, in_settings);
            }
        }
        node = next;
    }
}

uint64_t ClusterMembership::MergeClass(uint32_t in_group, bool in_centred)
{
    uint64_t mergeClass = static_cast<uint64_t>(in_group);
    if (in_centred)
    {
        mergeClass |= kCentredClassBit;
    }
    return mergeClass;
}

void ClusterMembership::ClearCandidate(ClusterData& io_cluster)
{
    io_cluster.candidate = kNone;
    io_cluster.candidateFrames = 0;
}

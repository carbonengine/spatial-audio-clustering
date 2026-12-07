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

#include "ClusterMerger.h"

#include "ClusterConstants.h"
#include "ClusterMath.h"
#include "ClusterSort.h"

#include <cmath>

using namespace ClusterConstants;

ClusterMerger::ClusterMerger(ClusterStore& in_store, ClusterGeometry& in_geometry, ClusterPlacement& in_placement)
    : m_store(in_store)
    , m_geometry(in_geometry)
    , m_placement(in_placement)
{
}

void ClusterMerger::MergeNearbyClusters(const ClusterEngineSettings& in_settings)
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

uint32_t ClusterMerger::GatherMergeableClusters()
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

void ClusterMerger::FindNearestPartners(uint32_t in_count, const ClusterEngineSettings& in_settings)
{
    ClusterMergeScratch& scratch = m_store.scratch;
    for (uint32_t index = 0; index < in_count; ++index)
    {
        scratch.partner[index] = kNone;
        scratch.distance[index] = kAnyDistance;
        scratch.order[index] = index;
    }
    ClusterSort::HeapSort(scratch.order, in_count, ClusterValueOrder(scratch.dirZ));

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

void ClusterMerger::KeepCloser(uint32_t in_index, uint32_t in_other, double in_distance)
{
    ClusterMergeScratch& scratch = m_store.scratch;
    if (in_distance < scratch.distance[in_index] ||
        (in_distance == scratch.distance[in_index] && in_other < scratch.partner[in_index]))
    {
        scratch.distance[in_index] = in_distance;
        scratch.partner[in_index] = in_other;
    }
}

void ClusterMerger::TrackPartner(uint32_t in_index, uint32_t in_partner, const ClusterEngineSettings& in_settings)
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

bool ClusterMerger::CanMergePair(uint32_t in_first, uint32_t in_second, const ClusterEngineSettings& in_settings,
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

uint32_t ClusterMerger::FindMergePartner(uint32_t in_index, uint32_t in_count, const ClusterEngineSettings& in_settings) const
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

double ClusterMerger::PredictMergedRadius(const ClusterData& in_first, const ClusterData& in_second)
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

double ClusterMerger::PredictMergedMetres(const ClusterData& in_first, const ClusterData& in_second)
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

void ClusterMerger::MergePair(uint32_t in_first, uint32_t in_second, const ClusterEngineSettings& in_settings)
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

void ClusterMerger::MergeInto(uint32_t in_source, uint32_t in_target, const ClusterEngineSettings& in_settings)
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
                m_placement.RehomeNewInput(slotIndex, in_target);
            }
            else
            {
                m_placement.StartMove(slotIndex, in_target, in_settings);
            }
        }
        node = next;
    }
}

uint64_t ClusterMerger::MergeClass(uint32_t in_group, bool in_centred)
{
    uint64_t mergeClass = static_cast<uint64_t>(in_group);
    if (in_centred)
    {
        mergeClass |= kCentredClassBit;
    }
    return mergeClass;
}

void ClusterMerger::ClearCandidate(ClusterData& io_cluster)
{
    io_cluster.candidate = kNone;
    io_cluster.candidateFrames = 0;
}

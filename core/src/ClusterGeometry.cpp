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
    double startX = 0.0;
    double startY = 0.0;
    double startZ = 0.0;
    double startRange = 0.0;
    double startWeight = 0.0;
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

        if (smoothing && counts)
        {
            double startShare = static_cast<double>(gainStart);
            if (primary && slot.placedFrame == m_store.frame)
            {
                startShare = 0.0;
            }
            startX += startShare * slot.dirX;
            startY += startShare * slot.dirY;
            startZ += startShare * slot.dirZ;
            startRange += startShare * slot.range;
            startWeight += startShare;
        }
    }

    cluster.sumX = sumX;
    cluster.sumY = sumY;
    cluster.sumZ = sumZ;
    cluster.sumRange = sumRange;
    cluster.sumWeight = sumWeight;
    cluster.startX = startX;
    cluster.startY = startY;
    cluster.startZ = startZ;
    cluster.startRange = startRange;
    cluster.startWeight = startWeight;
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
}

void ClusterGeometry::SettleReportedPosition(ClusterData& io_cluster, const ClusterEngineSettings& in_settings) const
{
    if (!(in_settings.positionSmoothing > 0.f))
    {
        ClearOffset(io_cluster);
        io_cluster.reportDirX = io_cluster.dirX;
        io_cluster.reportDirY = io_cluster.dirY;
        io_cluster.reportDirZ = io_cluster.dirZ;
        io_cluster.reportRange = io_cluster.range;
        io_cluster.reportRadius = io_cluster.radius;
        return;
    }

    StepOffset(io_cluster.offsetX, io_cluster.offsetSpeedX, in_settings);
    StepOffset(io_cluster.offsetY, io_cluster.offsetSpeedY, in_settings);
    StepOffset(io_cluster.offsetZ, io_cluster.offsetSpeedZ, in_settings);
    StepOffset(io_cluster.offsetRange, io_cluster.offsetSpeedRange, in_settings);
    AddMembershipJump(io_cluster);
    SnapSmallOffset(io_cluster);

    const double x = io_cluster.dirX + io_cluster.offsetX;
    const double y = io_cluster.dirY + io_cluster.offsetY;
    const double z = io_cluster.dirZ + io_cluster.offsetZ;
    const double length = std::sqrt(x * x + y * y + z * z);
    if (length > kCancelRatio)
    {
        io_cluster.reportDirX = static_cast<float>(x / length);
        io_cluster.reportDirY = static_cast<float>(y / length);
        io_cluster.reportDirZ = static_cast<float>(z / length);
    }
    else
    {
        io_cluster.reportDirX = io_cluster.dirX;
        io_cluster.reportDirY = io_cluster.dirY;
        io_cluster.reportDirZ = io_cluster.dirZ;
    }
    const double range = ClusterMath::MaxOf(io_cluster.range + io_cluster.offsetRange, 0.0);
    io_cluster.reportRange = static_cast<float>(ClusterMath::MinOf(range, static_cast<double>(FLT_MAX)));

    const float radius = MeasureReportedRadius(io_cluster);
    if (io_cluster.reported)
    {
        io_cluster.reportRadius += (radius - io_cluster.reportRadius) * (1.f - in_settings.positionSmoothing);
    }
    else
    {
        io_cluster.reportRadius = radius;
    }
}

void ClusterGeometry::StepOffset(double& io_offset, double& io_speed, const ClusterEngineSettings& in_settings)
{
    const double pull = io_speed + in_settings.offsetStiffness * io_offset;
    io_offset = (io_offset + pull) * in_settings.offsetDecay;
    io_speed = (io_speed - in_settings.offsetStiffness * pull) * in_settings.offsetDecay;
}

void ClusterGeometry::AddMembershipJump(ClusterData& io_cluster)
{
    const double startX = io_cluster.startX + io_cluster.leftX;
    const double startY = io_cluster.startY + io_cluster.leftY;
    const double startZ = io_cluster.startZ + io_cluster.leftZ;
    const double startRange = io_cluster.startRange + io_cluster.leftRange;
    const double startWeight = io_cluster.startWeight + io_cluster.leftWeight;
    io_cluster.leftX = 0.0;
    io_cluster.leftY = 0.0;
    io_cluster.leftZ = 0.0;
    io_cluster.leftRange = 0.0;
    io_cluster.leftWeight = 0.0;
    if (!(startWeight > 0.0) || !(io_cluster.sumWeight > 0.0))
    {
        return;
    }

    const double startLength = std::sqrt(startX * startX + startY * startY + startZ * startZ);
    const double endLength = std::sqrt(io_cluster.sumX * io_cluster.sumX + io_cluster.sumY * io_cluster.sumY +
                                        io_cluster.sumZ * io_cluster.sumZ);
    if (startLength > kCancelRatio * startWeight && endLength > kCancelRatio * io_cluster.sumWeight)
    {
        io_cluster.offsetX += startX / startLength - io_cluster.sumX / endLength;
        io_cluster.offsetY += startY / startLength - io_cluster.sumY / endLength;
        io_cluster.offsetZ += startZ / startLength - io_cluster.sumZ / endLength;
    }
    io_cluster.offsetRange += startRange / startWeight - io_cluster.sumRange / io_cluster.sumWeight;
}

void ClusterGeometry::SnapSmallOffset(ClusterData& io_cluster)
{
    const double direction = io_cluster.offsetX * io_cluster.offsetX + io_cluster.offsetY * io_cluster.offsetY +
                             io_cluster.offsetZ * io_cluster.offsetZ + io_cluster.offsetSpeedX * io_cluster.offsetSpeedX +
                             io_cluster.offsetSpeedY * io_cluster.offsetSpeedY + io_cluster.offsetSpeedZ * io_cluster.offsetSpeedZ;
    if (direction < kOffsetFloor)
    {
        io_cluster.offsetX = 0.0;
        io_cluster.offsetY = 0.0;
        io_cluster.offsetZ = 0.0;
        io_cluster.offsetSpeedX = 0.0;
        io_cluster.offsetSpeedY = 0.0;
        io_cluster.offsetSpeedZ = 0.0;
    }
    const double range = io_cluster.offsetRange * io_cluster.offsetRange + io_cluster.offsetSpeedRange * io_cluster.offsetSpeedRange;
    if (range < kOffsetFloor * io_cluster.range * io_cluster.range)
    {
        io_cluster.offsetRange = 0.0;
        io_cluster.offsetSpeedRange = 0.0;
    }
}

void ClusterGeometry::ClearOffset(ClusterData& io_cluster)
{
    io_cluster.offsetX = 0.0;
    io_cluster.offsetY = 0.0;
    io_cluster.offsetZ = 0.0;
    io_cluster.offsetRange = 0.0;
    io_cluster.offsetSpeedX = 0.0;
    io_cluster.offsetSpeedY = 0.0;
    io_cluster.offsetSpeedZ = 0.0;
    io_cluster.offsetSpeedRange = 0.0;
    io_cluster.leftX = 0.0;
    io_cluster.leftY = 0.0;
    io_cluster.leftZ = 0.0;
    io_cluster.leftRange = 0.0;
    io_cluster.leftWeight = 0.0;
}

float ClusterGeometry::MeasureReportedRadius(const ClusterData& in_cluster) const
{
    float minDot = 1.f;
    for (uint32_t node = in_cluster.head; node != kNone; node = m_store.nodes[node].next)
    {
        const ClusterSlot& slot = m_store.slots[ClusterStore::SlotOfNode(node)];
        if (HasDirection(slot))
        {
            minDot = ClusterMath::MinOf(minDot, slot.dirX * in_cluster.reportDirX + slot.dirY * in_cluster.reportDirY +
                                                    slot.dirZ * in_cluster.reportDirZ);
        }
    }
    return static_cast<float>(ClusterMath::AngleFromDot(minDot));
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

void ClusterGeometry::AddDeparted(ClusterData& io_cluster, const ClusterSlot& in_slot, float in_gain) const
{
    if (!(m_store.positionSmoothing > 0.f) || !CountsTowardPosition(in_slot, io_cluster))
    {
        return;
    }
    const double gain = static_cast<double>(in_gain);
    io_cluster.leftX += gain * in_slot.dirX;
    io_cluster.leftY += gain * in_slot.dirY;
    io_cluster.leftZ += gain * in_slot.dirZ;
    io_cluster.leftRange += gain * in_slot.range;
    io_cluster.leftWeight += gain;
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

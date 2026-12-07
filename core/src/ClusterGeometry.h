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

#include "ClusterEngineSettings.h"
#include "ClusterStore.h"

/// Computes the position and radius of each cluster.
///
/// The decision position is the average of a cluster's inputs and decides who joins, leaves and merges.
/// The reported position is the decision position plus an offset. When inputs join, leave or fade, the
/// offset absorbs the jump and then settles to zero like a critically damped spring. Inputs that only
/// move add no offset, so a moving cluster has no lag. With smoothing off there is no offset.
class ClusterGeometry
{
public:
    explicit ClusterGeometry(ClusterStore& in_store);
    void RefreshClusters();

    /// The radius covers every contributing input that has a direction.
    void RefreshCluster(uint32_t in_cluster);

    /// Largest angle and distance between a home input and the cluster.
    void RefreshHomeRadius(ClusterData& io_cluster) const;

    void AddDecisionWeight(ClusterData& io_cluster, ClusterSlot& io_slot) const;

    /// Removes exactly the share AddDecisionWeight added, since whether an input counts can change in between.
    void RemoveDecisionWeight(ClusterData& io_cluster, ClusterSlot& io_slot) const;

    /// Records an input that ended in this update, so the offset can absorb the jump it causes.
    void AddDeparted(ClusterData& io_cluster, const ClusterSlot& in_slot, float in_gain) const;

    /// Call once per update, after the last RefreshCluster.
    void SettleReportedPosition(ClusterData& io_cluster, const ClusterEngineSettings& in_settings) const;

    /// True for a finite position away from the listener.
    static bool HasDirection(const ClusterSlot& in_slot);

    /// A lone home input always counts. Otherwise an input without a direction does not pull a cluster that has one.
    static bool CountsTowardPosition(const ClusterSlot& in_slot, const ClusterData& in_cluster);

private:
    static void ApplyShare(ClusterData& io_cluster, const ClusterSlot& in_slot, double in_share);
    static void ApplySums(ClusterData& io_cluster);

    /// One frame of the critically damped spring.
    static void StepOffset(double& io_offset, double& io_speed, const ClusterEngineSettings& in_settings);

    /// Adds to the offset: the position with start-of-frame gains minus the position with end-of-frame gains.
    static void AddMembershipJump(ClusterData& io_cluster);

    static void SnapSmallOffset(ClusterData& io_cluster);
    static void ClearOffset(ClusterData& io_cluster);
    float MeasureReportedRadius(const ClusterData& in_cluster) const;

    ClusterStore& m_store;
};

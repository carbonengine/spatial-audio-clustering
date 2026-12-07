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

/// Computes where each cluster is: its direction, range and radius from the inputs it holds.
///
/// A cluster has two positions. The decision position is the average of its inputs and decides which
/// inputs join, leave and merge. The reported position is the one the caller hears. With smoothing off
/// they are the same. With smoothing on, the reported position is the decision position plus an offset:
/// whenever inputs join, leave or fade, the decision position jumps, and the offset takes up exactly
/// that jump, so the reported position stays where it was. The offset then settles to zero like a
/// critically damped spring, without a sudden start. Inputs that only move add no offset, so a moving
/// cluster is reported without lag.
class ClusterGeometry
{
public:
    explicit ClusterGeometry(ClusterStore& in_store);

    /// Recomputes position, radius, priority and exclusion state of every cluster.
    void RefreshClusters();

    /// Recomputes one cluster from the gains of its contributions. The radius covers every contributing
    /// input with a direction, including ones that do not pull the position.
    void RefreshCluster(uint32_t in_cluster);

    /// Sets the largest angle and distance between a home input of a cluster and its current position.
    void RefreshHomeRadius(ClusterData& io_cluster) const;

    /// Adds the full weight of an input to the decision position of a cluster.
    void AddDecisionWeight(ClusterData& io_cluster, ClusterSlot& io_slot) const;

    /// Removes exactly the share that AddDecisionWeight added for an input, since whether an input
    /// counts can change in between.
    void RemoveDecisionWeight(ClusterData& io_cluster, ClusterSlot& io_slot) const;

    /// Remembers an input that ends in this update with the gain it last had in a cluster, so that the
    /// jump it causes in the decision position can be taken up by the offset.
    void AddDeparted(ClusterData& io_cluster, const ClusterSlot& in_slot, float in_gain) const;

    /// Advances the reported position and radius of a cluster by one frame. Call once per update, after
    /// the last RefreshCluster. The reported radius follows the measured one over the smoothing time.
    void SettleReportedPosition(ClusterData& io_cluster, const ClusterEngineSettings& in_settings) const;

    /// Returns true if an input has a usable direction: a finite position away from the listener.
    static bool HasDirection(const ClusterSlot& in_slot);

    /// Returns true if an input pulls the position of a cluster it contributes to. A lone home input
    /// always does; otherwise inputs without a usable direction do not pull a cluster that has one.
    static bool CountsTowardPosition(const ClusterSlot& in_slot, const ClusterData& in_cluster);

private:
    /// Adds a signed share of an input to the decision sums of a cluster and updates its position.
    static void ApplyShare(ClusterData& io_cluster, const ClusterSlot& in_slot, double in_share);

    /// Sets direction and range of a cluster from its decision sums.
    static void ApplySums(ClusterData& io_cluster);

    /// Advances one component of the offset and its speed by one frame of the critically damped spring.
    static void StepOffset(double& io_offset, double& io_speed, const ClusterEngineSettings& in_settings);

    /// Adds to the offset the jump of the decision position that this update's changes of gain caused:
    /// the position with the gains from the start of the frame minus the position with the gains at its end.
    static void AddMembershipJump(ClusterData& io_cluster);

    /// Sets an offset that has all but settled to exactly zero.
    static void SnapSmallOffset(ClusterData& io_cluster);

    /// Forgets the offset and the inputs that ended.
    static void ClearOffset(ClusterData& io_cluster);

    /// Returns the largest angle in degrees between a contributing input and the reported direction.
    float MeasureReportedRadius(const ClusterData& in_cluster) const;

    ClusterStore& m_store; ///< Engine state.
};

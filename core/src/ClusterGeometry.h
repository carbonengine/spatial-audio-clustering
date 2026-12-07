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

#pragma once

#include "ClusterStore.h"

/// Computes where each cluster is: its direction, range and radius from the inputs it holds.
///
/// A cluster has two positions. The decision position is the plain average of its inputs and decides
/// which inputs join, leave and merge. The reported position is the one the caller hears; with
/// smoothing on, an input's pull on it fades in after the input joins, and the pull of an input that
/// left stays behind as a "ghost" that fades out.
class ClusterGeometry
{
public:
    explicit ClusterGeometry(ClusterStore& in_store);

    /// Recomputes position, radius, priority and exclusion state of every cluster.
    void RefreshClusters();

    /// Recomputes one cluster from the gains of its contributions. The radius covers every contributing
    /// input with a direction, including ones that do not pull the position. With no pull at all the
    /// reported position keeps its last value.
    void RefreshCluster(uint32_t in_cluster);

    /// Sets the largest angle and distance between a home input of a cluster and its current position.
    void RefreshHomeRadius(ClusterData& io_cluster) const;

    /// Adds the full weight of an input to the decision position of a cluster.
    void AddDecisionWeight(ClusterData& io_cluster, ClusterSlot& io_slot) const;

    /// Removes exactly the share that AddDecisionWeight added for an input, since whether an input
    /// counts can change in between.
    void RemoveDecisionWeight(ClusterData& io_cluster, ClusterSlot& io_slot) const;

    /// Adds an input's pull on the reported position of a cluster it leaves to the cluster's ghost sums.
    void AddGhost(ClusterData& io_cluster, const ClusterSlot& in_slot) const;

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

    /// Sets the reported direction, range and radius of a cluster from the given pull sums and its ghosts.
    void UpdateReportedPosition(ClusterData& io_cluster, double in_sumX, double in_sumY, double in_sumZ,
                                double in_sumRange, double in_sumWeight) const;

    ClusterStore& m_store; ///< Engine state.
};

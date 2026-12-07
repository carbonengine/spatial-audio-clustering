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

#include "ClusterGeometry.h"
#include "ClusterEngineSettings.h"
#include "ClusterStore.h"

/// Puts inputs into clusters and moves them between clusters. Every change of membership goes
/// through this class.
///
/// Each update it moves the inputs that drifted out of their cluster and places new inputs into the
/// nearest cluster, or into a new one. An input has a home cluster; while it moves, it also stays
/// linked to the cluster it fades out of.
class ClusterPlacement
{
public:
    ClusterPlacement(ClusterStore& in_store, ClusterGeometry& in_geometry);

    /// Moves home inputs that changed group, stayed outside their cluster for the dwell time, or belong
    /// to a dissolving cluster.
    void ProcessLeaves(const ClusterEngineSettings& in_settings);

    /// Places every new input into a cluster.
    void PlacePendingInputs(const ClusterEngineSettings& in_settings);

    /// Creates an empty cluster with the position, group and centred flag of an input.
    uint32_t CreateCluster(uint32_t in_slot);

    /// Adds a placed input to a cluster at full gain.
    void JoinCluster(uint32_t in_slot, uint32_t in_cluster);

    /// Starts a crossfade of a home input from its cluster into another cluster. With smoothing, its
    /// pull fades out of the old cluster as a ghost and fades into the new one from the start.
    void StartMove(uint32_t in_slot, uint32_t in_cluster, const ClusterEngineSettings& in_settings);

    /// Moves an input placed in this update into another cluster at full gain, without a fade.
    void RehomeNewInput(uint32_t in_slot, uint32_t in_cluster);

    /// Removes an input from its clusters without a fade. The cluster it fades out of, if any, already
    /// holds it as a ghost since the move started.
    void DetachSlot(uint32_t in_slot);

    /// Removes an input from its clusters and frees its slot.
    void ReleaseSlot(uint32_t in_slot);

private:
    /// Returns true if a home input is far enough from its cluster, or no longer matches it, to start leaving.
    bool IsOutsideCluster(const ClusterSlot& in_slot, const ClusterData& in_cluster, const ClusterEngineSettings& in_settings) const;

    /// Returns true if an input is beyond the leave angle of a cluster once the difference in distance is counted.
    bool IsBeyondLeaveAngle(const ClusterSlot& in_slot, const ClusterData& in_cluster, const ClusterEngineSettings& in_settings) const;

    /// Returns the destination for a home input of a dissolving cluster.
    uint32_t FindFollowDestination(uint32_t in_slot, uint32_t in_from, const ClusterEngineSettings& in_settings);

    /// Returns the cluster for an input that must be placed, creating one if no cluster is close enough.
    uint32_t FindPlacement(uint32_t in_slot, uint32_t in_exclude, const ClusterEngineSettings& in_settings);

    /// Follows the merge targets of a dissolving cluster to a live cluster, or returns kNone.
    uint32_t ResolveMergeTarget(uint32_t in_cluster) const;

    /// Returns the nearest joinable cluster within the join angle and, when maxDistance is above 0,
    /// within maxDistance, or kNone. A cluster beyond maxDistance never tightens the search.
    uint32_t FindNearestCluster(uint32_t in_slot, uint32_t in_exclude, const ClusterEngineSettings& in_settings) const;

    /// Returns true if a cluster is within maxDistance of an input, or no limit is set.
    static bool IsWithinMaxDistance(const ClusterSlot& in_slot, const ClusterData& in_cluster, const ClusterEngineSettings& in_settings);

    /// Returns true if an input of the given group and centred flag may join the cluster.
    static bool IsJoinable(const ClusterData& in_cluster, uint32_t in_group, bool in_centred);

    ClusterStore& m_store;           ///< Engine state.
    ClusterGeometry& m_geometry;     ///< Cluster positions.
};

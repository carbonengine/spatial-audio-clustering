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

#include "ClusterGeometry.h"
#include "ClusterEngineSettings.h"
#include "ClusterStore.h"

/// Decides which cluster each input is in and makes every change of membership.
/// An input has a home cluster. While it moves, it also stays linked to the cluster it fades out of.
class ClusterPlacement
{
public:
    ClusterPlacement(ClusterStore& in_store, ClusterGeometry& in_geometry);

    /// Moves inputs that changed group, stayed outside their cluster for the dwell time, or whose cluster dissolves.
    void ProcessLeaves(const ClusterEngineSettings& in_settings);

    void PlacePendingInputs(const ClusterEngineSettings& in_settings);
    uint32_t CreateCluster(uint32_t in_slot);
    void JoinCluster(uint32_t in_slot, uint32_t in_cluster);

    /// Crossfades a home input into another cluster.
    void StartMove(uint32_t in_slot, uint32_t in_cluster, const ClusterEngineSettings& in_settings);

    /// Moves an input placed in this update at full gain, without a fade.
    void RehomeNewInput(uint32_t in_slot, uint32_t in_cluster);

    /// Removes an input from its clusters without a fade.
    void DetachSlot(uint32_t in_slot);

    void ReleaseSlot(uint32_t in_slot);

private:
    /// True if a home input should start leaving.
    bool IsOutsideCluster(const ClusterSlot& in_slot, const ClusterData& in_cluster, const ClusterEngineSettings& in_settings) const;

    bool IsBeyondLeaveAngle(const ClusterSlot& in_slot, const ClusterData& in_cluster, const ClusterEngineSettings& in_settings) const;

    /// Where a home input of a dissolving cluster goes.
    uint32_t FindFollowDestination(uint32_t in_slot, uint32_t in_from, const ClusterEngineSettings& in_settings);

    /// The nearest cluster, or a new one if none is close enough.
    uint32_t FindPlacement(uint32_t in_slot, uint32_t in_exclude, const ClusterEngineSettings& in_settings);

    /// Follows merge targets to a live cluster, or returns kNone.
    uint32_t ResolveMergeTarget(uint32_t in_cluster) const;

    /// Nearest joinable cluster within the join angle and maxDistance, or kNone.
    uint32_t FindNearestCluster(uint32_t in_slot, uint32_t in_exclude, const ClusterEngineSettings& in_settings) const;

    static bool IsWithinMaxDistance(const ClusterSlot& in_slot, const ClusterData& in_cluster, const ClusterEngineSettings& in_settings);
    static bool IsJoinable(const ClusterData& in_cluster, uint32_t in_group, bool in_centred);

    ClusterStore& m_store;
    ClusterGeometry& m_geometry;
};

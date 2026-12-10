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

#include <cstddef>
#include <cstdint>

struct ClusterVec3
{
    float x;
    float y;
    float z;
};

/// Settings for one update. The constructor sets the defaults.
struct ClusterParams
{
    ClusterParams();

    float joinAngle;               ///< Degrees within which an input may join a cluster. Default 15.
    float leaveRatio;              ///< Leave angle as a multiple of the join angle. Default 1.5.
    uint32_t dwellFrames;          ///< Frames a change must last before an input leaves or two clusters merge. Default 10.
    uint32_t crossfadeFrames;      ///< Frames over which a moving input fades between clusters. Default 3.
    float nearFieldRadius;         ///< Inputs closer to the listener are never merged. Default 0.
    float distanceWeight;          ///< At 1, a doubling of distance counts as much as the join angle. Default 0.
    uint32_t excludePriorityAbove; ///< Inputs with a higher priority are never merged. Default 100.
    float positionSmoothing;       ///< Per-frame coefficient in [0, 1): exp(-3 * frame time / smoothing time). 0 is off. Default 0.
    float maxDistance;             ///< Largest distance for an input to join a cluster or two clusters to merge. 0 is no limit. Default 0.
};

/// One input object of an update.
struct ClusterInput
{
    uint64_t key;         ///< Identifies the input across frames.
    ClusterVec3 position; ///< Relative to the listener.
    uint32_t priority;    ///< 0 to 100.
    uint32_t group;       ///< Only inputs of the same group share a cluster.
    bool clusterable;     ///< False for inputs that always pass through.
};

/// One cluster reported for the current frame.
struct ClusterInfo
{
    uint32_t id;             ///< Reused only after the cluster is gone.
    bool isNew;              ///< True on the first frame the cluster is reported.
    ClusterVec3 position;    ///< Relative to the listener; smoothed when positionSmoothing is above 0.
    float angularRadius;     ///< Largest angle in degrees to a contributing input; smoothed likewise.
    uint32_t priority;       ///< Highest among the contributing inputs.
    uint32_t memberCount;    ///< Inputs that contribute in this frame.
    uint32_t representative; ///< Input index of the contributing input with the largest gain.
};

/// Gain ramp with which one input is mixed into one cluster in the current frame.
struct ClusterContribution
{
    uint32_t input;   ///< Index in this frame's input array.
    uint32_t cluster; ///< Index in this frame's reported clusters.
    float gainStart;
    float gainEnd;
};

/// Memory interface the cluster engine allocates through.
class ClusterAllocator
{
public:
    virtual ~ClusterAllocator() {}

    /// Returns nullptr on failure.
    virtual void* Alloc(size_t in_size) = 0;

    virtual void Free(void* in_pBlock) = 0;
};

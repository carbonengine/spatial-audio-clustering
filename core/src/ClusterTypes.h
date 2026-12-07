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

#include <cstddef>
#include <cstdint>

/// 3D vector used by the cluster engine.
struct ClusterVec3
{
    float x; ///< X coordinate.
    float y; ///< Y coordinate.
    float z; ///< Z coordinate.
};

/// Settings for one cluster engine update. The constructor sets the defaults.
struct ClusterParams
{
    /// Sets every parameter to its default value.
    ClusterParams();

    float joinAngle;               ///< Angle in degrees under which an input may join a cluster. Default 15.
    float leaveRatio;              ///< Leave angle as a multiple of the join angle. Default 1.5.
    uint32_t dwellFrames;          ///< Frames a change must last before an input leaves its cluster or two clusters merge. Default 10.
    uint32_t crossfadeFrames;      ///< Frames over which a moving input fades between clusters. Default 3.
    float nearFieldRadius;         ///< Inputs closer to the listener than this distance are never merged. Default 0.
    float distanceWeight;          ///< At 1, a doubling of distance counts as much as the join angle. Default 0.
    uint32_t excludePriorityAbove; ///< Inputs with a higher priority are never merged. Default 100.
    float positionSmoothing;       ///< Per-frame coefficient in [0, 1) with which an input's pull on its cluster's reported position fades in and out; 0 is off. It never changes which inputs share a cluster. Default 0.
    float maxDistance;             ///< Largest distance between an input and a cluster to join it, and between two clusters to merge; 0 means no limit. Default 0.
};

/// One input object for a cluster engine update.
struct ClusterInput
{
    uint64_t key;         ///< Key that identifies the input across frames.
    ClusterVec3 position; ///< Position relative to the listener.
    uint32_t priority;    ///< Playback priority from 0 to 100.
    uint32_t group;       ///< Only inputs with the same group share a cluster.
    bool clusterable;     ///< False for inputs that always pass through.
};

/// One cluster reported by the cluster engine for the current frame.
struct ClusterInfo
{
    uint32_t id;             ///< Cluster ID, reused only after the cluster is gone.
    bool isNew;              ///< True on the first frame the cluster is reported.
    ClusterVec3 position;    ///< Weighted position relative to the listener, smoothed when positionSmoothing is above 0.
    float angularRadius;     ///< Largest angle in degrees between a contributing input and the reported direction.
    uint32_t priority;       ///< Highest priority among the contributing inputs.
    uint32_t memberCount;    ///< Number of inputs that contribute to the cluster in this frame.
    uint32_t representative; ///< Input index of the contributing input with the largest gain at the end of the frame, then at its start, then the one that joined first.
};

/// Gain ramp with which one input is mixed into one cluster for the current frame.
struct ClusterContribution
{
    uint32_t input;   ///< Index in this frame's input array.
    uint32_t cluster; ///< Index in this frame's reported clusters.
    float gainStart;  ///< Gain at the start of the frame.
    float gainEnd;    ///< Gain at the end of the frame.
};

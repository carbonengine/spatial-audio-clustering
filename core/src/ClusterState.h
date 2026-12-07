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

#include <cstdint>

/// Persistent state of one input, found by key.
struct ClusterSlot
{
    uint64_t key;         ///< Key of the input.
    float dirX;           ///< Direction X of the input from the listener.
    float dirY;           ///< Direction Y of the input from the listener.
    float dirZ;           ///< Direction Z of the input from the listener.
    float range;          ///< Distance of the input from the listener.
    float logRange;       ///< Base 2 logarithm of the range, or 0 when distance does not count.
    double homeShare;     ///< Share the input adds to the decision sums of its home cluster.
    float fadeStart;      ///< Gain in the home cluster at the start of the frame.
    float fadeEnd;        ///< Gain in the home cluster at the end of the frame.
    uint32_t inputIndex;  ///< Index of the input in this frame's input array.
    uint32_t seenFrame;   ///< Last update in which the input was present.
    uint32_t placedFrame; ///< Last update in which the input was placed as a new input.
    uint32_t priority;    ///< Playback priority of the input.
    uint32_t group;       ///< Group of the input.
    uint32_t leaveFrames; ///< Consecutive updates in which the input was outside its home cluster.
    uint32_t primaryLink; ///< Which of the two nodes of the slot, 0 or 1, links the input to its home cluster.
    bool active;          ///< True while the slot holds an input.
    bool clusterable;     ///< False for passthrough inputs.
    bool excluded;        ///< True for inputs that keep a cluster of their own.
    bool centred;         ///< True for inputs too close to the listener to have a direction.
    bool finite;          ///< True if the position of the input is finite.
    bool fading;          ///< True while the input fades from its previous cluster into its home cluster.
    bool pending;         ///< True while the input waits to be placed in this update.
};

/// Link of one input into one cluster. Slot s owns nodes 2s and 2s+1.
struct ClusterNode
{
    uint32_t cluster; ///< Cluster the node is linked into, or kNone.
    uint32_t prev;    ///< Previous node in the list of the cluster, or kNone.
    uint32_t next;    ///< Next node in the list of the cluster, or kNone.
};

/// Persistent state of one cluster.
struct ClusterData
{
    float dirX;                     ///< Direction X of the cluster from the listener.
    float dirY;                     ///< Direction Y of the cluster from the listener.
    float dirZ;                     ///< Direction Z of the cluster from the listener.
    float logRange;                 ///< Base 2 logarithm of the range of the cluster.
    uint32_t group;                 ///< Group of the inputs the cluster takes.
    bool used;                      ///< True while the cluster ID is taken.
    bool dissolving;                ///< True once the cluster has no home inputs or merges into another cluster.
    bool excluded;                  ///< True if a home input is excluded, so that no other input joins and the cluster never merges.
    bool centred;                   ///< True if the cluster takes inputs with no direction.
    bool reported;                  ///< True once the cluster has been reported.
    bool busy;                      ///< True once the cluster took part in a merge in this update.
    bool changed;                   ///< True if the inputs of the cluster changed since it was last refreshed.
    float range;                    ///< Weighted average distance of the inputs from the listener.
    float radius;                   ///< Largest angle in degrees between a contributing input and the cluster direction.
    float homeRadius;               ///< Largest angle in degrees between a home input and the cluster direction.
    uint32_t head;                  ///< First node in the list of the cluster, or kNone.
    uint32_t tail;                  ///< Last node in the list of the cluster, or kNone.
    uint32_t nodeCount;             ///< Number of contributing inputs.
    uint32_t homeCount;             ///< Number of inputs whose home is this cluster.
    uint32_t priority;              ///< Highest priority among the contributing inputs.
    uint32_t generation;            ///< Counter that tells apart the clusters that used this ID.
    uint32_t mergeTarget;           ///< Cluster this cluster merges into, or kNone.
    uint32_t mergeTargetGeneration; ///< Generation of the merge target when the merge started.
    uint32_t candidate;             ///< Nearest mergeable cluster in recent updates, or kNone.
    uint32_t candidateGeneration;   ///< Generation of the candidate.
    uint32_t candidateFrames;       ///< Consecutive updates in which the candidate was the nearest mergeable cluster.
    uint32_t representative;        ///< Input index of the contributing input with the largest gain.
    double sumX;                    ///< Sum of direction X of the inputs, each times its gain.
    double sumY;                    ///< Sum of direction Y of the inputs, each times its gain.
    double sumZ;                    ///< Sum of direction Z of the inputs, each times its gain.
    double sumRange;                ///< Sum of the ranges of the inputs, each times its gain.
    double sumWeight;               ///< Sum of the gains of the inputs.
    float homeMetres;               ///< Largest distance between a home input and the cluster position.
    float reportDirX;               ///< Direction X of the reported position.
    float reportDirY;               ///< Direction Y of the reported position.
    float reportDirZ;               ///< Direction Z of the reported position.
    float reportRange;              ///< Distance of the reported position from the listener.
    float reportRadius;             ///< Largest angle in degrees between a contributing input and the reported direction.
    double startX;                  ///< Sum of direction X of the inputs, each times its gain at the start of the frame.
    double startY;                  ///< Sum of direction Y of the inputs, each times its gain at the start of the frame.
    double startZ;                  ///< Sum of direction Z of the inputs, each times its gain at the start of the frame.
    double startRange;              ///< Sum of the ranges of the inputs, each times its gain at the start of the frame.
    double startWeight;             ///< Sum of the gains of the inputs at the start of the frame.
    double leftX;                   ///< Direction X of the inputs that ended in this update, each times its last gain.
    double leftY;                   ///< Direction Y of the inputs that ended in this update, each times its last gain.
    double leftZ;                   ///< Direction Z of the inputs that ended in this update, each times its last gain.
    double leftRange;               ///< Range of the inputs that ended in this update, each times its last gain.
    double leftWeight;              ///< Last gains of the inputs that ended in this update.
    double offsetX;                 ///< X of the offset from the cluster direction to the reported direction, which settles to 0.
    double offsetY;                 ///< Y of the offset from the cluster direction to the reported direction.
    double offsetZ;                 ///< Z of the offset from the cluster direction to the reported direction.
    double offsetRange;             ///< Offset from the cluster range to the reported range, which settles to 0.
    double offsetSpeedX;            ///< Change per frame of the X offset.
    double offsetSpeedY;            ///< Change per frame of the Y offset.
    double offsetSpeedZ;            ///< Change per frame of the Z offset.
    double offsetSpeedRange;        ///< Change per frame of the range offset.
};

/// Entry of the table that maps input keys to slots.
struct ClusterHashEntry
{
    uint64_t key;  ///< Input key.
    uint32_t slot; ///< Slot that holds the input, or kNone for an empty entry.
};

/// Input that needs a cluster in this update, with its key for sorting.
struct ClusterPendingEntry
{
    uint64_t key;   ///< Input key.
    uint32_t index; ///< Input index before slots are assigned, slot index after.
};

/// Work arrays of the merge pass, one entry per listed cluster.
struct ClusterMergeScratch
{
    uint32_t* ids;       ///< Cluster IDs listed for merging.
    float* dirX;         ///< Direction X of listed clusters.
    float* dirY;         ///< Direction Y of listed clusters.
    float* dirZ;         ///< Direction Z of listed clusters.
    float* logRange;     ///< Base 2 logarithm of the range of listed clusters.
    uint64_t* mergeClass; ///< Merge class of listed clusters, which combines group and centred flag.
    uint32_t* partner;   ///< Best merge partner of listed clusters.
    uint32_t* order;     ///< Listed clusters sorted by direction Z.
    double* distance;    ///< Distance to the best partner of listed clusters.
};

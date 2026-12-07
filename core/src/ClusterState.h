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

/// Persistent state of one input.
struct ClusterSlot
{
    uint64_t key;
    float dirX;           ///< Unit direction from the listener.
    float dirY;
    float dirZ;
    float range;          ///< Distance from the listener.
    float logRange;       ///< log2 of range, or 0 when distance does not count.
    double homeShare;     ///< Share the input adds to the sums of its home cluster.
    float fadeStart;      ///< Gain in the home cluster at the start of the frame.
    float fadeEnd;        ///< Gain in the home cluster at the end of the frame.
    uint32_t inputIndex;  ///< Index in this frame's input array.
    uint32_t seenFrame;   ///< Last update in which the input was present.
    uint32_t placedFrame; ///< Last update in which the input was placed as new.
    uint32_t priority;
    uint32_t group;
    uint32_t leaveFrames; ///< Consecutive updates outside the home cluster.
    uint32_t primaryLink; ///< Which of the slot's two nodes, 0 or 1, links to the home cluster.
    bool active;
    bool clusterable;     ///< False for passthrough inputs.
    bool excluded;        ///< Keeps a cluster of its own.
    bool centred;         ///< Too close to the listener to have a direction.
    bool finite;
    bool fading;          ///< Still fading out of its previous cluster.
    bool pending;         ///< Waits to be placed in this update.
};

/// Link of one input into the node list of one cluster. Slot s owns nodes 2s and 2s+1.
struct ClusterNode
{
    uint32_t cluster; ///< kNone while unlinked.
    uint32_t prev;
    uint32_t next;
};

/// Persistent state of one cluster.
struct ClusterData
{
    float dirX;               ///< Unit direction of the decision position.
    float dirY;
    float dirZ;
    float logRange;
    uint32_t group;
    bool used;
    bool dissolving;          ///< Has no home inputs left, or merges into another cluster.
    bool excluded;            ///< Holds an excluded input: nothing joins it and it never merges.
    bool centred;             ///< Takes inputs with no direction.
    bool reported;            ///< Has been reported at least once.
    bool busy;                ///< Took part in a merge in this update.
    bool changed;             ///< Inputs changed since the last refresh.
    float range;              ///< Distance of the decision position.
    float radius;             ///< Largest angle in degrees to a contributing input.
    float homeRadius;         ///< Largest angle in degrees to a home input.
    uint32_t head;            ///< Node list of the contributing inputs.
    uint32_t tail;
    uint32_t nodeCount;
    uint32_t homeCount;       ///< Inputs whose home is this cluster.
    uint32_t priority;
    uint32_t generation;      ///< Tells apart the clusters that used this ID.
    uint32_t mergeTarget;     ///< Cluster this one merges into, or kNone.
    uint32_t mergeTargetGeneration;
    uint32_t candidate;       ///< Nearest mergeable cluster in recent updates, or kNone.
    uint32_t candidateGeneration;
    uint32_t candidateFrames; ///< Consecutive updates with the same candidate.
    uint32_t representative;  ///< Input index of the contributing input with the largest gain.
    double sumX;              ///< Sums over the inputs, each times its gain at the end of the frame.
    double sumY;
    double sumZ;
    double sumRange;
    double sumWeight;
    float homeMetres;         ///< Largest distance to a home input.
    float reportDirX;         ///< Reported position and radius.
    float reportDirY;
    float reportDirZ;
    float reportRange;
    float reportRadius;
    double startX;            ///< The same sums with the gains at the start of the frame.
    double startY;
    double startZ;
    double startRange;
    double startWeight;
    double leftX;             ///< The same sums for inputs that ended in this update.
    double leftY;
    double leftZ;
    double leftRange;
    double leftWeight;
    double offsetX;           ///< Reported minus decision position; settles to 0.
    double offsetY;
    double offsetZ;
    double offsetRange;
    double offsetSpeedX;      ///< Change of the offset per frame.
    double offsetSpeedY;
    double offsetSpeedZ;
    double offsetSpeedRange;
};

/// Entry of ClusterKeyTable.
struct ClusterHashEntry
{
    uint64_t key;
    uint32_t slot;
};

/// Input that needs a cluster in this update.
struct ClusterPendingEntry
{
    uint64_t key;
    uint32_t index; ///< Input index before slots are assigned, slot index after.
};

/// Work arrays of the merge pass, one entry per listed cluster.
struct ClusterMergeScratch
{
    uint32_t* ids;
    float* dirX;
    float* dirY;
    float* dirZ;
    float* logRange;
    uint64_t* mergeClass; ///< Group and centred flag combined.
    uint32_t* partner;    ///< Best merge partner.
    uint32_t* order;      ///< Listed clusters sorted by direction Z.
    double* distance;     ///< Distance to the best partner.
};

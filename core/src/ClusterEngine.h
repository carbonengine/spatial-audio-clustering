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

#include "ClusterAllocator.h"
#include "ClusterGeometry.h"
#include "ClusterInputMapper.h"
#include "ClusterMerger.h"
#include "ClusterPlacement.h"
#include "ClusterStore.h"
#include "ClusterTypes.h"

/// Groups input objects into persistent clusters by direction from the listener.
///
/// This class is the entry point of the engine. It owns the state and runs the steps of an update in
/// order and writes the result; the steps live in their own classes:
///
/// - ClusterStore        memory, slots, clusters and the links between them
/// - ClusterInputMapper  matches this frame's inputs to slots and reads their positions
/// - ClusterGeometry     computes the position and radius of each cluster
/// - ClusterPlacement    puts inputs into clusters and moves them between clusters
/// - ClusterMerger       merges clusters that stayed close
class ClusterEngine
{
public:
    ClusterEngine();
    ~ClusterEngine();

    ClusterEngine(const ClusterEngine&) = delete;
    ClusterEngine& operator=(const ClusterEngine&) = delete;

    /// Sets the allocator and reserves memory for the given number of inputs.
    bool Init(ClusterAllocator* in_pAllocator, uint32_t in_reserveInputs);

    /// Frees all memory.
    void Term();

    /// Forgets all inputs and clusters.
    void Reset();

    /// Updates the clusters from this frame's inputs and returns false if memory ran out.
    bool Update(const ClusterInput* in_pInputs, uint32_t in_numInputs, const ClusterParams& in_params);

    /// Returns the number of clusters reported for this frame.
    uint32_t GetClusterCount() const;

    /// Returns a cluster reported for this frame.
    const ClusterInfo& GetCluster(uint32_t in_index) const;

    /// Returns the number of contributions for this frame.
    uint32_t GetContributionCount() const;

    /// Returns a contribution for this frame.
    const ClusterContribution& GetContribution(uint32_t in_index) const;

private:
    /// Fills the reported clusters and contributions, then fades the ghosts by one frame. Ghosts fade
    /// only here, so that a failed update leaves them as they were.
    void BuildReport();

    /// Fills the report entry of one cluster.
    void WriteInfo(uint32_t in_cluster, ClusterInfo& out_info) const;

    /// Appends the contributions of one cluster, which is reported at the given index.
    void WriteContributions(const ClusterData& in_cluster, uint32_t in_reportIndex);

    /// Fades the ghosts of a cluster by one frame and drops them once they no longer matter.
    void FadeGhosts(ClusterData& io_cluster) const;

    ClusterStore m_store;             ///< Memory and state.
    ClusterGeometry m_geometry;       ///< Cluster positions.
    ClusterPlacement m_placement;     ///< Places and moves inputs.
    ClusterInputMapper m_inputMapper; ///< Matches inputs to slots.
    ClusterMerger m_merger;           ///< Merges of clusters.
};

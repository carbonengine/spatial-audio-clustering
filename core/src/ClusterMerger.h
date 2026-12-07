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
#include "ClusterPlacement.h"
#include "ClusterEngineSettings.h"
#include "ClusterStore.h"

/// Merges pairs of clusters that stayed close to each other for the dwell time.
///
/// Each update lists the clusters that may merge, finds the nearest partner of each, and counts for how
/// many updates in a row that partner stayed the same. A cluster takes part in one merge per update.
class ClusterMerger
{
public:
    ClusterMerger(ClusterStore& in_store, ClusterGeometry& in_geometry, ClusterPlacement& in_placement);

    /// Merges cluster pairs that stayed close long enough.
    void MergeNearbyClusters(const ClusterEngineSettings& in_settings);

private:
    /// Lists the mergeable clusters in the scratch arrays and returns their count.
    uint32_t GatherMergeableClusters();

    /// Finds the nearest partner of every listed cluster. The list is sorted by direction Z so that
    /// only clusters within a band of each other are compared.
    void FindNearestPartners(uint32_t in_count, const ClusterEngineSettings& in_settings);

    /// Keeps the other cluster as the partner of a listed cluster if it is closer than the current one.
    void KeepCloser(uint32_t in_index, uint32_t in_other, double in_distance);

    /// Counts how long a cluster has had the same partner and merges the pair after the dwell time.
    void TrackPartner(uint32_t in_index, uint32_t in_partner, const ClusterEngineSettings& in_settings);

    /// Returns true if two listed clusters may merge and gives their distance. The merged cluster must
    /// stay within the join angle and maxDistance; otherwise clusters could merge, have inputs leave
    /// for being too far, and merge again.
    bool CanMergePair(uint32_t in_first, uint32_t in_second, const ClusterEngineSettings& in_settings, double& out_distance) const;

    /// Returns the nearest listed cluster that may merge with a listed cluster and is not busy.
    uint32_t FindMergePartner(uint32_t in_index, uint32_t in_count, const ClusterEngineSettings& in_settings) const;

    /// Returns an upper bound of the angular radius of two clusters merged into one.
    static double PredictMergedRadius(const ClusterData& in_first, const ClusterData& in_second);

    /// Returns an upper bound of the distance between the position of two clusters merged into one
    /// and its farthest home input.
    static double PredictMergedMetres(const ClusterData& in_first, const ClusterData& in_second);

    /// Merges the lighter of two clusters into the other.
    void MergePair(uint32_t in_first, uint32_t in_second, const ClusterEngineSettings& in_settings);

    /// Dissolves a cluster and starts moving its settled home inputs into another cluster.
    void MergeInto(uint32_t in_source, uint32_t in_target, const ClusterEngineSettings& in_settings);

    /// Returns the merge class of a cluster, which combines its group and centred flag.
    static uint64_t MergeClass(uint32_t in_group, bool in_centred);

    /// Forgets the merge partner a cluster was counting.
    static void ClearCandidate(ClusterData& io_cluster);

    ClusterStore& m_store;           ///< Engine state.
    ClusterGeometry& m_geometry;     ///< Cluster positions.
    ClusterPlacement& m_placement;   ///< Moves inputs between clusters.
};

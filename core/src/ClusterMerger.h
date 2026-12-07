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
#include "ClusterPlacement.h"
#include "ClusterEngineSettings.h"
#include "ClusterStore.h"

/// Merges pairs of clusters that stayed close for the dwell time.
/// A cluster takes part in at most one merge per update.
class ClusterMerger
{
public:
    ClusterMerger(ClusterStore& in_store, ClusterGeometry& in_geometry, ClusterPlacement& in_placement);
    void MergeNearbyClusters(const ClusterEngineSettings& in_settings);

private:
    uint32_t GatherMergeableClusters();

    /// Clusters are sorted by direction Z, so only those within a band of each other are compared.
    void FindNearestPartners(uint32_t in_count, const ClusterEngineSettings& in_settings);

    void KeepCloser(uint32_t in_index, uint32_t in_other, double in_distance);
    void TrackPartner(uint32_t in_index, uint32_t in_partner, const ClusterEngineSettings& in_settings);

    /// The merged cluster must stay within the join angle and maxDistance, or it would split and merge again.
    bool CanMergePair(uint32_t in_first, uint32_t in_second, const ClusterEngineSettings& in_settings, double& out_distance) const;

    uint32_t FindMergePartner(uint32_t in_index, uint32_t in_count, const ClusterEngineSettings& in_settings) const;

    /// Upper bound of the angular radius of the merged cluster.
    static double PredictMergedRadius(const ClusterData& in_first, const ClusterData& in_second);

    /// Upper bound of the distance from the merged position to its farthest home input.
    static double PredictMergedMetres(const ClusterData& in_first, const ClusterData& in_second);

    /// Merges the lighter cluster into the other.
    void MergePair(uint32_t in_first, uint32_t in_second, const ClusterEngineSettings& in_settings);

    void MergeInto(uint32_t in_source, uint32_t in_target, const ClusterEngineSettings& in_settings);

    /// Group and centred flag combined; only clusters of the same class merge.
    static uint64_t MergeClass(uint32_t in_group, bool in_centred);

    static void ClearCandidate(ClusterData& io_cluster);

    ClusterStore& m_store;
    ClusterGeometry& m_geometry;
    ClusterPlacement& m_placement;
};

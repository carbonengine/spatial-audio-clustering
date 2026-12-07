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

#include "ClusterAllocator.h"
#include "ClusterEngineSettings.h"
#include "ClusterGeometry.h"
#include "ClusterInputMapper.h"
#include "ClusterMerger.h"
#include "ClusterPlacement.h"
#include "ClusterStore.h"
#include "ClusterTypes.h"

/// Groups input objects into persistent clusters by direction from the listener.
/// An update runs these steps in order:
///   ClusterInputMapper  matches inputs to slots and reads their positions
///   ClusterGeometry     computes cluster positions
///   ClusterPlacement    moves inputs that left their cluster and places new ones
///   ClusterMerger       merges clusters that stayed close
/// All state lives in ClusterStore.
class ClusterEngine
{
public:
    ClusterEngine();
    ~ClusterEngine();
    ClusterEngine(const ClusterEngine&) = delete;
    ClusterEngine& operator=(const ClusterEngine&) = delete;

    /// Reserves memory for in_reserveInputs inputs.
    bool Init(ClusterAllocator* in_pAllocator, uint32_t in_reserveInputs);

    void Term();

    /// Forgets all inputs and clusters; keeps the memory.
    void Reset();

    /// Returns false if memory ran out.
    bool Update(const ClusterInput* in_pInputs, uint32_t in_numInputs, const ClusterParams& in_params);

    uint32_t GetClusterCount() const;
    const ClusterInfo& GetCluster(uint32_t in_index) const;
    uint32_t GetContributionCount() const;
    const ClusterContribution& GetContribution(uint32_t in_index) const;

private:
    void BuildReport(const ClusterEngineSettings& in_settings);
    void WriteInfo(uint32_t in_cluster, ClusterInfo& out_info) const;
    void WriteContributions(const ClusterData& in_cluster, uint32_t in_reportIndex);

    ClusterStore m_store;
    ClusterGeometry m_geometry;
    ClusterPlacement m_placement;
    ClusterInputMapper m_inputMapper;
    ClusterMerger m_merger;
};

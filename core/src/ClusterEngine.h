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
#include "ClusterMembership.h"
#include "ClusterStore.h"
#include "ClusterTypes.h"

/// Groups input objects into persistent clusters by direction from the listener.
/// An update matches the inputs to slots, then ClusterMembership decides which cluster each input is in
/// and ClusterGeometry computes the cluster positions. All state lives in ClusterStore.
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
    /// Releases inputs that are gone and lists those that need a cluster. If a key appears twice, the first input wins.
    void MapInputs(const ClusterInput* in_pInputs, uint32_t in_numInputs);

    void AddPending(uint64_t in_key, uint32_t in_inputIndex);

    /// Creates slots for new inputs and turns the pending list into slot indices.
    void AssignPendingSlots(const ClusterInput* in_pInputs);

    void InitSlot(uint32_t in_slot, uint32_t in_inputIndex, const ClusterInput& in_input);
    void UpdateSlots(const ClusterInput* in_pInputs, const ClusterEngineSettings& in_settings);

    /// Returns the range in double precision.
    static double ReadPosition(ClusterSlot& io_slot, const ClusterVec3& in_position, const ClusterEngineSettings& in_settings);

    void BuildReport(const ClusterEngineSettings& in_settings);
    void WriteInfo(uint32_t in_cluster, ClusterInfo& out_info) const;
    void WriteContributions(const ClusterData& in_cluster, uint32_t in_reportIndex);

    ClusterStore m_store;
    ClusterGeometry m_geometry;
    ClusterMembership m_membership;
};

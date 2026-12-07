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

#include "ClusterPlacement.h"
#include "ClusterEngineSettings.h"
#include "ClusterStore.h"

/// Matches a frame's inputs to slots by key, reads their positions and advances crossfades.
class ClusterInputMapper
{
public:
    ClusterInputMapper(ClusterStore& in_store, ClusterPlacement& in_placement);

    /// Releases inputs that are gone and lists those that need a cluster. If a key appears twice, the first input wins.
    void MapInputs(const ClusterInput* in_pInputs, uint32_t in_numInputs);

    void UpdateSlots(const ClusterInput* in_pInputs, const ClusterEngineSettings& in_settings);
    void AdvanceFades(const ClusterEngineSettings& in_settings);

private:
    void AddPending(uint64_t in_key, uint32_t in_inputIndex);

    /// Creates slots for new inputs and turns the pending list into slot indices.
    void AssignPendingSlots(const ClusterInput* in_pInputs);

    void InitSlot(uint32_t in_slot, uint32_t in_inputIndex, const ClusterInput& in_input);

    /// Returns the range in double precision.
    static double ReadPosition(ClusterSlot& io_slot, const ClusterVec3& in_position, const ClusterEngineSettings& in_settings);

    ClusterStore& m_store;
    ClusterPlacement& m_placement;
};

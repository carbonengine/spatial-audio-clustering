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

#include "ClusterPlacement.h"
#include "ClusterEngineSettings.h"
#include "ClusterStore.h"

/// Brings the engine's slots up to date with the inputs of a frame: matches inputs to slots by key,
/// releases the slots of inputs that are gone, reads positions and advances crossfades.
class ClusterInputMapper
{
public:
    ClusterInputMapper(ClusterStore& in_store, ClusterPlacement& in_placement);

    /// Matches inputs to slots, releases missing inputs and lists the inputs that need a cluster.
    /// When a key appears twice in one frame, the first input wins.
    void MapInputs(const ClusterInput* in_pInputs, uint32_t in_numInputs);

    /// Reads position and exclusion state of every input and ramps up its pull on the reported position.
    void UpdateSlots(const ClusterInput* in_pInputs, const ClusterEngineSettings& in_settings);

    /// Advances every crossfade by one frame and drops finished sources.
    void AdvanceFades(const ClusterEngineSettings& in_settings);

private:
    /// Adds an input to the list of inputs that need a cluster.
    void AddPending(uint64_t in_key, uint32_t in_inputIndex);

    /// Creates slots for new pending inputs and turns the pending list into slot indices.
    void AssignPendingSlots(const ClusterInput* in_pInputs);

    /// Fills a new slot from an input.
    void InitSlot(uint32_t in_slot, uint32_t in_inputIndex, const ClusterInput& in_input);

    /// Sets direction and range of a slot from an input position and returns the range in double precision.
    static double ReadPosition(ClusterSlot& io_slot, const ClusterVec3& in_position, const ClusterEngineSettings& in_settings);

    /// Moves the pull of a slot one frame closer to 1.
    static void RampPresence(ClusterSlot& io_slot, const ClusterEngineSettings& in_settings);

    ClusterStore& m_store;           ///< Engine state.
    ClusterPlacement& m_placement;   ///< Moves inputs between clusters.
};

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

#include "ClusterInputMapper.h"

#include "ClusterConstants.h"
#include "ClusterMath.h"
#include "ClusterSort.h"

#include <cfloat>
#include <cmath>
#include <cstring>

using namespace ClusterConstants;

ClusterInputMapper::ClusterInputMapper(ClusterStore& in_store, ClusterPlacement& in_placement)
    : m_store(in_store)
    , m_placement(in_placement)
{
}

void ClusterInputMapper::MapInputs(const ClusterInput* in_pInputs, uint32_t in_numInputs)
{
    m_store.pendingCount = 0;
    for (uint32_t inputIndex = 0; inputIndex < in_numInputs; ++inputIndex)
    {
        const uint64_t key = in_pInputs[inputIndex].key;
        const uint32_t slotIndex = m_store.keyTable.Find(key);
        if (slotIndex == kNone)
        {
            AddPending(key, inputIndex);
            continue;
        }
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (slot.seenFrame == m_store.frame)
        {
            continue;
        }
        slot.seenFrame = m_store.frame;
        slot.inputIndex = inputIndex;
    }

    for (uint32_t slotIndex = 0; slotIndex < m_store.slotEnd; ++slotIndex)
    {
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (!slot.active)
        {
            continue;
        }
        if (slot.seenFrame != m_store.frame)
        {
            m_placement.ReleaseSlot(slotIndex);
            continue;
        }
        const ClusterInput& input = in_pInputs[slot.inputIndex];
        slot.group = input.group;
        if (slot.clusterable != input.clusterable)
        {
            m_placement.DetachSlot(slotIndex);
            slot.clusterable = input.clusterable;
            if (slot.clusterable)
            {
                AddPending(slot.key, slot.inputIndex);
            }
        }
    }

    ClusterSort::HeapSort(m_store.pending, m_store.pendingCount, ClusterPendingOrder());
    AssignPendingSlots(in_pInputs);
}

void ClusterInputMapper::AddPending(uint64_t in_key, uint32_t in_inputIndex)
{
    ClusterPendingEntry& entry = m_store.pending[m_store.pendingCount];
    entry.key = in_key;
    entry.index = in_inputIndex;
    ++m_store.pendingCount;
}

void ClusterInputMapper::AssignPendingSlots(const ClusterInput* in_pInputs)
{
    uint32_t written = 0;
    bool hasPrevious = false;
    uint64_t previousKey = 0;
    for (uint32_t read = 0; read < m_store.pendingCount; ++read)
    {
        const uint32_t inputIndex = m_store.pending[read].index;
        const ClusterInput& input = in_pInputs[inputIndex];
        if (hasPrevious && input.key == previousKey)
        {
            continue;
        }
        hasPrevious = true;
        previousKey = input.key;

        uint32_t slotIndex = m_store.keyTable.Find(input.key);
        if (slotIndex == kNone)
        {
            slotIndex = m_store.AllocateSlot();
            InitSlot(slotIndex, inputIndex, input);
            m_store.keyTable.Insert(input.key, slotIndex);
        }
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (!slot.clusterable)
        {
            continue;
        }
        slot.pending = true;
        m_store.pending[written].key = slot.key;
        m_store.pending[written].index = slotIndex;
        ++written;
    }
    m_store.pendingCount = written;
}

void ClusterInputMapper::InitSlot(uint32_t in_slot, uint32_t in_inputIndex, const ClusterInput& in_input)
{
    ClusterSlot& slot = m_store.slots[in_slot];
    memset(&slot, 0, sizeof(ClusterSlot));
    slot.key = in_input.key;
    slot.dirZ = 1.f;
    slot.fadeStart = 1.f;
    slot.fadeEnd = 1.f;
    slot.inputIndex = in_inputIndex;
    slot.seenFrame = m_store.frame;
    slot.priority = in_input.priority;
    slot.group = in_input.group;
    slot.active = true;
    slot.clusterable = in_input.clusterable;
}

void ClusterInputMapper::UpdateSlots(const ClusterInput* in_pInputs, const ClusterEngineSettings& in_settings)
{
    for (uint32_t slotIndex = 0; slotIndex < m_store.slotEnd; ++slotIndex)
    {
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (!slot.active)
        {
            continue;
        }
        const ClusterInput& input = in_pInputs[slot.inputIndex];
        slot.priority = input.priority;
        if (!slot.clusterable)
        {
            continue;
        }

        const double range = ReadPosition(slot, input.position, in_settings);
        RampPresence(slot, in_settings);

        const bool nearField = in_settings.nearFieldRadius > 0.0 && range < in_settings.nearFieldRadius;
        slot.excluded = !slot.finite || nearField || slot.priority > in_settings.excludePriorityAbove;
    }
}

double ClusterInputMapper::ReadPosition(ClusterSlot& io_slot, const ClusterVec3& in_position, const ClusterEngineSettings& in_settings)
{
    double range = 0.0;
    io_slot.centred = false;
    io_slot.finite = ClusterMath::IsFinitePosition(in_position);
    if (io_slot.finite)
    {
        const double x = in_position.x;
        const double y = in_position.y;
        const double z = in_position.z;
        range = std::sqrt(x * x + y * y + z * z);
        if (range < kMinRange)
        {
            io_slot.centred = true;
            io_slot.dirX = 0.f;
            io_slot.dirY = 0.f;
            io_slot.dirZ = 1.f;
        }
        else
        {
            io_slot.dirX = static_cast<float>(x / range);
            io_slot.dirY = static_cast<float>(y / range);
            io_slot.dirZ = static_cast<float>(z / range);
        }
    }
    io_slot.range = static_cast<float>(ClusterMath::MinOf(range, static_cast<double>(FLT_MAX)));
    if (in_settings.distanceScale > 0.0)
    {
        io_slot.logRange = ClusterMath::LogRange(io_slot.range);
    }
    else
    {
        io_slot.logRange = 0.f;
    }
    return range;
}

void ClusterInputMapper::RampPresence(ClusterSlot& io_slot, const ClusterEngineSettings& in_settings)
{
    if (in_settings.positionSmoothing > 0.f)
    {
        io_slot.presence = 1.f - (1.f - io_slot.presence) * in_settings.positionSmoothing;
        if (io_slot.presence > 1.f - kSmoothingSnap)
        {
            io_slot.presence = 1.f;
        }
    }
    else
    {
        io_slot.presence = 1.f;
    }
}

void ClusterInputMapper::AdvanceFades(const ClusterEngineSettings& in_settings)
{
    for (uint32_t slotIndex = 0; slotIndex < m_store.slotEnd; ++slotIndex)
    {
        ClusterSlot& slot = m_store.slots[slotIndex];
        if (!slot.active || !slot.fading)
        {
            continue;
        }
        if (slot.fadeEnd >= 1.f)
        {
            m_store.DetachNode(m_store.GetSourceNode(slotIndex));
            slot.fading = false;
            slot.fadeStart = 1.f;
            slot.fadeEnd = 1.f;
            continue;
        }
        slot.fadeStart = slot.fadeEnd;
        slot.fadeEnd = ClusterMath::MinOf(1.f, slot.fadeEnd + in_settings.fadeStep);
    }
}

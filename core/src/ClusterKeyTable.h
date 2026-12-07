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

#include "ClusterState.h"

/// Open addressing hash table from input key to slot index. It does not own its memory.
class ClusterKeyTable
{
public:
    ClusterKeyTable();

    /// Sets the entry array to use. The capacity must be a power of two, or 0 with no array.
    void SetStorage(ClusterHashEntry* in_pEntries, uint32_t in_capacity);

    /// Empties the table.
    void Clear();

    /// Returns the slot for a key, or kNone.
    uint32_t Find(uint64_t in_key) const;

    /// Adds a key that is not in the table.
    void Insert(uint64_t in_key, uint32_t in_slot);

    /// Removes a key and closes the gap it leaves in its probe sequence.
    void Remove(uint64_t in_key);

private:
    /// Returns the entry a key hashes to.
    uint32_t HomeOf(uint64_t in_key) const;

    ClusterHashEntry* m_pEntries; ///< Entry array.
    uint32_t m_mask;              ///< Capacity minus one.
};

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

#include "ClusterState.h"

/// Open addressing hash table from input key to slot index. Does not own its memory.
class ClusterKeyTable
{
public:
    ClusterKeyTable();

    /// The capacity must be a power of two, or 0 with no array.
    void SetStorage(ClusterHashEntry* in_pEntries, uint32_t in_capacity);

    void Clear();

    /// Returns kNone if the key is missing.
    uint32_t Find(uint64_t in_key) const;

    /// The key must not be in the table.
    void Insert(uint64_t in_key, uint32_t in_slot);

    void Remove(uint64_t in_key);

private:
    uint32_t HomeOf(uint64_t in_key) const;

    ClusterHashEntry* m_pEntries;
    uint32_t m_mask; ///< Capacity minus one.
};

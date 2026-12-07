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

#include "ClusterKeyTable.h"

#include "ClusterConstants.h"

using namespace ClusterConstants;

ClusterKeyTable::ClusterKeyTable()
    : m_pEntries(nullptr)
    , m_mask(0)
{
}

void ClusterKeyTable::SetStorage(ClusterHashEntry* in_pEntries, uint32_t in_capacity)
{
    m_pEntries = in_pEntries;
    m_mask = 0;
    if (in_capacity > 0)
    {
        m_mask = in_capacity - 1u;
    }
}

void ClusterKeyTable::Clear()
{
    if (m_pEntries == nullptr)
    {
        return;
    }
    for (uint32_t entry = 0; entry <= m_mask; ++entry)
    {
        m_pEntries[entry].slot = kNone;
    }
}

uint32_t ClusterKeyTable::Find(uint64_t in_key) const
{
    if (m_pEntries == nullptr)
    {
        return kNone;
    }
    uint32_t entry = HomeOf(in_key);
    while (m_pEntries[entry].slot != kNone)
    {
        if (m_pEntries[entry].key == in_key)
        {
            return m_pEntries[entry].slot;
        }
        entry = (entry + 1u) & m_mask;
    }
    return kNone;
}

void ClusterKeyTable::Insert(uint64_t in_key, uint32_t in_slot)
{
    uint32_t entry = HomeOf(in_key);
    while (m_pEntries[entry].slot != kNone)
    {
        entry = (entry + 1u) & m_mask;
    }
    m_pEntries[entry].key = in_key;
    m_pEntries[entry].slot = in_slot;
}

void ClusterKeyTable::Remove(uint64_t in_key)
{
    uint32_t hole = HomeOf(in_key);
    while (m_pEntries[hole].slot != kNone && m_pEntries[hole].key != in_key)
    {
        hole = (hole + 1u) & m_mask;
    }
    if (m_pEntries[hole].slot == kNone)
    {
        return;
    }
    uint32_t entry = hole;
    for (;;)
    {
        entry = (entry + 1u) & m_mask;
        if (m_pEntries[entry].slot == kNone)
        {
            break;
        }
        const uint32_t home = HomeOf(m_pEntries[entry].key);
        const uint32_t distanceFromHome = (entry - home) & m_mask;
        const uint32_t distanceFromHole = (entry - hole) & m_mask;
        if (distanceFromHome >= distanceFromHole)
        {
            m_pEntries[hole] = m_pEntries[entry];
            hole = entry;
        }
    }
    m_pEntries[hole].slot = kNone;
}

uint32_t ClusterKeyTable::HomeOf(uint64_t in_key) const
{
    uint64_t mixed = in_key + 0x9E3779B97F4A7C15ull;
    mixed = (mixed ^ (mixed >> 30)) * 0xBF58476D1CE4E5B9ull;
    mixed = (mixed ^ (mixed >> 27)) * 0x94D049BB133111EBull;
    mixed = mixed ^ (mixed >> 31);
    return static_cast<uint32_t>(mixed) & m_mask;
}

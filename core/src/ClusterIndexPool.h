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

#include <cstdint>

/// Set of free indices, kept as one bit per index. It does not own its memory.
class ClusterIndexPool
{
public:
    ClusterIndexPool();

    /// Sets the word array to use, which must hold WordCount(in_capacity) words.
    void SetStorage(uint64_t* in_pWords, uint32_t in_capacity);

    /// Returns the number of 64-bit words needed for a capacity.
    static uint32_t WordCount(uint32_t in_capacity);

    /// Marks every index as taken.
    void Clear();

    /// Marks an index as free.
    void MarkFree(uint32_t in_index);

    /// Takes and returns the lowest free index, or kNone if none is free.
    uint32_t TakeLowest();

private:
    /// Returns the index of the lowest set bit of a nonzero word.
    static uint32_t LowestSetBit(uint64_t in_word);

    uint64_t* m_pWords;  ///< One bit per index, set while the index is free.
    uint32_t m_capacity; ///< Number of indices.
};

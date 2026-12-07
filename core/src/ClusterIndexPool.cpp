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

#include "ClusterIndexPool.h"

#include "ClusterConstants.h"

using namespace ClusterConstants;

ClusterIndexPool::ClusterIndexPool()
    : m_pWords(nullptr)
    , m_capacity(0)
{
}

void ClusterIndexPool::SetStorage(uint64_t* in_pWords, uint32_t in_capacity)
{
    m_pWords = in_pWords;
    m_capacity = in_capacity;
}

uint32_t ClusterIndexPool::WordCount(uint32_t in_capacity)
{
    return (in_capacity + 63u) / 64u;
}

void ClusterIndexPool::Clear()
{
    const uint32_t wordCount = WordCount(m_capacity);
    for (uint32_t word = 0; word < wordCount; ++word)
    {
        m_pWords[word] = 0;
    }
}

void ClusterIndexPool::MarkFree(uint32_t in_index)
{
    m_pWords[in_index / 64u] |= 1ull << (in_index % 64u);
}

uint32_t ClusterIndexPool::TakeLowest()
{
    const uint32_t wordCount = WordCount(m_capacity);
    for (uint32_t word = 0; word < wordCount; ++word)
    {
        if (m_pWords[word] != 0)
        {
            const uint32_t bit = LowestSetBit(m_pWords[word]);
            m_pWords[word] &= ~(1ull << bit);
            return word * 64u + bit;
        }
    }
    return kNone;
}

uint32_t ClusterIndexPool::LowestSetBit(uint64_t in_word)
{
    uint32_t bit = 0;
    if ((in_word & 0xFFFFFFFFull) == 0)
    {
        bit += 32;
        in_word >>= 32;
    }
    if ((in_word & 0xFFFFull) == 0)
    {
        bit += 16;
        in_word >>= 16;
    }
    if ((in_word & 0xFFull) == 0)
    {
        bit += 8;
        in_word >>= 8;
    }
    if ((in_word & 0xFull) == 0)
    {
        bit += 4;
        in_word >>= 4;
    }
    if ((in_word & 0x3ull) == 0)
    {
        bit += 2;
        in_word >>= 2;
    }
    if ((in_word & 0x1ull) == 0)
    {
        bit += 1;
    }
    return bit;
}

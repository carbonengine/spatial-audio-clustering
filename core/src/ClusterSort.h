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

/// Orders pending entries by input key, then by index.
struct ClusterPendingOrder
{
    /// Returns true if the first entry comes before the second.
    bool operator()(const ClusterPendingEntry& in_first, const ClusterPendingEntry& in_second) const;
};

/// Orders indices by the values they refer to, then by index.
struct ClusterValueOrder
{
    /// Sets the value array the indices refer to.
    explicit ClusterValueOrder(const float* in_pValues);

    /// Returns true if the first index comes before the second.
    bool operator()(uint32_t in_first, uint32_t in_second) const;

    const float* m_pValues; ///< Values the indices refer to.
};

/// In-place heap sort, which needs no memory and has no slow worst case.
class ClusterSort
{
public:
    /// Sorts items with an order object whose operator() returns true if its first argument comes first.
    template <typename Item, typename Order>
    static void HeapSort(Item* io_pItems, uint32_t in_count, const Order& in_order)
    {
        if (in_count < 2)
        {
            return;
        }
        for (uint32_t start = in_count / 2u; start-- > 0;)
        {
            SiftDown(io_pItems, start, in_count, in_order);
        }
        for (uint32_t end = in_count - 1u; end > 0; --end)
        {
            Swap(io_pItems[0], io_pItems[end]);
            SiftDown(io_pItems, 0, end, in_order);
        }
    }

private:
    /// Moves the item at the root down until both of its children come before it.
    template <typename Item, typename Order>
    static void SiftDown(Item* io_pItems, uint32_t in_root, uint32_t in_end, const Order& in_order)
    {
        uint32_t root = in_root;
        for (;;)
        {
            const uint32_t left = root * 2u + 1u;
            if (left >= in_end)
            {
                return;
            }
            uint32_t largest = left;
            const uint32_t right = left + 1u;
            if (right < in_end && in_order(io_pItems[left], io_pItems[right]))
            {
                largest = right;
            }
            if (!in_order(io_pItems[root], io_pItems[largest]))
            {
                return;
            }
            Swap(io_pItems[root], io_pItems[largest]);
            root = largest;
        }
    }

    /// Exchanges two items.
    template <typename Item>
    static void Swap(Item& io_first, Item& io_second)
    {
        const Item kept = io_first;
        io_first = io_second;
        io_second = kept;
    }
};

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

#include "ClusterSort.h"

bool ClusterPendingOrder::operator()(const ClusterPendingEntry& in_first, const ClusterPendingEntry& in_second) const
{
    if (in_first.key != in_second.key)
    {
        return in_first.key < in_second.key;
    }
    return in_first.index < in_second.index;
}

ClusterValueOrder::ClusterValueOrder(const float* in_pValues)
    : m_pValues(in_pValues)
{
}

bool ClusterValueOrder::operator()(uint32_t in_first, uint32_t in_second) const
{
    if (m_pValues[in_first] < m_pValues[in_second])
    {
        return true;
    }
    return m_pValues[in_first] == m_pValues[in_second] && in_first < in_second;
}

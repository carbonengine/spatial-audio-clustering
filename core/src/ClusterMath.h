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

#include "ClusterTypes.h"

namespace ClusterConstants
{
const uint32_t kNone = 0xFFFFFFFFu;           ///< Marks a missing slot, node, cluster or partner.
const uint32_t kMaxCapacity = 1u << 24;       ///< Largest number of inputs.
const uint32_t kMinGrowth = 16;               ///< Smallest number of slots to grow by.
const uint32_t kClustersPerSlot = 3;
const size_t kBlockAlignment = 16;
const float kMinRange = 1e-4f;                ///< Closer to the listener than this, an input has no direction.
const float kMaxSmoothing = 0.999999f;
const double kPi = 3.14159265358979323846;
const double kDegreesPerRadian = 57.295779513082320876798;
const double kRadiansPerDegree = 0.017453292519943295769237;
const double kCancelRatio = 1e-6;             ///< Below this share of the total weight, a summed direction counts as cancelled out.
const double kAnyDistance = 1e30;             ///< Larger than any distance between two clusters.
const double kNoCosineLimit = -2.0;           ///< Below every real cosine: no angle limit.
const double kDistanceWeightCap = 1e6;
const double kLeaveRatioCap = 1e6;
const float kBandSlack = 1e-5f;               ///< Margin of the direction Z band in the merge partner search.
const uint64_t kCentredClassBit = 1ull << 32; ///< Merge class bit of clusters of inputs with no direction.
const double kSettleFactor = 4.744 / 3.0;     ///< Makes the offset spring settle 95% within the smoothing time.
const double kOffsetFloor = 1e-9;             ///< Below this squared size, a settling offset snaps to 0.
}

class ClusterMath
{
public:
    template <typename T>
    static T MinOf(T in_a, T in_b)
    {
        if (in_b < in_a)
        {
            return in_b;
        }
        return in_a;
    }

    template <typename T>
    static T MaxOf(T in_a, T in_b)
    {
        if (in_a < in_b)
        {
            return in_b;
        }
        return in_a;
    }

    /// Angle in degrees for a cosine, from 0 to 180.
    static double AngleFromDot(double in_dot);

    /// Cosine of an angle in degrees, or kNoCosineLimit above 180.
    static double CosineLimit(double in_angle);

    /// log2 of a range, with the range raised to at least kMinRange.
    static float LogRange(float in_range);

    static bool IsFiniteFloat(float in_value);
    static bool IsPositiveInfinity(float in_value);
    static bool IsFinitePosition(const ClusterVec3& in_position);

    /// A parameter limited to a range, or the fallback if it is not finite.
    static double ReadParam(float in_value, double in_fallback, double in_low, double in_high);

    /// Between two points given as unit direction and range.
    static double SquaredDistance(float in_firstX, float in_firstY, float in_firstZ, double in_firstRange,
                                  float in_secondX, float in_secondY, float in_secondZ, double in_secondRange);

    static uint32_t NextPowerOfTwo(uint32_t in_value);

    /// In-place heap sort: no memory and no slow worst case. in_order(a, b) returns true if a comes first.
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

    template <typename Item>
    static void Swap(Item& io_first, Item& io_second)
    {
        const Item kept = io_first;
        io_first = io_second;
        io_second = kept;
    }

    static uint32_t FloatBits(float in_value);
};

/// Orders indices by the values they refer to, then by index.
struct ClusterValueOrder
{
    explicit ClusterValueOrder(const float* in_pValues);
    bool operator()(uint32_t in_first, uint32_t in_second) const;

    const float* m_pValues;
};

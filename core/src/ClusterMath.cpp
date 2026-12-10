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

#include "ClusterMath.h"

#include <cmath>
#include <cstring>

using namespace ClusterConstants;

double ClusterMath::AngleFromDot(double in_dot)
{
    if (in_dot >= 1.0)
    {
        return 0.0;
    }
    if (in_dot <= -1.0)
    {
        return 180.0;
    }
    return std::acos(in_dot) * kDegreesPerRadian;
}

double ClusterMath::CosineLimit(double in_angle)
{
    if (in_angle > 180.0)
    {
        return kNoCosineLimit;
    }
    return std::cos(in_angle * kRadiansPerDegree);
}

float ClusterMath::LogRange(float in_range)
{
    return std::log2(MaxOf(in_range, kMinRange));
}

bool ClusterMath::IsFiniteFloat(float in_value)
{
    return (FloatBits(in_value) & 0x7F800000u) != 0x7F800000u;
}

bool ClusterMath::IsPositiveInfinity(float in_value)
{
    return FloatBits(in_value) == 0x7F800000u;
}

bool ClusterMath::IsFinitePosition(const ClusterVec3& in_position)
{
    return IsFiniteFloat(in_position.x) && IsFiniteFloat(in_position.y) && IsFiniteFloat(in_position.z);
}

double ClusterMath::ReadParam(float in_value, double in_fallback, double in_low, double in_high)
{
    if (!IsFiniteFloat(in_value))
    {
        return in_fallback;
    }
    return MinOf(MaxOf(static_cast<double>(in_value), in_low), in_high);
}

double ClusterMath::SquaredDistance(float in_firstX, float in_firstY, float in_firstZ, double in_firstRange,
                                    float in_secondX, float in_secondY, float in_secondZ, double in_secondRange)
{
    const double dx = in_firstX * in_firstRange - in_secondX * in_secondRange;
    const double dy = in_firstY * in_firstRange - in_secondY * in_secondRange;
    const double dz = in_firstZ * in_firstRange - in_secondZ * in_secondRange;
    return dx * dx + dy * dy + dz * dz;
}

uint32_t ClusterMath::NextPowerOfTwo(uint32_t in_value)
{
    uint32_t power = 1;
    while (power < in_value)
    {
        power <<= 1;
    }
    return power;
}

uint32_t ClusterMath::FloatBits(float in_value)
{
    uint32_t bits = 0;
    memcpy(&bits, &in_value, sizeof(bits));
    return bits;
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

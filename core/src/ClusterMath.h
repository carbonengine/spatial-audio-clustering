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

#include "ClusterTypes.h"

/// Scalar and vector helpers of the cluster engine.
class ClusterMath
{
public:
    /// Returns the smaller of two values.
    template <typename T>
    static T MinOf(T in_a, T in_b)
    {
        if (in_b < in_a)
        {
            return in_b;
        }
        return in_a;
    }

    /// Returns the larger of two values.
    template <typename T>
    static T MaxOf(T in_a, T in_b)
    {
        if (in_a < in_b)
        {
            return in_b;
        }
        return in_a;
    }

    /// Returns the angle in degrees for a cosine, from 0 to 180.
    static double AngleFromDot(double in_dot);

    /// Returns the cosine of an angle in degrees, or kNoCosineLimit for angles above 180 degrees.
    static double CosineLimit(double in_angle);

    /// Returns the base 2 logarithm of a range, with the range raised to at least kMinRange.
    static float LogRange(float in_range);

    /// Returns true if a float is neither infinite nor NaN.
    static bool IsFiniteFloat(float in_value);

    /// Returns true if a float is positive infinity.
    static bool IsPositiveInfinity(float in_value);

    /// Returns true if a position has only finite coordinates.
    static bool IsFinitePosition(const ClusterVec3& in_position);

    /// Returns a parameter limited to a range, or a fallback value if it is not finite.
    static double ReadParam(float in_value, double in_fallback, double in_low, double in_high);

    /// Returns the squared distance between two points given as unit direction and range, in double precision.
    static double SquaredDistance(float in_firstX, float in_firstY, float in_firstZ, double in_firstRange,
                                  float in_secondX, float in_secondY, float in_secondZ, double in_secondRange);

    /// Returns the smallest power of two that is not less than a value.
    static uint32_t NextPowerOfTwo(uint32_t in_value);

private:
    /// Returns the bit pattern of a float.
    static uint32_t FloatBits(float in_value);
};

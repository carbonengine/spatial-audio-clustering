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

#include <cstddef>
#include <cstdint>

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

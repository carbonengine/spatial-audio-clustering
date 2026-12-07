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

#include <cstddef>
#include <cstdint>

/// Fixed values shared by the cluster engine classes.
namespace ClusterConstants
{
const uint32_t kNone = 0xFFFFFFFFu;           ///< Marks a missing slot, node, cluster or partner.
const uint32_t kMaxCapacity = 1u << 24;       ///< Largest number of inputs the engine accepts.
const uint32_t kMinGrowth = 16;               ///< Smallest number of slots reserved when the engine grows.
const uint32_t kClustersPerSlot = 3;          ///< Number of clusters reserved for each slot.
const size_t kBlockAlignment = 16;            ///< Alignment in bytes of each array in the memory block.
const float kMinRange = 1e-4f;                ///< Distance from the listener below which an input has no direction.
const float kMaxSmoothing = 0.999999f;        ///< Largest accepted position smoothing coefficient.
const double kPi = 3.14159265358979323846;    ///< Ratio of a circle's circumference to its diameter.
const double kDegreesPerRadian = 57.295779513082320876798;   ///< Degrees in one radian.
const double kRadiansPerDegree = 0.017453292519943295769237; ///< Radians in one degree.
const double kCancelRatio = 1e-6;             ///< Share of the total weight below which a summed direction counts as cancelled out.
const double kAnyDistance = 1e30;             ///< Larger than any distance between two clusters.
const double kNoCosineLimit = -2.0;           ///< Below every real cosine; used when no angle limit applies.
const double kDistanceWeightCap = 1e6;        ///< Largest accepted distance weight.
const double kLeaveRatioCap = 1e6;            ///< Largest accepted leave ratio.
const float kBandSlack = 1e-5f;               ///< Margin added to the direction Z band of the merge partner search.
const uint64_t kCentredClassBit = 1ull << 32; ///< Merge class bit of clusters of inputs with no direction.
const float kPresenceStart = 1e-3f;           ///< Pull of an input in the frame it joins when smoothing is on; above 0 so that a cluster started by several new inputs sits between them.
const float kSmoothingSnap = 1e-3f;           ///< Distance from full pull below which a pull snaps to 1, and share of the remaining pull below which a ghost snaps to 0.
const double kGhostFloor = 1e-12;             ///< Ghost weight below which a ghost snaps to 0.
}

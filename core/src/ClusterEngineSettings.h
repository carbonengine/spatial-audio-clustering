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

/// Parameters of one update, checked and converted for internal use.
struct ClusterEngineSettings
{
    /// Converts the public parameters, replacing values that are not finite or out of range.
    explicit ClusterEngineSettings(const ClusterParams& in_params);

    double joinAngle;              ///< Join angle in degrees.
    double leaveAngle;             ///< Angle in degrees beyond which a home input starts to leave its cluster.
    double cosJoin;                ///< Cosine of the join angle.
    double cosLeave;               ///< Cosine of the leave angle.
    double distanceScale;          ///< Degrees added to the angle per doubling of distance.
    double nearFieldRadius;        ///< Inputs closer to the listener than this distance are excluded; 0 excludes none.
    double maxDistance;            ///< Largest distance between an input and a cluster for the input to join it; 0 means no limit.
    double maxDistanceSq;          ///< Square of maxDistance.
    double leaveDistanceSq;        ///< Square of the distance beyond which a home input starts to leave its cluster; 0 means no limit.
    float fadeStep;                ///< Gain change per frame of a crossfade.
    float positionSmoothing;       ///< Per-frame coefficient of the pull of inputs on reported positions; 0 when smoothing is off.
    uint32_t dwellFrames;          ///< Frames a change must last before a home input leaves or two clusters merge.
    uint32_t excludePriorityAbove; ///< Inputs with a higher priority are excluded.
};

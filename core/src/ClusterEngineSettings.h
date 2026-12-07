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

/// ClusterParams checked and converted for internal use.
struct ClusterEngineSettings
{
    explicit ClusterEngineSettings(const ClusterParams& in_params);

    double joinAngle;
    double leaveAngle;      ///< Beyond this angle a home input starts to leave.
    double cosJoin;
    double cosLeave;
    double distanceScale;   ///< Degrees added to the angle per doubling of distance.
    double nearFieldRadius;
    double maxDistance;
    double maxDistanceSq;
    double leaveDistanceSq; ///< Beyond this squared distance a home input starts to leave; 0 means no limit.
    float fadeStep;         ///< Gain change per frame of a crossfade.
    float positionSmoothing;
    double offsetStiffness; ///< Per-frame stiffness of the spring that settles the reported position.
    double offsetDecay;     ///< exp(-offsetStiffness).
    uint32_t dwellFrames;
    uint32_t excludePriorityAbove;
};

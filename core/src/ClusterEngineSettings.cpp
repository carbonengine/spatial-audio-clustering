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

#include "ClusterEngineSettings.h"

#include "ClusterConstants.h"
#include "ClusterMath.h"

#include <cfloat>

using namespace ClusterConstants;

ClusterEngineSettings::ClusterEngineSettings(const ClusterParams& in_params)
{
    const double leaveRatio = ClusterMath::ReadParam(in_params.leaveRatio, 1.0, 1.0, kLeaveRatioCap);
    const double distanceWeight = ClusterMath::ReadParam(in_params.distanceWeight, 0.0, 0.0, kDistanceWeightCap);

    joinAngle = ClusterMath::ReadParam(in_params.joinAngle, 0.0, 0.0, 180.0);
    leaveAngle = joinAngle * leaveRatio;
    cosJoin = ClusterMath::CosineLimit(joinAngle);
    cosLeave = ClusterMath::CosineLimit(leaveAngle);
    distanceScale = distanceWeight * joinAngle;

    if (ClusterMath::IsPositiveInfinity(in_params.nearFieldRadius))
    {
        nearFieldRadius = DBL_MAX;
    }
    else
    {
        nearFieldRadius = ClusterMath::ReadParam(in_params.nearFieldRadius, 0.0, 0.0, FLT_MAX);
    }

    maxDistance = ClusterMath::ReadParam(in_params.maxDistance, 0.0, 0.0, FLT_MAX);
    maxDistanceSq = maxDistance * maxDistance;
    leaveDistanceSq = maxDistance * leaveRatio * maxDistance * leaveRatio;

    fadeStep = 1.f / static_cast<float>(ClusterMath::MaxOf(in_params.crossfadeFrames, 1u));
    positionSmoothing = static_cast<float>(ClusterMath::ReadParam(in_params.positionSmoothing, 0.0, 0.0, kMaxSmoothing));
    dwellFrames = in_params.dwellFrames;
    excludePriorityAbove = in_params.excludePriorityAbove;
}

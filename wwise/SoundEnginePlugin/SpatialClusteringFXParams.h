/*******************************************************************************
The content of this file includes portions of the AUDIOKINETIC Wwise Technology
released in source code form as part of the SDK installer package.

Commercial License Usage

Licensees holding valid commercial licenses to the AUDIOKINETIC Wwise Technology
may use this file in accordance with the end user license agreement provided
with the software or, alternatively, in accordance with the terms contained in a
written agreement between you and Audiokinetic Inc.

Apache License Usage

Alternatively, this file may be used under the Apache License, Version 2.0 (the
"Apache License"); you may not use this file except in compliance with the
Apache License. You may obtain a copy of the Apache License at
http://www.apache.org/licenses/LICENSE-2.0.

Unless required by applicable law or agreed to in writing, software distributed
under the Apache License is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES
OR CONDITIONS OF ANY KIND, either express or implied. See the Apache License for
the specific language governing permissions and limitations under the License.

  Copyright (c) 2023 Audiokinetic Inc.
*******************************************************************************/

#ifndef SpatialClusteringFXParams_H
#define SpatialClusteringFXParams_H

#include <AK/SoundEngine/Common/IAkPlugin.h>
#include <AK/Plugin/PluginServices/AkFXParameterChangeHandler.h>

/// IDs match AudioEnginePropertyID in the xml and follow the order of the parameter block.
static const AkPluginParamID PARAM_CLUSTER_WIDTH_ID = 0;
static const AkPluginParamID PARAM_RETIRED_OBJECT_LIMIT_ID = 1; ///< Removed in 4.0.0. Never reuse: old banks still set it.
static const AkPluginParamID PARAM_PRIORITY_THRESHOLD_ID = 2;
static const AkPluginParamID PARAM_PROXIMITY_RADIUS_ID = 3;
static const AkPluginParamID PARAM_HOLD_TIME_ID = 4;
static const AkPluginParamID PARAM_CROSSFADE_TIME_ID = 5;
static const AkPluginParamID PARAM_DISTANCE_SENSITIVITY_ID = 6;
static const AkPluginParamID PARAM_CLUSTER_SPREAD_ID = 7;
static const AkPluginParamID PARAM_MAX_DISTANCE_ID = 8;
static const AkPluginParamID PARAM_SMOOTHING_TIME_ID = 9;
static const AkUInt32 NUM_PARAMS = 10;                          ///< Includes the retired ID.

static const AkReal32 PARAM_CLUSTER_WIDTH_MAX = 15.f;         ///< Degrees.
static const AkReal32 PARAM_MAX_DISTANCE_MAX = 1000000.f;     ///< Game units.
static const AkReal32 PARAM_SMOOTHING_TIME_MAX = 2000.f;      ///< Milliseconds.
static const AkReal32 PARAM_HOLD_TIME_MAX = 5000.f;           ///< Milliseconds.
static const AkReal32 PARAM_CROSSFADE_TIME_MAX = 1000.f;      ///< Milliseconds.
static const AkReal32 PARAM_PROXIMITY_RADIUS_MAX = 1000000.f; ///< Game units.
static const AkInt32 PARAM_PRIORITY_MAX = 100;                ///< Also the largest Priority Threshold.

/// Size in bytes of the parameter block in banks.
static const AkUInt32 PARAMS_BLOCK_SIZE = 8 * sizeof(AkReal32) + 1 * sizeof(AkInt32);
/// 3.1.0 blocks also have the Object Limit after the Cluster Width.
static const AkUInt32 PARAMS_BLOCK_SIZE_3_1 = 8 * sizeof(AkReal32) + 2 * sizeof(AkInt32);
/// 3.0.0 blocks have the Object Limit, but no Max Distance and Smoothing Time.
static const AkUInt32 PARAMS_BLOCK_SIZE_3_0 = 6 * sizeof(AkReal32) + 2 * sizeof(AkInt32);

/// Parameters of the effect. RTPCs can drive all of them.
struct SpatialClusteringRTPCParams
{
    AkReal32 clusterWidth;        ///< Degrees.
    AkInt32 priorityThreshold;    ///< Inputs with a higher priority are never merged.
    AkReal32 proximityRadius;     ///< Game units. Closer inputs are never merged.
    AkReal32 holdTime;            ///< Milliseconds a change must last before an input leaves or clusters merge.
    AkReal32 crossfadeTime;       ///< Milliseconds.
    AkReal32 distanceSensitivity; ///< How much a difference in distance counts against the cluster width.
    AkReal32 clusterSpread;       ///< Share of a cluster's angular size used as its minimum spread.
    AkReal32 maxDistance;         ///< Game units. 0 means no limit.
    AkReal32 smoothingTime;       ///< Milliseconds.
};

struct SpatialClusteringFXParams
    : public AK::IAkPluginParam
{
    SpatialClusteringFXParams();
    SpatialClusteringFXParams(const SpatialClusteringFXParams& in_rParams);
    ~SpatialClusteringFXParams();
    IAkPluginParam* Clone(AK::IAkPluginMemAlloc* in_pAllocator) override;
    AKRESULT Init(AK::IAkPluginMemAlloc* in_pAllocator, const void* in_pParamsBlock, AkUInt32 in_ulBlockSize) override;
    AKRESULT Term(AK::IAkPluginMemAlloc* in_pAllocator) override;
    AKRESULT SetParamsBlock(const void* in_pParamsBlock, AkUInt32 in_ulBlockSize) override;
    AKRESULT SetParam(AkPluginParamID in_paramID, const void* in_pValue, AkUInt32 in_ulParamSize) override;

    AK::AkFXParameterChangeHandler<NUM_PARAMS> m_paramChangeHandler;

    SpatialClusteringRTPCParams RTPC;
};

#endif // SpatialClusteringFXParams_H

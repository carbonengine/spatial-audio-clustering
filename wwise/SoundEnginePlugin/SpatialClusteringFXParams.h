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

// Add parameters IDs here, those IDs should map to the AudioEnginePropertyID
// attributes in the xml property definition. They follow the order of the
// parameter block. Max Distance and Smoothing Time were added in 3.1.0 at the
// end of the block and the Object Limit was removed in 4.0.0, so banks from
// 3.0.0 and 3.1.0 still load.
/// ID of the cluster width parameter.
static const AkPluginParamID PARAM_CLUSTER_WIDTH_ID = 0;
/// ID of the Object Limit, removed in 4.0.0. Never reuse it: RTPCs in banks from 3.0.0 and 3.1.0 still set it.
static const AkPluginParamID PARAM_RETIRED_OBJECT_LIMIT_ID = 1;
/// ID of the priority threshold parameter.
static const AkPluginParamID PARAM_PRIORITY_THRESHOLD_ID = 2;
/// ID of the proximity radius parameter.
static const AkPluginParamID PARAM_PROXIMITY_RADIUS_ID = 3;
/// ID of the hold time parameter.
static const AkPluginParamID PARAM_HOLD_TIME_ID = 4;
/// ID of the crossfade time parameter.
static const AkPluginParamID PARAM_CROSSFADE_TIME_ID = 5;
/// ID of the distance sensitivity parameter.
static const AkPluginParamID PARAM_DISTANCE_SENSITIVITY_ID = 6;
/// ID of the cluster spread parameter.
static const AkPluginParamID PARAM_CLUSTER_SPREAD_ID = 7;
/// ID of the max distance parameter.
static const AkPluginParamID PARAM_MAX_DISTANCE_ID = 8;
/// ID of the smoothing time parameter.
static const AkPluginParamID PARAM_SMOOTHING_TIME_ID = 9;
/// Number of parameter IDs, the retired ID 1 included.
static const AkUInt32 NUM_PARAMS = 10;

/// Largest cluster width in degrees.
static const AkReal32 PARAM_CLUSTER_WIDTH_MAX = 15.f;
/// Largest max distance in game units.
static const AkReal32 PARAM_MAX_DISTANCE_MAX = 1000000.f;
/// Largest smoothing time in milliseconds.
static const AkReal32 PARAM_SMOOTHING_TIME_MAX = 2000.f;
/// Largest hold time in milliseconds.
static const AkReal32 PARAM_HOLD_TIME_MAX = 5000.f;
/// Largest crossfade time in milliseconds.
static const AkReal32 PARAM_CROSSFADE_TIME_MAX = 1000.f;
/// Largest proximity radius in game units.
static const AkReal32 PARAM_PROXIMITY_RADIUS_MAX = 1000000.f;
/// Largest playback priority, which is also the largest Priority Threshold value.
static const AkInt32 PARAM_PRIORITY_MAX = 100;

/// Size in bytes of the parameter block that the authoring plug-in writes to banks.
static const AkUInt32 PARAMS_BLOCK_SIZE = 8 * sizeof(AkReal32) + 1 * sizeof(AkInt32);
/// Size in bytes of the parameter block of 3.1.0, which has the Object Limit after the Cluster Width.
static const AkUInt32 PARAMS_BLOCK_SIZE_3_1 = 8 * sizeof(AkReal32) + 2 * sizeof(AkInt32);
/// Size in bytes of the parameter block of 3.0.0, which has the Object Limit too but no Max Distance and Smoothing Time.
static const AkUInt32 PARAMS_BLOCK_SIZE_3_0 = 6 * sizeof(AkReal32) + 2 * sizeof(AkInt32);

/** @brief Parameters of the effect, all of which RTPCs can drive. */
struct SpatialClusteringRTPCParams
{
    AkReal32 clusterWidth;        ///< Angle in degrees under which an input may join a cluster.
    AkInt32 priorityThreshold;    ///< Inputs with a higher priority are never merged.
    AkReal32 proximityRadius;     ///< Inputs closer to the listener than this distance in game units are never merged.
    AkReal32 holdTime;            ///< Time in milliseconds a change must last before an input leaves its cluster or two clusters merge.
    AkReal32 crossfadeTime;       ///< Time in milliseconds over which a moving input fades between clusters.
    AkReal32 distanceSensitivity; ///< How much a difference in distance counts against the cluster width.
    AkReal32 clusterSpread;       ///< Share of the cluster's angular size used as its minimum spread.
    AkReal32 maxDistance;         ///< Largest distance in game units between an input and its cluster; 0 means no limit.
    AkReal32 smoothingTime;       ///< Time in milliseconds over which an input's pull on its cluster's position fades in and out.
};

/** @brief Parameter node of the Spatial Clustering effect. */
struct SpatialClusteringFXParams
    : public AK::IAkPluginParam
{
    /** @brief Creates a parameter node with default values. */
    SpatialClusteringFXParams();

    /** @brief Creates a copy of another parameter node. */
    SpatialClusteringFXParams(const SpatialClusteringFXParams& in_rParams);

    /** @brief Destroys the parameter node. */
    ~SpatialClusteringFXParams();

    /// Create a duplicate of the parameter node instance in its current state.
    IAkPluginParam* Clone(AK::IAkPluginMemAlloc* in_pAllocator) override;

    /// Initialize the plug-in parameter node interface.
    /// Initializes the internal parameter structure to default values or with the provided parameter block if it is valid.
    AKRESULT Init(AK::IAkPluginMemAlloc* in_pAllocator, const void* in_pParamsBlock, AkUInt32 in_ulBlockSize) override;

    /// Called by the sound engine when a parameter node is terminated.
    AKRESULT Term(AK::IAkPluginMemAlloc* in_pAllocator) override;

    /// Set all plug-in parameters at once using a parameter block.
    AKRESULT SetParamsBlock(const void* in_pParamsBlock, AkUInt32 in_ulBlockSize) override;

    /// Update a single parameter at a time and perform the necessary actions on the parameter changes.
    AKRESULT SetParam(AkPluginParamID in_paramID, const void* in_pValue, AkUInt32 in_ulParamSize) override;

    AK::AkFXParameterChangeHandler<NUM_PARAMS> m_paramChangeHandler; ///< Tracks which parameters changed since the effect last read them.

    SpatialClusteringRTPCParams RTPC; ///< Parameters that RTPCs can drive.
};

#endif // SpatialClusteringFXParams_H

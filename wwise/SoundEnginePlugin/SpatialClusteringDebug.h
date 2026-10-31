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

#ifndef SpatialClusteringDebug_H
#define SpatialClusteringDebug_H

#ifdef SPATIAL_CLUSTERING_DEBUG

#include "ClusterEngine.h"

#include <AK/SoundEngine/Common/AkTypes.h>

/**
 * @brief Receives the inputs and the cluster engine report of one frame, for debug views.
 * @details Every Spatial Clustering instance calls it on the audio thread at the end of Execute,
 * after the engine update. The pointers are only valid during the call.
 */
typedef void (*SpatialClusteringDebugObserver)(
    const void* in_pInstance,
    const ClusterInput* in_pInputs,
    AkUInt32 in_uNumInputs,
    const ClusterEngine& in_engine,
    void* in_pCookie);

/**
 * @brief Sets the observer that every Spatial Clustering instance calls, or removes it with nullptr.
 * @details A call that is already running can still use the previous cookie, so keep the cookie
 * alive for one more audio frame after removing the observer.
 */
void SetSpatialClusteringDebugObserver(SpatialClusteringDebugObserver in_pObserver, void* in_pCookie);

/**
 * @brief Makes every instance weight its inputs by loudness, as 3.0.0 did, or restores counting each input once.
 * @details For comparing the two weightings in debug views. Builds without SPATIAL_CLUSTERING_DEBUG always count each input once.
 */
void SetSpatialClusteringDebugLoudnessWeighting(bool in_bLoudnessWeighting);

#endif // SPATIAL_CLUSTERING_DEBUG

#endif // SpatialClusteringDebug_H

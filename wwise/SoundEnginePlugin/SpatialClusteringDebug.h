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

/// Receives the inputs and the engine report of one frame. Called on the audio thread at the end of
/// Execute; the pointers are valid only during the call.
typedef void (*SpatialClusteringDebugObserver)(
    const void* in_pInstance,
    const ClusterInput* in_pInputs,
    AkUInt32 in_uNumInputs,
    const ClusterEngine& in_engine,
    void* in_pCookie);

/// Sets the observer every instance calls; nullptr removes it. Keep the cookie alive for one more
/// audio frame after removing it, since a running call can still use it.
void SetSpatialClusteringDebugObserver(SpatialClusteringDebugObserver in_pObserver, void* in_pCookie);

#endif // SPATIAL_CLUSTERING_DEBUG

#endif // SpatialClusteringDebug_H

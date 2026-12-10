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

#ifndef SpatialClusteringFX_H
#define SpatialClusteringFX_H

#include "ClusterEngine.h"
#include "SpatialClusteringFXParams.h"

#include <AK/SoundEngine/Common/AkAudioObject.h>
#include <AK/SoundEngine/Common/IAkPluginHashTable.h>
#include <AK/Tools/Common/AkArray.h>
#include <AK/Tools/Common/AkMonitorError.h>

/// Lets the cluster engine allocate through the Wwise plug-in allocator.
class SpatialClusteringAllocator final : public ClusterAllocator
{
public:
    SpatialClusteringAllocator();
    void Init(AK::IAkPluginMemAlloc* in_pAllocator);
    void* Alloc(size_t in_size) override;
    void Free(void* in_pBlock) override;

private:
    AK::IAkPluginMemAlloc* m_pAllocator;
};

/// Out-of-place object effect: mixes clusterable inputs into cluster outputs and passes the rest through.
class SpatialClusteringFX
    : public AK::IAkOutOfPlaceObjectPlugin
{
public:
    SpatialClusteringFX();
    ~SpatialClusteringFX();
    AKRESULT Init(AK::IAkPluginMemAlloc* in_pAllocator, AK::IAkEffectPluginContext* in_pContext, AK::IAkPluginParam* in_pParams, AkAudioFormat& io_rFormat) override;
    AKRESULT Term(AK::IAkPluginMemAlloc* in_pAllocator) override;
    AKRESULT Reset() override;
    AKRESULT GetPluginInfo(AkPluginInfo& out_rPluginInfo) override;
    void Execute(const AkAudioObjects& in_objects, const AkAudioObjects& out_objects) override;

private:
    template <typename T>
    using PluginArray = AkArray<T, const T&, AkPluginArrayAllocator>;

    /// Output object that carries one passthrough input.
    struct PassthroughEntry
    {
        AkAudioObjectID outputKey;
        AkUInt32 channelConfig; ///< Serialized.
        AkUInt32 lastFrame;     ///< Frame in which the output was last written.
    };

    /// Output object that carries one cluster.
    struct ClusterEntry
    {
        AkAudioObjectID outputKey;
        AkUInt32 lastFrame; ///< Frame in which the output was last written.
    };

    /// Output object to create in this frame.
    struct OutputRequest
    {
        AkUInt32 channelConfig; ///< Serialized.
        AkUInt32 source;        ///< Input index for a passthrough, cluster index for a cluster.
        bool isCluster;
        bool done;
    };

    /// Monitor messages; each kind is rate-limited on its own.
    enum MessageKind : AkUInt32
    {
        MessageKind_CreateFailed,
        MessageKind_OutOfMemory,
        MessageKind_Count
    };

    /// Leaves the effect ready for another Init.
    void ReleaseMemory();

    /// Recomputes the engine settings when a parameter or the buffer length changes. The smoothing
    /// coefficient is exp(-3 * frame time / Smoothing Time), which settles 95% within the Smoothing Time.
    void UpdateClusterParams(AkUInt16 in_uMaxFrames);

    /// Returns false if memory ran out.
    bool PrepareInputs(const AkAudioObjects& in_objects);

    /// Creates output objects for new passthrough inputs and new clusters. Returns how many.
    AkUInt32 CreateOutputs(const AkAudioObjects& in_objects);

    bool AddRequest(AkUInt32 in_uChannelConfig, AkUInt32 in_uSource, bool in_bIsCluster);
    void RegisterOutput(const AkAudioObjects& in_objects, const OutputRequest& in_request, AkAudioObject* in_pObject);

    /// Returns false if memory ran out.
    bool FetchOutputs(AkUInt32 in_uExpected);

    /// Maps output key to output index. Returns false if memory ran out.
    bool BuildOutputIndex();

    /// Returns kInvalidIndex if the output is missing.
    AkUInt32 FindOutput(AkAudioObjectID in_key) const;

    void ProcessPassthroughs(const AkAudioObjects& in_objects);

    /// Mixes the clusters into their outputs and sets their metadata. A cluster with a single input also
    /// takes the cluster position, so a cluster left with one input glides instead of jumping.
    void ProcessClusters(const AkAudioObjects& in_objects);

    /// Writes an empty last frame to every output not written in this frame, so the sound engine destroys it.
    void ReleaseUnwrittenOutputs();

    void QueuePriority(AkAudioObject* in_pObject, AkPriority in_priority);
    void ApplyPriorities();

    /// Forgets outputs not written in this frame.
    void RemoveStaleEntries();

    /// Fetches all outputs and keeps them alive with silence.
    void KeepOutputsSilent(AkUInt32 in_uExpected);

    void SilenceOutputs();
    void PostRateLimitedMessage(MessageKind in_kind, const char* in_szMessage, AK::Monitor::ErrorLevel in_level);

    static constexpr AkUInt32 kInvalidIndex = 0xFFFFFFFF;

    SpatialClusteringFXParams* m_pParams;
    AK::IAkPluginMemAlloc* m_pAllocator;
    AK::IAkEffectPluginContext* m_pContext;
    AK::IAkPluginServiceAudioObjectPriority* m_pPriorityService;
    AK::IAkPluginServiceHashTable* m_pHashTableService;

    SpatialClusteringAllocator m_engineAllocator;
    ClusterEngine m_engine;
    bool m_bEngineInitialized;
    ClusterParams m_clusterParams;
    AkReal32 m_fClusterSpread;   ///< Share of a cluster's angular size used as its minimum spread.
    AkUInt32 m_uSampleRate;
    AkUInt16 m_uParamsMaxFrames; ///< Buffer length the engine settings were computed for.
    AkUInt32 m_uMessageInterval; ///< Frames between two messages of the same kind.
    AkUInt32 m_uFrame;
    AkUInt32 m_uNumOutputs;

    AkUInt32 m_aMessageFrames[MessageKind_Count]; ///< Frame in which each kind was last posted.
    bool m_aMessagePosted[MessageKind_Count];

    PluginArray<ClusterInput> m_inputs;
    PluginArray<AkPriority> m_inputPriorities;
    PluginArray<OutputRequest> m_requests;
    PluginArray<AkAudioObject*> m_newObjects; ///< Returned by one call to CreateOutputObjects.
    PluginArray<AkAudioObject*> m_outputObjects;
    PluginArray<AkAudioBuffer*> m_outputBuffers;
    PluginArray<AkUInt32> m_clusterOutputs;   ///< Output index of each reported cluster.
    PluginArray<AkUInt16> m_clusterValidFrames;
    PluginArray<AkUInt8> m_clusterHasData;    ///< Nonzero if an input of the cluster has not ended.
    PluginArray<AkUInt8> m_outputWritten;     ///< Nonzero for each output written in this frame.
    PluginArray<AkAudioObject*> m_priorityObjects;
    PluginArray<AkPriority> m_priorityValues;

    AK::AkHashTable<AkUInt64, PassthroughEntry> m_passthroughs; ///< By input key.
    AK::AkHashTable<AkUInt64, ClusterEntry> m_clusters;         ///< By cluster ID.
    AK::AkHashTable<AkUInt64, AkUInt32> m_outputIndices;        ///< Output index by output key.
};

#endif // SpatialClusteringFX_H

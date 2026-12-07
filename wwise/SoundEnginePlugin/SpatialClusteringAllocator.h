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

#include "ClusterAllocator.h"

#include <AK/SoundEngine/Common/IAkPlugin.h>

/// Cluster engine allocator that allocates through the Wwise plug-in allocator.
class SpatialClusteringAllocator final : public ClusterAllocator
{
public:
    SpatialClusteringAllocator();

    /// Sets the Wwise plug-in allocator to allocate through.
    void Init(AK::IAkPluginMemAlloc* in_pAllocator);

    /// Allocates a block of memory, or returns nullptr.
    void* Alloc(size_t in_size) override;

    /// Frees a block returned by Alloc.
    void Free(void* in_pBlock) override;

private:
    AK::IAkPluginMemAlloc* m_pAllocator; ///< Wwise plug-in allocator.
};

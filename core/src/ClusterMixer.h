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

#include <cstdint>

/// Mixes the audio of an input into the buffer of a cluster.
class ClusterMixer
{
public:
    /// Adds one channel to another with a gain that goes linearly from in_gainStart at the first frame
    /// towards in_gainEnd, which it would reach one frame after the last. Constant gains, which is what
    /// every input that is not crossfading has, take a shorter path with the same result.
    static void MixRamp(const float* in_pInput, float* io_pOutput, uint32_t in_frames, float in_gainStart, float in_gainEnd);

private:
    /// Adds one channel to another.
    static void Add(const float* in_pInput, float* io_pOutput, uint32_t in_frames);

    /// Adds one channel to another with a constant gain.
    static void AddScaled(const float* in_pInput, float* io_pOutput, uint32_t in_frames, float in_gain);
};

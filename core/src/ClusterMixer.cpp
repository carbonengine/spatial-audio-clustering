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

#include "ClusterMixer.h"

void ClusterMixer::MixRamp(const float* in_pInput, float* io_pOutput, uint32_t in_frames, float in_gainStart, float in_gainEnd)
{
    if (in_frames == 0)
    {
        return;
    }
    if (in_gainStart == in_gainEnd)
    {
        if (in_gainStart == 1.f)
        {
            Add(in_pInput, io_pOutput, in_frames);
        }
        else if (in_gainStart != 0.f)
        {
            AddScaled(in_pInput, io_pOutput, in_frames, in_gainStart);
        }
        return;
    }

    const float step = (in_gainEnd - in_gainStart) / static_cast<float>(in_frames);
    for (uint32_t frame = 0; frame < in_frames; ++frame)
    {
        io_pOutput[frame] += in_pInput[frame] * (in_gainStart + step * static_cast<float>(frame));
    }
}

void ClusterMixer::Add(const float* in_pInput, float* io_pOutput, uint32_t in_frames)
{
    for (uint32_t frame = 0; frame < in_frames; ++frame)
    {
        io_pOutput[frame] += in_pInput[frame];
    }
}

void ClusterMixer::AddScaled(const float* in_pInput, float* io_pOutput, uint32_t in_frames, float in_gain)
{
    for (uint32_t frame = 0; frame < in_frames; ++frame)
    {
        io_pOutput[frame] += in_pInput[frame] * in_gain;
    }
}

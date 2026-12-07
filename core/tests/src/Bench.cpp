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

#include "FrameAnalysis.h"
#include "Modes.h"
#include "Scenarios.h"
#include "ShakeAnalysis.h"

#include "ClusterMixer.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
/** @brief Parameter variant the benchmark runs. */
struct BenchConfig
{
    const char* name;     ///< Label printed in the table.
    float distanceWeight;   ///< Value of distanceWeight.
    double smoothingMillis; ///< Smoothing time in milliseconds, or 0 for none.
    float maxDistance;      ///< Value of maxDistance.
};

/** @brief Measurements of one benchmark run. */
struct BenchResult
{
    double firstMicros = 0.0;  ///< Time of the first update, where every input is new.
    TimingSummary timing;      ///< Times of the measured updates.
    double meanClusters = 0.0; ///< Mean number of reported clusters.
    uint32_t maxClusters = 0;  ///< Largest number of reported clusters.
    uint64_t moves = 0;        ///< Existing inputs that started fading into another cluster.
    double frameSeconds = 0.0; ///< Frame length of the scenario in seconds.
    bool failed = false;       ///< True if an update failed.
};

/** @brief Runs the benchmark scenario for one input count and parameter variant. */
BenchResult RunOne(uint32_t in_inputs, const BenchConfig& in_config, uint32_t in_seed, int in_warmup, int in_frames)
{
    Scenario scenario;
    BuildBenchScenario(in_inputs, in_seed, in_warmup + in_frames, scenario);
    scenario.params.distanceWeight = in_config.distanceWeight;
    scenario.params.positionSmoothing = SmoothingCoefficient(in_config.smoothingMillis, scenario.frameSeconds);
    scenario.params.maxDistance = in_config.maxDistance;

    CountingAllocator allocator;
    ClusterEngine engine;
    engine.Init(&allocator, in_inputs);
    ScenarioPlayer player(scenario, in_seed ^ 0x0BADu, true);
    FrameTracker tracker;
    FrameView view;
    std::vector<double> times;
    times.reserve(static_cast<size_t>(in_frames));
    BenchResult result;
    result.frameSeconds = scenario.frameSeconds;
    double clusterSum = 0.0;

    for (int frame = 0; frame < in_warmup + in_frames; ++frame)
    {
        const std::vector<ClusterInput>& inputs = player.NextFrame();
        const auto start = std::chrono::steady_clock::now();
        const bool updated = engine.Update(inputs.data(), static_cast<uint32_t>(inputs.size()), player.GetParams());
        const auto stop = std::chrono::steady_clock::now();
        if (!updated)
        {
            result.failed = true;
            break;
        }
        const double micros = std::chrono::duration<double, std::micro>(stop - start).count();
        if (frame == 0)
        {
            result.firstMicros = micros;
        }
        if (frame < in_warmup)
        {
            continue;
        }
        times.push_back(micros);
        CaptureFrame(engine, inputs, updated, view);
        const FrameMetrics metrics = tracker.Observe(frame, view, micros);
        clusterSum += metrics.clusters;
        result.maxClusters = std::max(result.maxClusters, metrics.clusters);
        result.moves += metrics.moves;
    }
    engine.Term();
    if (times.empty())
    {
        return result;
    }
    result.timing = SummarizeTimings(times);
    result.meanClusters = clusterSum / static_cast<double>(times.size());
    return result;
}

/** @brief Adds one channel to another with a per-sample ramp, as the plug-in did before ClusterMixer. */
void MixPlainRamp(const float* in_pInput, float* io_pOutput, uint32_t in_frames, float in_gainStart, float in_gainEnd)
{
    const float step = (in_gainEnd - in_gainStart) / static_cast<float>(in_frames);
    for (uint32_t frame = 0; frame < in_frames; ++frame)
    {
        io_pOutput[frame] += in_pInput[frame] * (in_gainStart + step * static_cast<float>(frame));
    }
}

/** @brief Returns the mean time in microseconds to mix the given number of inputs into one output. */
template <typename Mix>
double TimeMix(uint32_t in_inputs, uint32_t in_frames, float in_gainStart, float in_gainEnd, Mix in_mix)
{
    std::vector<float> input(static_cast<size_t>(in_inputs) * in_frames, 0.25f);
    std::vector<float> output(in_frames, 0.f);
    const int rounds = 200;
    const auto start = std::chrono::steady_clock::now();
    for (int round = 0; round < rounds; ++round)
    {
        for (uint32_t index = 0; index < in_inputs; ++index)
        {
            in_mix(&input[static_cast<size_t>(index) * in_frames], output.data(), in_frames, in_gainStart, in_gainEnd);
        }
    }
    const auto stop = std::chrono::steady_clock::now();
    volatile float keep = output[0];
    (void)keep;
    return std::chrono::duration<double, std::micro>(stop - start).count() / rounds;
}

/** @brief Prints the time to mix inputs into a cluster with the plain ramp and with ClusterMixer. */
void RunMixBench()
{
    const uint32_t frames = 512;
    std::printf("\ntime in microseconds to mix inputs of %u frames into one cluster\n\n", frames);
    std::printf("%-20s %6s %12s %12s\n", "gain", "inputs", "plain ramp", "ClusterMixer");
    const float gains[][2] = {{1.f, 1.f}, {0.7071f, 0.7071f}, {0.f, 1.f}};
    const char* names[] = {"steady 1", "steady 0.71", "crossfade"};
    for (int gain = 0; gain < 3; ++gain)
    {
        for (uint32_t inputs : {64u, 256u, 1024u})
        {
            const double plain = TimeMix(inputs, frames, gains[gain][0], gains[gain][1], MixPlainRamp);
            const double mixer = TimeMix(inputs, frames, gains[gain][0], gains[gain][1], ClusterMixer::MixRamp);
            std::printf("%-20s %6u %12.2f %12.2f\n", names[gain], inputs, plain, mixer);
        }
    }
}
}

int RunBench(const std::vector<std::string>& in_args)
{
    uint32_t frames = 2000;
    uint32_t warmup = 200;
    uint32_t seed = 4242;
    for (size_t index = 0; index < in_args.size(); ++index)
    {
        const std::string& arg = in_args[index];
        const bool hasValue = index + 1 < in_args.size();
        bool valid = false;
        if (arg == "--frames" && hasValue)
        {
            valid = ParseNumber(in_args[++index], frames) && frames > 0;
        }
        else if (arg == "--warmup" && hasValue)
        {
            valid = ParseNumber(in_args[++index], warmup);
        }
        else if (arg == "--seed" && hasValue)
        {
            valid = ParseNumber(in_args[++index], seed);
        }
        if (!valid)
        {
            std::printf("bad argument '%s'\n", arg.c_str());
            return 2;
        }
    }

    const BenchConfig configs[] = {
        {"default", 0.f, 0.0, 0.f},
        {"distance0.5", 0.5f, 0.0, 0.f},
        {"smoothing250", 0.f, 250.0, 0.f},
        {"smoothing+maxdist", 0.f, 250.0, 100.f},
    };
    const uint32_t sizes[] = {64, 128, 256, 512, 1024};

    std::printf("seed %u, warmup %u frames, measured %u frames, input order shuffled every frame\n", seed, warmup, frames);
    std::printf("time per Update in microseconds; 'first' is the first frame where every input is new\n\n");
    std::printf("%-20s %6s %9s %9s %9s %9s %9s %10s %8s %10s\n", "config", "inputs", "first", "mean", "p50", "p99", "max",
                "clusters", "max_cl", "moves/s");
    bool failed = false;
    for (const BenchConfig& config : configs)
    {
        for (uint32_t size : sizes)
        {
            const BenchResult result = RunOne(size, config, seed, static_cast<int>(warmup), static_cast<int>(frames));
            if (result.failed)
            {
                std::printf("%-20s %6u Update failed\n", config.name, size);
                failed = true;
                continue;
            }
            const double seconds = static_cast<double>(frames) * result.frameSeconds;
            std::printf("%-20s %6u %9.2f %9.2f %9.2f %9.2f %9.2f %10.1f %8u %10.1f\n", config.name, size, result.firstMicros,
                        result.timing.mean, result.timing.p50, result.timing.p99, result.timing.max, result.meanClusters,
                        result.maxClusters, static_cast<double>(result.moves) / seconds);
        }
    }

    RunMixBench();
    return failed ? 1 : 0;
}

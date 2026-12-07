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

#include "ShakeAnalysis.h"

#include "Modes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

ShakeSummary::ShakeSummary()
    : excessPerSecond(0.0)
    , worstStep(0.0)
    , stepsOverOneDegree(0.0)
    , worstRadiusStep(0.0)
    , representativeSwitchesPerSecond(0.0)
    , movesPerSecond(0.0)
    , meanError(0.0)
    , meanClusters(0.0)
{
}

ShakeTracker::ShakeTracker()
    : m_excessSum(0.0)
    , m_worstStep(0.0)
    , m_worstRadiusStep(0.0)
    , m_errorSum(0.0)
    , m_errorWeight(0.0)
    , m_clusterFrames(0)
    , m_stepsOverOneDegree(0)
    , m_representativeSwitches(0)
    , m_moves(0)
    , m_clusterSum(0)
    , m_frames(0)
{
}

void ShakeTracker::Observe(const FrameView& in_view)
{
    const size_t clusterCount = in_view.clusters.size();
    std::vector<double> fastestInput(clusterCount, 0.0);
    std::unordered_map<uint64_t, uint32_t> homes;

    for (const ClusterContribution& contribution : in_view.contributions)
    {
        const ClusterInput& input = in_view.inputs[contribution.input];
        const ClusterInfo& cluster = in_view.clusters[contribution.cluster];

        const auto previous = m_previousInputs.find(input.key);
        if (previous != m_previousInputs.end())
        {
            const double step = AngleBetween(previous->second, input.position);
            fastestInput[contribution.cluster] = std::max(fastestInput[contribution.cluster], step);
        }

        if (contribution.gainEnd > 0.f && LengthOf(input.position) > 1e-3 && LengthOf(cluster.position) > 1e-3)
        {
            m_errorSum += contribution.gainEnd * AngleBetween(input.position, cluster.position);
            m_errorWeight += contribution.gainEnd;
        }
        if (contribution.gainEnd >= contribution.gainStart && contribution.gainEnd > 0.f)
        {
            homes[input.key] = cluster.id;
        }
    }

    for (const auto& home : homes)
    {
        const auto previous = m_previousHomes.find(home.first);
        if (previous != m_previousHomes.end() && previous->second != home.second)
        {
            ++m_moves;
        }
    }

    std::unordered_map<uint32_t, ClusterMemory> clusters;
    for (size_t index = 0; index < clusterCount; ++index)
    {
        const ClusterInfo& cluster = in_view.clusters[index];
        ClusterMemory memory;
        memory.position = cluster.position;
        memory.angularRadius = cluster.angularRadius;
        memory.representativeKey = in_view.inputs[cluster.representative].key;
        clusters[cluster.id] = memory;

        const auto previous = m_previousClusters.find(cluster.id);
        if (cluster.isNew || previous == m_previousClusters.end())
        {
            continue;
        }
        const double step = AngleBetween(previous->second.position, cluster.position);
        const double excess = std::max(0.0, step - fastestInput[index]);
        m_excessSum += excess;
        m_worstStep = std::max(m_worstStep, excess);
        if (excess > 1.0)
        {
            ++m_stepsOverOneDegree;
        }
        const double radiusStep = std::fabs(static_cast<double>(cluster.angularRadius) - previous->second.angularRadius);
        m_worstRadiusStep = std::max(m_worstRadiusStep, radiusStep);
        const uint64_t oldRepresentative = previous->second.representativeKey;
        if (oldRepresentative != memory.representativeKey && homes.find(oldRepresentative) != homes.end())
        {
            ++m_representativeSwitches;
        }
        ++m_clusterFrames;
    }

    m_previousClusters.swap(clusters);
    m_previousHomes.swap(homes);
    m_previousInputs.clear();
    for (const ClusterInput& input : in_view.inputs)
    {
        m_previousInputs[input.key] = input.position;
    }
    m_clusterSum += clusterCount;
    ++m_frames;
}

ShakeSummary ShakeTracker::Summarize(double in_frameSeconds) const
{
    ShakeSummary summary;
    summary.worstStep = m_worstStep;
    summary.worstRadiusStep = m_worstRadiusStep;
    const double clusterSeconds = static_cast<double>(m_clusterFrames) * in_frameSeconds;
    if (clusterSeconds > 0.0)
    {
        summary.excessPerSecond = m_excessSum / clusterSeconds;
        summary.stepsOverOneDegree = static_cast<double>(m_stepsOverOneDegree) / clusterSeconds;
        summary.representativeSwitchesPerSecond = static_cast<double>(m_representativeSwitches) / clusterSeconds;
    }
    const double seconds = static_cast<double>(m_frames) * in_frameSeconds;
    if (seconds > 0.0)
    {
        summary.movesPerSecond = static_cast<double>(m_moves) / seconds;
    }
    if (m_errorWeight > 0.0)
    {
        summary.meanError = m_errorSum / m_errorWeight;
    }
    if (m_frames > 0)
    {
        summary.meanClusters = static_cast<double>(m_clusterSum) / static_cast<double>(m_frames);
    }
    return summary;
}

float SmoothingCoefficient(double in_smoothingMilliseconds, double in_frameSeconds)
{
    if (in_smoothingMilliseconds <= 0.0)
    {
        return 0.f;
    }
    return static_cast<float>(std::exp(-3.0 * in_frameSeconds / (in_smoothingMilliseconds * 0.001)));
}

ShakeSummary MeasureShake(const Scenario& in_scenario, double in_smoothingMilliseconds, float in_maxDistance)
{
    CountingAllocator allocator;
    ClusterEngine engine;
    engine.Init(&allocator, 64);
    ScenarioPlayer player(in_scenario, 77, in_scenario.shuffle);
    ShakeTracker tracker;
    FrameView view;
    for (int frame = 0; frame < in_scenario.frames; ++frame)
    {
        const std::vector<ClusterInput>& inputs = player.NextFrame();
        ClusterParams params = player.GetParams();
        params.positionSmoothing = SmoothingCoefficient(in_smoothingMilliseconds, in_scenario.frameSeconds);
        if (in_maxDistance > 0.f)
        {
            params.maxDistance = in_maxDistance;
        }
        const bool updated = engine.Update(inputs.data(), static_cast<uint32_t>(inputs.size()), params);
        CaptureFrame(engine, inputs, updated, view);
        tracker.Observe(view);
    }
    engine.Term();
    return tracker.Summarize(in_scenario.frameSeconds);
}

int RunShakeMode(const std::vector<std::string>& in_args)
{
    uint32_t smoothingMilliseconds = 250;
    uint32_t maxDistance = 0;
    for (size_t index = 0; index < in_args.size(); ++index)
    {
        const std::string& arg = in_args[index];
        bool valid = false;
        if (index + 1 < in_args.size())
        {
            if (arg == "--smoothing")
            {
                valid = ParseNumber(in_args[++index], smoothingMilliseconds);
            }
            else if (arg == "--max-distance")
            {
                valid = ParseNumber(in_args[++index], maxDistance);
            }
        }
        if (!valid)
        {
            std::printf("bad argument '%s'\n", arg.c_str());
            return 2;
        }
    }

    std::printf("cluster motion beyond the motion of the cluster's own inputs; smoothing in ms, angles in degrees\n\n");
    std::printf("%-12s %9s %9s %9s %9s %9s %9s %9s %9s %9s\n", "scenario", "smoothing", "excess/s", "worst", ">1deg/s",
                "radius", "repr/s", "moves/s", "error", "clusters");
    const double smoothingTimes[] = {0.0, static_cast<double>(smoothingMilliseconds)};
    for (const std::string& name : GetScenarioNames())
    {
        Scenario scenario;
        BuildScenario(name, GetDefaultSeed(name), scenario);
        for (double smoothing : smoothingTimes)
        {
            const ShakeSummary summary = MeasureShake(scenario, smoothing, static_cast<float>(maxDistance));
            std::printf("%-12s %9.0f %9.3f %9.3f %9.3f %9.3f %9.3f %9.2f %9.3f %9.1f\n", name.c_str(), smoothing,
                        summary.excessPerSecond, summary.worstStep, summary.stepsOverOneDegree, summary.worstRadiusStep,
                        summary.representativeSwitchesPerSecond, summary.movesPerSecond, summary.meanError,
                        summary.meanClusters);
        }
    }
    return 0;
}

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

#include "FrameAnalysis.h"
#include "Scenarios.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

/// How steady the reported clusters of a run were. "Excess" motion is how far a cluster moved in a
/// frame beyond the fastest of its own inputs, so a cluster that only follows its inputs has none.
struct ShakeSummary
{
    ShakeSummary();

    double excessPerSecond;      ///< Excess motion in degrees per second, averaged over all clusters.
    double worstStep;            ///< Largest excess motion of a cluster in one frame, in degrees.
    double stepsOverOneDegree;   ///< Frames with more than one degree of excess motion, per cluster and second.
    double worstRadiusStep;      ///< Largest change of a cluster's angular radius in one frame, in degrees.
    double representativeSwitchesPerSecond; ///< Changes of representative while the old one still plays, per cluster and second.
    double movesPerSecond;       ///< Inputs that changed their home cluster, per second.
    double meanError;            ///< Mean angle in degrees between an input and the cluster it is heard from, weighted by gain.
    double meanClusters;         ///< Mean number of reported clusters.
};

/// Follows the reported clusters of a run frame by frame and measures how much they shake.
class ShakeTracker
{
public:
    ShakeTracker();

    /// Adds one frame to the measurement.
    void Observe(const FrameView& in_view);

    /// Returns the measurement of the frames observed so far.
    ShakeSummary Summarize(double in_frameSeconds) const;

private:
    /// What the tracker remembers about a cluster from the previous frame.
    struct ClusterMemory
    {
        ClusterVec3 position;        ///< Reported position.
        float angularRadius;         ///< Reported angular radius.
        uint64_t representativeKey;  ///< Key of the representative input.
    };

    std::unordered_map<uint32_t, ClusterMemory> m_previousClusters; ///< Clusters of the previous frame by ID.
    std::unordered_map<uint64_t, ClusterVec3> m_previousInputs;     ///< Input positions of the previous frame by key.
    std::unordered_map<uint64_t, uint32_t> m_previousHomes;         ///< Home cluster ID of each input in the previous frame.
    double m_excessSum;             ///< Sum of all excess motion in degrees.
    double m_worstStep;             ///< Largest excess motion in one frame.
    double m_worstRadiusStep;       ///< Largest change of angular radius in one frame.
    double m_errorSum;              ///< Sum of gain times angle between input and cluster.
    double m_errorWeight;           ///< Sum of the gains.
    uint64_t m_clusterFrames;       ///< Number of cluster frames compared with the previous frame.
    uint64_t m_stepsOverOneDegree;  ///< Cluster frames with more than one degree of excess motion.
    uint64_t m_representativeSwitches; ///< Changes of representative while the old one still plays.
    uint64_t m_moves;               ///< Inputs that changed their home cluster.
    uint64_t m_clusterSum;          ///< Sum of the cluster counts.
    uint64_t m_frames;              ///< Number of frames observed.
};

/// Returns the engine's smoothing coefficient for a smoothing time, as the plug-in computes it.
float SmoothingCoefficient(double in_smoothingMilliseconds, double in_frameSeconds);

/// Plays a scenario with the given smoothing time and Max Distance and returns how steady its clusters were.
ShakeSummary MeasureShake(const Scenario& in_scenario, double in_smoothingMilliseconds, float in_maxDistance);

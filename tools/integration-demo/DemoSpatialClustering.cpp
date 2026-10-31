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

#include "stdafx.h"

#include "DemoSpatialClustering.h"

#include "IntegrationDemo.h"
#include "Menu.h"
#include "NumericControl.h"
#include "ToggleControl.h"
#include "Wwise_IDs.h"
#include "SpatialClusteringDemoIDs.h"

#include "ClusterEngine.h"
#include "SpatialClusteringDebug.h"

#include <AK/SoundEngine/Common/AkSoundEngine.h>
#include <AK/SoundEngine/Common/IAkPlugin.h>
#include "SpatialClusteringFXFactory.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <dbghelp.h>

// The Wwise headers include windows.h without NOMINMAX.
#undef min
#undef max

#ifndef SPATIAL_CLUSTERING_DEBUG
#error "The Spatial Clustering demo page needs SPATIAL_CLUSTERING_DEBUG, which tools/integration-demo/setup.py adds to the project."
#endif

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDegreesPerRadian = 180.0 / kPi;

    /** @brief Game object ID of the first emitter; the others follow. */
    constexpr AkGameObjectID kFirstEmitterId = 3000;

    /** @brief Seconds of frames that the live metrics cover. */
    constexpr double kLiveWindowSeconds = 5.0;

    /** @brief Seconds between two updates of the live metrics. */
    constexpr double kLiveMetricsInterval = 0.5;

    /** @brief Seconds of trail drawn behind each cluster. */
    constexpr double kTrailSeconds = 1.5;

    /** @brief Half length in seconds of the moving average that wobble is measured against. */
    constexpr double kWobbleHalfWindowSeconds = 0.25;

    /** @brief Length in seconds of the blocks over which back-and-forth motion is measured. */
    constexpr double kBlockSeconds = 1.0;

    /** @brief Distance in metres where the log scale of the view bends. */
    constexpr double kViewKnee = 100.0;

    /** @brief Largest distance in metres the view shows. */
    constexpr double kViewMaxDistance = 25000.0;

    /** @brief Largest number of observed frames waiting for the game thread. */
    constexpr size_t kMaxQueuedFrames = 512;

    /** @brief Autorun: seconds of silence between runs, so that the plug-in forgets the previous run. */
    constexpr double kAutorunGapSeconds = 0.6;

    /** @brief Autorun: seconds a scenario plays before it is measured. */
    constexpr double kAutorunWarmupSeconds = 1.0;

    /** @brief Autorun: seconds a scenario is measured. */
    constexpr double kAutorunMeasureSeconds = 8.0;

    /** @brief Name of the environment variable that holds the autorun output folder. */
    const char kAutorunVariable[] = "SPATIAL_CLUSTERING_DEMO_AUTORUN";

    // -----------------------------------------------------------------------------------------
    // Vectors
    // -----------------------------------------------------------------------------------------

    /** @brief Position in metres relative to the listener: X right, Y up, Z front. */
    struct Vec3
    {
        double x;
        double y;
        double z;
    };

    Vec3 Add(const Vec3& in_a, const Vec3& in_b) { return Vec3{ in_a.x + in_b.x, in_a.y + in_b.y, in_a.z + in_b.z }; }
    Vec3 Scale(const Vec3& in_v, double in_s) { return Vec3{ in_v.x * in_s, in_v.y * in_s, in_v.z * in_s }; }
    double Dot(const Vec3& in_a, const Vec3& in_b) { return in_a.x * in_b.x + in_a.y * in_b.y + in_a.z * in_b.z; }
    double Length(const Vec3& in_v) { return std::sqrt(Dot(in_v, in_v)); }

    Vec3 Normalize(const Vec3& in_v)
    {
        const double length = Length(in_v);
        return length > 1e-9 ? Scale(in_v, 1.0 / length) : Vec3{ 0.0, 0.0, 1.0 };
    }

    /** @brief Returns the angle in degrees between the directions of two vectors. */
    double AngleBetween(const Vec3& in_a, const Vec3& in_b)
    {
        const double dot = Dot(Normalize(in_a), Normalize(in_b));
        return std::acos(std::max(-1.0, std::min(1.0, dot))) * kDegreesPerRadian;
    }

    /** @brief Returns the azimuth in degrees, 0 in front and positive to the right. */
    double Azimuth(const Vec3& in_v) { return std::atan2(in_v.x, in_v.z) * kDegreesPerRadian; }

    /** @brief Returns the elevation in degrees. */
    double Elevation(const Vec3& in_v) { return std::atan2(in_v.y, std::sqrt(in_v.x * in_v.x + in_v.z * in_v.z)) * kDegreesPerRadian; }

    /** @brief Returns the point at a distance, azimuth and elevation in degrees. */
    Vec3 FromSpherical(double in_range, double in_azimuth, double in_elevation)
    {
        const double azimuth = in_azimuth / kDegreesPerRadian;
        const double elevation = in_elevation / kDegreesPerRadian;
        return Vec3{ in_range * std::cos(elevation) * std::sin(azimuth), in_range * std::sin(elevation), in_range * std::cos(elevation) * std::cos(azimuth) };
    }

    // -----------------------------------------------------------------------------------------
    // Scenarios
    // -----------------------------------------------------------------------------------------

    /** @brief How a ship moves. */
    enum class Path
    {
        Orbit,   ///< Circles the listener's vertical axis at a fixed distance.
        PingPong ///< Moves from one point to another and back.
    };

    /** @brief A ship or other emitter group whose voices would ideally share one cluster. */
    struct ShipDef
    {
        std::string name;              ///< Name shown in the view.
        Path path = Path::Orbit;       ///< Motion.
        double range = 0.0;            ///< Orbit distance in metres.
        double azimuth = 0.0;          ///< Orbit azimuth at time zero in degrees.
        double elevation = 0.0;        ///< Orbit elevation in degrees.
        double degreesPerSecond = 0.0; ///< Orbit speed.
        Vec3 from{ 0.0, 0.0, 0.0 };    ///< Ping-pong start.
        Vec3 to{ 0.0, 0.0, 0.0 };      ///< Ping-pong end.
        double period = 1.0;           ///< Seconds of one ping-pong there and back.
        double size = 0.0;             ///< Width in metres over which the emitters are spread.
        double minOffset = 0.0;        ///< Smallest distance in metres of an emitter from the ship centre.
        int turrets = 0;               ///< Number of turrets.
        int engines = 0;               ///< Number of engine loops.
        AkUniqueID shotEvent = AK_INVALID_UNIQUE_ID; ///< Event a turret posts for each shot.
        double intervalMin = 1.0;      ///< Shortest time between two shots of a turret.
        double intervalMax = 2.0;      ///< Longest time between two shots of a turret.
        bool whine = false;            ///< Plays one loud loop at the ship centre, like a drone or missile.
    };

    /** @brief A set of ships to fly. */
    struct ScenarioDef
    {
        const char* key;          ///< Short name used in autorun file names.
        const char* name;         ///< Name shown in the toggle.
        const char* description;  ///< One line description.
        std::vector<ShipDef> ships;
    };

    ShipDef Orbiting(const char* in_name, double in_range, double in_azimuth, double in_elevation, double in_degreesPerSecond,
                     double in_size, int in_turrets, int in_engines, AkUniqueID in_shotEvent, double in_intervalMin, double in_intervalMax)
    {
        ShipDef ship;
        ship.name = in_name;
        ship.path = Path::Orbit;
        ship.range = in_range;
        ship.azimuth = in_azimuth;
        ship.elevation = in_elevation;
        ship.degreesPerSecond = in_degreesPerSecond;
        ship.size = in_size;
        ship.turrets = in_turrets;
        ship.engines = in_engines;
        ship.shotEvent = in_shotEvent;
        ship.intervalMin = in_intervalMin;
        ship.intervalMax = in_intervalMax;
        return ship;
    }

    ShipDef Flying(const char* in_name, const Vec3& in_from, const Vec3& in_to, double in_period)
    {
        ShipDef ship;
        ship.name = in_name;
        ship.path = Path::PingPong;
        ship.from = in_from;
        ship.to = in_to;
        ship.period = in_period;
        ship.whine = true;
        return ship;
    }

    std::vector<ScenarioDef> MakeScenarios()
    {
        using namespace AK::EVENTS;
        std::vector<ScenarioDef> scenarios;

        ScenarioDef fleet{ "fleet", "Fleet at 8-20 km",
            "Eight ships in three engagements at 8 to 20 km. Ships within an engagement are 1 to 3 km apart.", {} };
        fleet.ships.push_back(Orbiting("Battleship A", 15000.0, 20.0, 3.0, 0.6, 600.0, 7, 2, PLAY_SC_SHOT_LARGE, 2.5, 4.0));
        fleet.ships.push_back(Orbiting("Battleship B", 16000.0, 28.0, 1.0, 0.5, 600.0, 6, 2, PLAY_SC_SHOT_LARGE, 2.5, 4.0));
        fleet.ships.push_back(Orbiting("Cruiser A", 14000.0, 12.0, -2.0, 0.9, 200.0, 4, 1, PLAY_SC_SHOT_MEDIUM, 1.5, 2.5));
        fleet.ships.push_back(Orbiting("Cruiser B", 8000.0, -60.0, 0.0, -1.2, 200.0, 5, 1, PLAY_SC_SHOT_MEDIUM, 1.5, 2.5));
        fleet.ships.push_back(Orbiting("Cruiser C", 8500.0, -53.0, 2.0, -1.0, 200.0, 4, 1, PLAY_SC_SHOT_MEDIUM, 1.5, 2.5));
        fleet.ships.push_back(Orbiting("Frigate A", 20000.0, 150.0, 0.0, 0.3, 60.0, 3, 1, PLAY_SC_SHOT_SMALL, 0.8, 1.5));
        fleet.ships.push_back(Orbiting("Frigate B", 20500.0, 151.5, 1.0, 0.35, 60.0, 2, 1, PLAY_SC_SHOT_SMALL, 0.8, 1.5));
        fleet.ships.push_back(Orbiting("Frigate C", 19500.0, 148.6, -1.0, 0.25, 60.0, 3, 1, PLAY_SC_SHOT_SMALL, 0.8, 1.5));
        scenarios.push_back(fleet);

        ScenarioDef crossing{ "two-ships", "Two ships crossing",
            "A battleship holds at 12 km while a frigate orbits the listener at 3 km and 17 deg/s, sweeping past its bearing.", {} };
        crossing.ships.push_back(Orbiting("Battleship", 12000.0, 0.0, 0.0, 0.2, 600.0, 6, 2, PLAY_SC_SHOT_LARGE, 2.0, 3.0));
        crossing.ships.push_back(Orbiting("Frigate", 3000.0, -100.0, 0.0, 17.0, 60.0, 3, 1, PLAY_SC_SHOT_SMALL, 0.6, 1.0));
        scenarios.push_back(crossing);

        ScenarioDef passer{ "passer-by", "Passer-by",
            "A cruiser at 10 km with 10 voices; a loud drone flies through it, and a loud missile crosses its bearing at 2 km.", {} };
        passer.ships.push_back(Orbiting("Cruiser", 10000.0, 0.0, 0.0, 0.0, 250.0, 8, 2, PLAY_SC_SHOT_MEDIUM, 1.0, 1.6));
        passer.ships.push_back(Flying("Drone", Vec3{ -2400.0, 50.0, 10000.0 }, Vec3{ 2400.0, 50.0, 10000.0 }, 24.0));
        passer.ships.push_back(Flying("Missile", Vec3{ -1700.0, 0.0, 2000.0 }, Vec3{ 1700.0, 0.0, 2000.0 }, 24.0));
        scenarios.push_back(passer);

        ScenarioDef own{ "own-ship", "Own ship",
            "The listener sits inside its own battleship, with turrets 20 to 150 m away on all sides, and two cruisers at 3 and 5 km.", {} };
        ShipDef ownShip = Orbiting("Own ship", 0.0, 0.0, 0.0, 0.0, 300.0, 6, 2, PLAY_SC_SHOT_LARGE, 2.0, 3.0);
        ownShip.minOffset = 20.0;
        own.ships.push_back(ownShip);
        own.ships.push_back(Orbiting("Cruiser A", 3000.0, 40.0, 0.0, 3.0, 200.0, 4, 1, PLAY_SC_SHOT_MEDIUM, 1.5, 2.5));
        own.ships.push_back(Orbiting("Cruiser B", 5000.0, -110.0, 0.0, -2.0, 200.0, 4, 1, PLAY_SC_SHOT_MEDIUM, 1.5, 2.5));
        scenarios.push_back(own);

        ScenarioDef brawl{ "brawl", "Brawl at 12 km",
            "Four ships within 2 km of each other at 12 km, inside a 10 degree cone, drifting past each other.", {} };
        brawl.ships.push_back(Orbiting("Battleship A", 12000.0, -4.0, 1.0, 0.3, 600.0, 6, 2, PLAY_SC_SHOT_LARGE, 2.0, 3.5));
        brawl.ships.push_back(Orbiting("Cruiser A", 12300.0, -1.0, 0.0, -0.2, 200.0, 4, 1, PLAY_SC_SHOT_MEDIUM, 1.2, 2.0));
        brawl.ships.push_back(Orbiting("Cruiser B", 11800.0, 2.0, 2.0, 0.5, 200.0, 4, 1, PLAY_SC_SHOT_MEDIUM, 1.2, 2.0));
        brawl.ships.push_back(Orbiting("Battleship B", 12100.0, 5.0, 0.0, -0.4, 600.0, 6, 2, PLAY_SC_SHOT_LARGE, 2.0, 3.5));
        scenarios.push_back(brawl);

        return scenarios;
    }

    /** @brief Returns where a ship is at a time. */
    Vec3 ShipCentre(const ShipDef& in_ship, double in_time)
    {
        if (in_ship.path == Path::Orbit)
            return FromSpherical(in_ship.range, in_ship.azimuth + in_ship.degreesPerSecond * in_time, in_ship.elevation);

        const double phase = std::fmod(in_time, in_ship.period) / in_ship.period;
        const double t = phase < 0.5 ? phase * 2.0 : 2.0 - phase * 2.0;
        return Add(in_ship.from, Scale(Add(in_ship.to, Scale(in_ship.from, -1.0)), t));
    }

    /** @brief One game object of a ship: an engine, a turret or a whine. */
    struct Emitter
    {
        AkGameObjectID id;      ///< Game object.
        int ship;               ///< Index of the ship.
        Vec3 offset;            ///< Offset from the ship centre.
        Vec3 position;          ///< Position in the last update.
        AkUniqueID shotEvent;   ///< Shot event, or AK_INVALID_UNIQUE_ID for loops.
        double intervalMin;     ///< Shortest time between shots.
        double intervalMax;     ///< Longest time between shots.
        double nextShot;        ///< Scenario time of the next shot.
    };

    // -----------------------------------------------------------------------------------------
    // Frames observed on the audio thread
    // -----------------------------------------------------------------------------------------

    struct ObservedInput
    {
        AkUInt64 key;
        float x;
        float y;
        float z;
        float loudness;
    };

    struct ObservedCluster
    {
        AkUInt32 id;
        bool isNew;
        float x;
        float y;
        float z;
        float radius;
        AkUInt32 members;
    };

    struct ObservedLink
    {
        AkUInt32 input;
        AkUInt32 cluster;
        float gain;
    };

    struct ObservedFrame
    {
        std::vector<ObservedInput> inputs;
        std::vector<ObservedCluster> clusters;
        std::vector<ObservedLink> links;
    };

    /** @brief Frames handed from the audio thread to the game thread. */
    struct ObserverQueue
    {
        std::mutex mutex;
        std::vector<ObservedFrame> frames;
        AkUInt32 dropped = 0;
    };

    /** @brief Global, so it outlives the page for a call that is still running when the observer is removed. */
    ObserverQueue g_observerQueue;

    /** @brief Copies the plug-in's frame. Runs on the audio thread; it allocates, which is fine for a debug page. */
    void ObserveFrame(const void*, const ClusterInput* in_pInputs, AkUInt32 in_uNumInputs, const ClusterEngine& in_engine, void* in_pCookie)
    {
        ObservedFrame frame;
        frame.inputs.reserve(in_uNumInputs);
        for (AkUInt32 i = 0; i < in_uNumInputs; ++i)
        {
            const ClusterInput& input = in_pInputs[i];
            frame.inputs.push_back(ObservedInput{ input.key, input.position.x, input.position.y, input.position.z, input.loudness });
        }

        const AkUInt32 uNumClusters = in_engine.GetClusterCount();
        frame.clusters.reserve(uNumClusters);
        for (AkUInt32 c = 0; c < uNumClusters; ++c)
        {
            const ClusterInfo& info = in_engine.GetCluster(c);
            frame.clusters.push_back(ObservedCluster{ info.id, info.isNew, info.position.x, info.position.y, info.position.z, info.angularRadius, info.memberCount });
        }

        const AkUInt32 uNumLinks = in_engine.GetContributionCount();
        frame.links.reserve(uNumLinks);
        for (AkUInt32 k = 0; k < uNumLinks; ++k)
        {
            const ClusterContribution& link = in_engine.GetContribution(k);
            frame.links.push_back(ObservedLink{ link.input, link.cluster, link.gainEnd });
        }

        ObserverQueue& queue = *static_cast<ObserverQueue*>(in_pCookie);
        std::lock_guard<std::mutex> lock(queue.mutex);
        if (queue.frames.size() < kMaxQueuedFrames)
            queue.frames.push_back(std::move(frame));
        else
            ++queue.dropped;
    }

    // -----------------------------------------------------------------------------------------
    // Frames as the game thread keeps them
    // -----------------------------------------------------------------------------------------

    struct ClusterRecord
    {
        int track;           ///< Track that follows the cluster across frames.
        Vec3 position;       ///< Output position.
        float radius;        ///< Angular radius in degrees.
        AkUInt32 members;    ///< Contributing inputs, fading ones included.
        int dominantShip;    ///< Ship with the most inputs at home in the cluster, or -1.
        int shipCount;       ///< Ships with inputs at home in the cluster.
    };

    struct InputRecord
    {
        AkUInt64 key;        ///< Audio object key.
        int ship;            ///< Ship of the nearest emitter.
        Vec3 position;       ///< Position.
        float loudness;      ///< RMS level the plug-in measured.
        int cluster;         ///< Cluster the input contributes most to, or -1.
        float gain;          ///< Gain in that cluster.
        int fadeCluster;     ///< Second cluster while the input fades between two, or -1.
        float fadeGain;      ///< Gain in the second cluster.
    };

    struct FrameRecord
    {
        double time;                         ///< Scenario time when the frame was read.
        std::vector<ClusterRecord> clusters;
        std::vector<InputRecord> inputs;
        std::vector<int> clustersPerShip;    ///< Clusters holding each ship's inputs, 0 for a silent ship.
        std::vector<Vec3> shipCentres;       ///< Where each ship really is.
    };

    /** @brief Metrics over a series of frames. */
    struct Metrics
    {
        size_t frames = 0;
        double inputs = 0.0;           ///< Mean inputs per frame.
        double outputsMean = 0.0;      ///< Mean clusters per frame.
        AkUInt32 outputsMax = 0;       ///< Most clusters in a frame.
        double wobbleRms = 0.0;        ///< RMS angle in degrees between a cluster and its own 0.5 s moving average.
        double backForth = 0.0;        ///< Degrees per second that a cluster moves and undoes within 1 s blocks.
        double stepP99 = 0.0;          ///< 99th percentile of the angle a cluster moves in one frame.
        double stepMax = 0.0;          ///< Largest angle a cluster moves in one frame.
        double mixedPercent = 0.0;     ///< Share of multi-input cluster frames that hold several ships.
        double clustersPerShip = 0.0;  ///< Mean clusters a ship's inputs are spread over.
        double offsetMean = 0.0;       ///< Mean angle between a cluster and the centre of its dominant ship.
        double offsetP95 = 0.0;        ///< 95th percentile of that angle.
        double movesPerSecond = 0.0;   ///< Inputs that change cluster per second.
    };

    double Percentile(std::vector<double>& io_values, double in_fraction)
    {
        if (io_values.empty())
            return 0.0;
        const size_t index = std::min(io_values.size() - 1, static_cast<size_t>(in_fraction * static_cast<double>(io_values.size())));
        std::nth_element(io_values.begin(), io_values.begin() + static_cast<std::ptrdiff_t>(index), io_values.end());
        return io_values[index];
    }

    Metrics ComputeMetrics(const std::deque<FrameRecord>& in_frames, double in_frameSeconds)
    {
        Metrics metrics;
        metrics.frames = in_frames.size();
        if (in_frames.size() < 2)
            return metrics;

        // Direction of every track in every frame it was reported in.
        std::unordered_map<int, std::vector<std::pair<size_t, Vec3>>> tracks;
        double inputs = 0.0;
        double outputs = 0.0;
        size_t multiInput = 0;
        size_t mixed = 0;
        double shipClusters = 0.0;
        size_t shipFrames = 0;
        std::vector<double> offsets;
        for (size_t f = 0; f < in_frames.size(); ++f)
        {
            const FrameRecord& frame = in_frames[f];
            inputs += static_cast<double>(frame.inputs.size());
            outputs += static_cast<double>(frame.clusters.size());
            metrics.outputsMax = std::max(metrics.outputsMax, static_cast<AkUInt32>(frame.clusters.size()));
            for (const ClusterRecord& cluster : frame.clusters)
            {
                tracks[cluster.track].push_back(std::make_pair(f, Normalize(cluster.position)));
                if (cluster.members >= 2)
                {
                    ++multiInput;
                    if (cluster.shipCount > 1)
                        ++mixed;
                }
                // A ship centred on the listener, such as the own ship, has no direction to be off from.
                if (cluster.dominantShip >= 0 && cluster.dominantShip < static_cast<int>(frame.shipCentres.size()) &&
                    Length(frame.shipCentres[static_cast<size_t>(cluster.dominantShip)]) > 1.0)
                    offsets.push_back(AngleBetween(cluster.position, frame.shipCentres[static_cast<size_t>(cluster.dominantShip)]));
            }
            for (int count : frame.clustersPerShip)
            {
                if (count > 0)
                {
                    shipClusters += count;
                    ++shipFrames;
                }
            }
        }

        const double frameCount = static_cast<double>(in_frames.size());
        metrics.inputs = inputs / frameCount;
        metrics.outputsMean = outputs / frameCount;
        metrics.mixedPercent = multiInput > 0 ? 100.0 * static_cast<double>(mixed) / static_cast<double>(multiInput) : 0.0;
        metrics.clustersPerShip = shipFrames > 0 ? shipClusters / static_cast<double>(shipFrames) : 0.0;
        double offsetSum = 0.0;
        for (double offset : offsets)
            offsetSum += offset;
        metrics.offsetMean = offsets.empty() ? 0.0 : offsetSum / static_cast<double>(offsets.size());
        metrics.offsetP95 = Percentile(offsets, 0.95);

        const size_t halfWindow = static_cast<size_t>(std::max(1.0, std::round(kWobbleHalfWindowSeconds / in_frameSeconds)));
        const size_t block = static_cast<size_t>(std::max(2.0, std::round(kBlockSeconds / in_frameSeconds)));
        std::vector<double> steps;
        double wobbleSquares = 0.0;
        size_t wobbleCount = 0;
        double excess = 0.0;
        double blockSeconds = 0.0;
        for (const auto& entry : tracks)
        {
            const std::vector<std::pair<size_t, Vec3>>& series = entry.second;
            // Splits the track into runs of consecutive frames.
            size_t start = 0;
            while (start < series.size())
            {
                size_t end = start + 1;
                while (end < series.size() && series[end].first == series[end - 1].first + 1)
                    ++end;

                for (size_t i = start + 1; i < end; ++i)
                    steps.push_back(AngleBetween(series[i - 1].second, series[i].second));

                for (size_t i = start + halfWindow; i + halfWindow < end; ++i)
                {
                    Vec3 sum{ 0.0, 0.0, 0.0 };
                    for (size_t j = i - halfWindow; j <= i + halfWindow; ++j)
                        sum = Add(sum, series[j].second);
                    const double angle = AngleBetween(sum, series[i].second);
                    wobbleSquares += angle * angle;
                    ++wobbleCount;
                }

                for (size_t b = start; b + block <= end; b += block)
                {
                    double path = 0.0;
                    for (size_t i = b + 1; i < b + block; ++i)
                        path += AngleBetween(series[i - 1].second, series[i].second);
                    excess += path - AngleBetween(series[b].second, series[b + block - 1].second);
                    blockSeconds += static_cast<double>(block - 1) * in_frameSeconds;
                }
                start = end;
            }
        }
        metrics.wobbleRms = wobbleCount > 0 ? std::sqrt(wobbleSquares / static_cast<double>(wobbleCount)) : 0.0;
        metrics.backForth = blockSeconds > 0.0 ? excess / blockSeconds : 0.0;
        metrics.stepMax = steps.empty() ? 0.0 : *std::max_element(steps.begin(), steps.end());
        metrics.stepP99 = Percentile(steps, 0.99);

        // Inputs whose main cluster changed from one frame to the next.
        size_t moves = 0;
        std::unordered_map<AkUInt64, int> previous;
        for (size_t f = 0; f < in_frames.size(); ++f)
        {
            const FrameRecord& frame = in_frames[f];
            std::unordered_map<AkUInt64, int> current;
            for (const InputRecord& input : frame.inputs)
            {
                const int track = input.cluster >= 0 ? frame.clusters[static_cast<size_t>(input.cluster)].track : -1;
                current[input.key] = track;
                const auto it = previous.find(input.key);
                if (f > 0 && it != previous.end() && it->second >= 0 && track >= 0 && it->second != track)
                    ++moves;
            }
            previous.swap(current);
        }
        metrics.movesPerSecond = static_cast<double>(moves) / ((frameCount - 1.0) * in_frameSeconds);
        return metrics;
    }

    // -----------------------------------------------------------------------------------------
    // Drawing
    // -----------------------------------------------------------------------------------------

    struct Color
    {
        float r;
        float g;
        float b;
    };

    const Color kShipColors[] = {
        { 1.00f, 0.45f, 0.35f }, { 0.35f, 0.75f, 1.00f }, { 0.55f, 0.95f, 0.45f }, { 1.00f, 0.85f, 0.30f },
        { 0.85f, 0.50f, 1.00f }, { 0.30f, 0.95f, 0.85f }, { 1.00f, 0.60f, 0.85f }, { 0.80f, 0.80f, 0.45f },
    };
    const Color kGridColor = { 0.22f, 0.24f, 0.30f };
    const Color kClusterColor = { 1.0f, 1.0f, 1.0f };
    const Color kTrailColor = { 0.95f, 0.85f, 0.35f };
    const Color kZoneColor = { 0.35f, 0.55f, 1.0f };

    Color ShipColor(int in_ship)
    {
        if (in_ship < 0)
            return Color{ 0.6f, 0.6f, 0.6f };
        return kShipColors[static_cast<size_t>(in_ship) % (sizeof(kShipColors) / sizeof(kShipColors[0]))];
    }

    Color Dim(const Color& in_color, float in_amount)
    {
        return Color{ in_color.r * in_amount, in_color.g * in_amount, in_color.b * in_amount };
    }

    /** @brief Lines the page may still draw in this frame. The demo's renderer holds about 1600 lines a frame, and the page leaves room for the menu's own. */
    constexpr int kMaxLinesPerFrame = 1400;
    int g_iLineBudget = 0;

    void Line(int in_x0, int in_y0, int in_x1, int in_y1, const Color& in_color)
    {
        if (g_iLineBudget <= 0)
            return;
        --g_iLineBudget;
        float rgb[3] = { in_color.r, in_color.g, in_color.b };
        DrawLineOnScreen(in_x0, in_y0, in_x1, in_y1, rgb);
    }

    void Circle(int in_x, int in_y, double in_radius, const Color& in_color, int in_segments = 10)
    {
        int lastX = in_x + static_cast<int>(in_radius);
        int lastY = in_y;
        for (int i = 1; i <= in_segments; ++i)
        {
            const double angle = 2.0 * kPi * i / in_segments;
            const int x = in_x + static_cast<int>(std::lround(in_radius * std::cos(angle)));
            const int y = in_y + static_cast<int>(std::lround(in_radius * std::sin(angle)));
            Line(lastX, lastY, x, y, in_color);
            lastX = x;
            lastY = y;
        }
    }

    /** @brief Maps listener-relative positions to the screen: front is up, distance on a log scale. */
    struct View
    {
        double centreX = 0.0;
        double centreY = 0.0;
        double radius = 1.0;

        double DistanceToPixels(double in_distance) const
        {
            return radius * std::log1p(std::max(0.0, in_distance) / kViewKnee) / std::log1p(kViewMaxDistance / kViewKnee);
        }

        void ToScreen(const Vec3& in_position, int& out_x, int& out_y) const
        {
            const double azimuth = std::atan2(in_position.x, in_position.z);
            const double pixels = DistanceToPixels(Length(in_position));
            out_x = static_cast<int>(std::lround(centreX + pixels * std::sin(azimuth)));
            out_y = static_cast<int>(std::lround(centreY - pixels * std::cos(azimuth)));
        }
    };

    /** @brief Plug-in settings the page drives through RTPCs, plus the debug-only weighting. */
    struct ClusterSettings
    {
        const char* key;            ///< Short name for autorun file names.
        const char* name;           ///< Name shown in the preset toggle.
        double clusterWidth;        ///< Degrees.
        double maxDistance;         ///< Metres; 0 means no limit.
        double smoothingTime;       ///< Milliseconds.
        double distanceSensitivity; ///< 0 to 1.
        double holdTime;            ///< Milliseconds.
        double objectLimit;         ///< 0 means no limit.
        bool loudnessWeighting;     ///< Debug only: weights positions by loudness, as 3.0.0 did.
    };

    /** @brief The fixed plug-in tuned for EVE, its defaults, and 3.0.0 for comparison. */
    const ClusterSettings kPresets[] = {
        { "eve", "Fixed, tuned for EVE", 10.0, 1000.0, 250.0, 0.0, 200.0, 0.0, false },
        { "defaults", "Fixed, plug-in defaults", 10.0, 0.0, 250.0, 0.0, 200.0, 0.0, false },
        { "v3.0.0", "3.0.0 behaviour", 15.0, 0.0, 0.0, 0.0, 200.0, 0.0, true },
    };

    /** @brief Settings every scenario runs with in autorun: before, after, and variations of the EVE tuning. */
    const ClusterSettings kAutorunSettings[] = {
        kPresets[2],
        kPresets[1],
        kPresets[0],
        { "eve-5deg", "EVE at 5 degrees", 5.0, 1000.0, 250.0, 0.0, 200.0, 0.0, false },
        { "eve-15deg", "EVE at 15 degrees", 15.0, 1000.0, 250.0, 0.0, 200.0, 0.0, false },
        { "eve-nosmoothing", "EVE without smoothing", 10.0, 1000.0, 0.0, 0.0, 200.0, 0.0, false },
    };

    /** @brief One run of the autorun sequence. */
    struct AutorunRun
    {
        size_t scenario;
        ClusterSettings settings;
    };

    enum class AutorunPhase
    {
        Gap,
        Warmup,
        Measure
    };

    std::string GetAutorunFolder()
    {
        char buffer[MAX_PATH] = {};
        const DWORD length = GetEnvironmentVariableA(kAutorunVariable, buffer, MAX_PATH);
        if (length == 0 || length >= MAX_PATH)
            return std::string();
        return std::string(buffer, length);
    }

    // -----------------------------------------------------------------------------------------
    // Browser viewer
    // -----------------------------------------------------------------------------------------

    /** @brief Port of the browser viewer, unless SPATIAL_CLUSTERING_DEMO_PORT sets another. */
    constexpr unsigned short kDefaultViewerPort = 8765;

    /** @brief Seconds between two frames sent to the browser viewer. */
    constexpr double kViewerFrameInterval = 1.0 / 30.0;

    /**
     * @brief HTTP server on 127.0.0.1 for the browser viewer.
     * @details One thread serves the page, streams the latest frame to every connected browser as
     * server-sent events, and queues the commands that browsers post for the game thread.
     */
    class ViewerServer
    {
    public:
        ~ViewerServer() { Stop(); }

        /** @brief Starts serving the page at a path on a port, and returns false if the port cannot be opened. */
        bool Start(unsigned short in_port, const std::string& in_pagePath)
        {
            if (m_thread.joinable())
                return true;
            WSADATA data;
            if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
                return false;
            m_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            sockaddr_in address = {};
            address.sin_family = AF_INET;
            address.sin_port = htons(in_port);
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (m_listen == INVALID_SOCKET || bind(m_listen, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
                listen(m_listen, SOMAXCONN) != 0)
            {
                if (m_listen != INVALID_SOCKET)
                    closesocket(m_listen);
                m_listen = INVALID_SOCKET;
                WSACleanup();
                return false;
            }
            m_pagePath = in_pagePath;
            m_stop = false;
            m_thread = std::thread(&ViewerServer::Run, this);
            return true;
        }

        /** @brief Stops the server and closes every connection. */
        void Stop()
        {
            if (!m_thread.joinable())
                return;
            m_stop = true;
            m_thread.join();
            closesocket(m_listen);
            m_listen = INVALID_SOCKET;
            WSACleanup();
        }

        /** @brief Replaces the frame sent to browsers. */
        void Publish(std::string&& in_json)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_latest = std::move(in_json);
            ++m_version;
        }

        /** @brief Moves the commands that browsers posted since the last call. */
        void TakeCommands(std::vector<std::string>& out_commands)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            out_commands.swap(m_commands);
            m_commands.clear();
        }

    private:
        struct Client
        {
            SOCKET socket;
            std::string request;
            bool streaming;
            uint64_t sentVersion;
        };

        static bool SendAll(SOCKET in_socket, const std::string& in_data)
        {
            size_t sent = 0;
            while (sent < in_data.size())
            {
                const int result = send(in_socket, in_data.data() + sent, static_cast<int>(in_data.size() - sent), 0);
                if (result <= 0)
                    return false;
                sent += static_cast<size_t>(result);
            }
            return true;
        }

        static bool Respond(SOCKET in_socket, const char* in_szStatus, const char* in_szType, const std::string& in_body)
        {
            std::string response = std::string("HTTP/1.1 ") + in_szStatus + "\r\nContent-Type: " + in_szType +
                                   "\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
                                   std::to_string(in_body.size()) + "\r\n\r\n" + in_body;
            return SendAll(in_socket, response);
        }

        /** @brief Answers a complete request, and returns false when the connection should close. */
        bool Handle(Client& io_client)
        {
            const size_t headerEnd = io_client.request.find("\r\n\r\n");
            if (headerEnd == std::string::npos)
                return io_client.request.size() < 65536;

            std::istringstream line(io_client.request.substr(0, io_client.request.find("\r\n")));
            std::string method;
            std::string path;
            line >> method >> path;

            if (method == "POST")
            {
                size_t length = 0;
                const size_t field = io_client.request.find("Content-Length:");
                if (field != std::string::npos && field < headerEnd)
                    length = static_cast<size_t>(std::strtoul(io_client.request.c_str() + field + 15, nullptr, 10));
                if (io_client.request.size() < headerEnd + 4 + length)
                    return true;
                if (path == "/command")
                {
                    std::istringstream body(io_client.request.substr(headerEnd + 4, length));
                    std::string command;
                    std::lock_guard<std::mutex> lock(m_mutex);
                    while (std::getline(body, command))
                    {
                        if (!command.empty())
                            m_commands.push_back(command);
                    }
                }
                Respond(io_client.socket, "204 No Content", "text/plain", std::string());
                return false;
            }

            if (path == "/" || path == "/index.html")
            {
                std::ifstream file(m_pagePath, std::ios::binary);
                if (!file)
                {
                    Respond(io_client.socket, "404 Not Found", "text/plain", "The viewer page is missing: " + m_pagePath);
                    return false;
                }
                std::ostringstream page;
                page << file.rdbuf();
                Respond(io_client.socket, "200 OK", "text/html; charset=utf-8", page.str());
                return false;
            }

            if (path == "/stream")
            {
                io_client.streaming = true;
                io_client.sentVersion = 0;
                return SendAll(io_client.socket, "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n"
                                                 "Connection: keep-alive\r\n\r\n");
            }

            Respond(io_client.socket, "404 Not Found", "text/plain", "Not found");
            return false;
        }

        void Run()
        {
            std::vector<Client> clients;
            std::string frame;
            uint64_t frameVersion = 0;
            while (!m_stop)
            {
                fd_set readable;
                FD_ZERO(&readable);
                FD_SET(m_listen, &readable);
                for (const Client& client : clients)
                    FD_SET(client.socket, &readable);
                timeval timeout = { 0, 15000 };
                if (select(0, &readable, nullptr, nullptr, &timeout) == SOCKET_ERROR)
                    break;

                if (FD_ISSET(m_listen, &readable) && clients.size() < 32)
                {
                    const SOCKET accepted = accept(m_listen, nullptr, nullptr);
                    if (accepted != INVALID_SOCKET)
                    {
                        const BOOL noDelay = TRUE;
                        setsockopt(accepted, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));
                        clients.push_back(Client{ accepted, std::string(), false, 0 });
                    }
                }

                for (size_t index = 0; index < clients.size();)
                {
                    Client& client = clients[index];
                    bool keep = true;
                    if (FD_ISSET(client.socket, &readable))
                    {
                        char buffer[4096];
                        const int received = recv(client.socket, buffer, sizeof(buffer), 0);
                        if (received <= 0)
                            keep = false;
                        else if (!client.streaming)
                        {
                            client.request.append(buffer, static_cast<size_t>(received));
                            keep = Handle(client);
                        }
                    }
                    if (!keep)
                    {
                        closesocket(client.socket);
                        clients[index] = clients.back();
                        clients.pop_back();
                        continue;
                    }
                    ++index;
                }

                {
                    std::lock_guard<std::mutex> lock(m_mutex);
                    if (m_version != frameVersion)
                    {
                        frame = "data: " + m_latest + "\n\n";
                        frameVersion = m_version;
                    }
                }
                for (size_t index = 0; index < clients.size();)
                {
                    Client& client = clients[index];
                    if (client.streaming && client.sentVersion != frameVersion && frameVersion != 0)
                    {
                        client.sentVersion = frameVersion;
                        if (!SendAll(client.socket, frame))
                        {
                            closesocket(client.socket);
                            clients[index] = clients.back();
                            clients.pop_back();
                            continue;
                        }
                    }
                    ++index;
                }
            }
            for (const Client& client : clients)
                closesocket(client.socket);
        }

        std::thread m_thread;
        std::atomic<bool> m_stop{ false };
        SOCKET m_listen = INVALID_SOCKET;
        std::string m_pagePath;
        std::mutex m_mutex;
        std::string m_latest;
        uint64_t m_version = 0;
        std::vector<std::string> m_commands;
    };

    /** @brief The viewer server, global like the observer queue so that its thread never outlives what it reads. */
    ViewerServer g_viewerServer;

    /** @brief Returns the port of the browser viewer. */
    unsigned short GetViewerPort()
    {
        char buffer[16] = {};
        const DWORD length = GetEnvironmentVariableA("SPATIAL_CLUSTERING_DEMO_PORT", buffer, sizeof(buffer));
        const unsigned long port = (length > 0 && length < sizeof(buffer)) ? std::strtoul(buffer, nullptr, 10) : 0;
        return port > 0 && port < 65536 ? static_cast<unsigned short>(port) : kDefaultViewerPort;
    }

    /** @brief Returns the viewer page next to this source file in the repository. */
    std::string GetViewerPagePath()
    {
        const std::string source = __FILE__;
        const size_t slash = source.find_last_of("\\/");
        return (slash == std::string::npos ? std::string(".") : source.substr(0, slash)) + "\\viewer\\index.html";
    }

    /** @brief File the crash report goes to; empty until the page installs the handler. */
    char g_szCrashReportPath[MAX_PATH] = {};

    /** @brief Writes the faulting thread's stack with symbols, so that a crash during an unattended run can be traced. */
    LONG WINAPI WriteCrashReport(EXCEPTION_POINTERS* in_pException)
    {
        FILE* pFile = nullptr;
        if (fopen_s(&pFile, g_szCrashReportPath, "w") != 0 || pFile == nullptr)
            return EXCEPTION_CONTINUE_SEARCH;

        const HANDLE process = GetCurrentProcess();
        const HANDLE thread = GetCurrentThread();
        SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
        SymInitialize(process, nullptr, TRUE);

        const EXCEPTION_RECORD& record = *in_pException->ExceptionRecord;
        fprintf(pFile, "Exception 0x%08lX at %p on thread %lu\n", record.ExceptionCode, record.ExceptionAddress, GetCurrentThreadId());
        if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2)
            fprintf(pFile, "%s address %p\n", record.ExceptionInformation[0] == 0 ? "Reading" : "Writing", reinterpret_cast<void*>(record.ExceptionInformation[1]));

        CONTEXT context = *in_pException->ContextRecord;
        STACKFRAME64 frame = {};
        frame.AddrPC.Offset = context.Rip;
        frame.AddrPC.Mode = AddrModeFlat;
        frame.AddrFrame.Offset = context.Rbp;
        frame.AddrFrame.Mode = AddrModeFlat;
        frame.AddrStack.Offset = context.Rsp;
        frame.AddrStack.Mode = AddrModeFlat;
        for (int depth = 0; depth < 48; ++depth)
        {
            if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, &context, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
                break;
            alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512];
            SYMBOL_INFO* pSymbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
            pSymbol->SizeOfStruct = sizeof(SYMBOL_INFO);
            pSymbol->MaxNameLen = 511;
            DWORD64 displacement = 0;
            const char* szName = SymFromAddr(process, frame.AddrPC.Offset, &displacement, pSymbol) ? pSymbol->Name : "?";
            IMAGEHLP_LINE64 line = {};
            line.SizeOfStruct = sizeof(line);
            DWORD lineDisplacement = 0;
            if (SymGetLineFromAddr64(process, frame.AddrPC.Offset, &lineDisplacement, &line))
                fprintf(pFile, "%2d %s  %s:%lu\n", depth, szName, line.FileName, line.LineNumber);
            else
                fprintf(pFile, "%2d %s  %p\n", depth, szName, reinterpret_cast<void*>(frame.AddrPC.Offset));
        }
        fclose(pFile);
        return EXCEPTION_CONTINUE_SEARCH;
    }
}

// ---------------------------------------------------------------------------------------------
// Page state
// ---------------------------------------------------------------------------------------------

struct SpatialClusteringDemoState
{
    std::vector<ScenarioDef> scenarios = MakeScenarios();
    size_t scenario = 0;                  ///< Index of the running scenario.
    bool playing = false;                 ///< True while the scenario's game objects exist.
    double time = 0.0;                    ///< Scenario time in seconds.
    std::vector<Emitter> emitters;
    std::vector<std::pair<AkGameObjectID, AkUniqueID>> pendingLoops; ///< Loops to post once the emitters have positions.
    std::vector<Vec3> shipCentres;
    std::mt19937 random{ 7 };

    ClusterSettings settings = kPresets[0]; ///< Settings sent to the plug-in.

    // Controls owned by the page, kept to move them when a preset or autorun changes the settings.
    ToggleControl* scenarioControl = nullptr;
    NumericControl* widthControl = nullptr;
    NumericControl* maxDistanceControl = nullptr;
    NumericControl* smoothingControl = nullptr;
    NumericControl* distanceControl = nullptr;
    NumericControl* holdControl = nullptr;
    NumericControl* objectLimitControl = nullptr;
    ToggleControl* weightingControl = nullptr;

    double frameSeconds = 1024.0 / 48000.0;
    std::chrono::steady_clock::time_point lastUpdate;
    double viewerClock = 0.0;             ///< Seconds since the page opened, for pacing the browser viewer.
    double lastViewerFrame = -1.0;        ///< viewerClock when the browser viewer last got a frame.
    std::string viewerStatus;             ///< Where the browser viewer is, or why it could not start.

    std::unordered_map<AkUInt32, int> clusterTracks; ///< Track of each live engine cluster ID.
    int nextTrack = 0;
    std::deque<FrameRecord> history;      ///< Recent frames, or all frames of an autorun measurement.
    AkUInt32 droppedFrames = 0;

    Metrics live;                         ///< Metrics over the last kLiveWindowSeconds.
    double liveMetricsTime = -1.0;

    // Autorun.
    std::string autorunFolder;
    std::vector<AutorunRun> autorunRuns;
    size_t autorunIndex = 0;
    AutorunPhase autorunPhase = AutorunPhase::Gap;
    double autorunPhaseStart = 0.0;
    double autorunClock = 0.0;
    bool autorunDone = false;

    bool Autorun() const { return !autorunFolder.empty(); }
};

namespace
{
    void ApplyParameters(const SpatialClusteringDemoState& in_state)
    {
        const ClusterSettings& settings = in_state.settings;
        AK::SoundEngine::SetRTPCValue(AK::GAME_PARAMETERS::SC_CLUSTERWIDTH, static_cast<AkRtpcValue>(settings.clusterWidth));
        AK::SoundEngine::SetRTPCValue(AK::GAME_PARAMETERS::SC_MAXDISTANCE, static_cast<AkRtpcValue>(settings.maxDistance));
        AK::SoundEngine::SetRTPCValue(AK::GAME_PARAMETERS::SC_SMOOTHINGTIME, static_cast<AkRtpcValue>(settings.smoothingTime));
        AK::SoundEngine::SetRTPCValue(AK::GAME_PARAMETERS::SC_DISTANCESENSITIVITY, static_cast<AkRtpcValue>(settings.distanceSensitivity));
        AK::SoundEngine::SetRTPCValue(AK::GAME_PARAMETERS::SC_HOLDTIME, static_cast<AkRtpcValue>(settings.holdTime));
        AK::SoundEngine::SetRTPCValue(AK::GAME_PARAMETERS::SC_OBJECTLIMIT, static_cast<AkRtpcValue>(settings.objectLimit));
        SetSpatialClusteringDebugLoudnessWeighting(settings.loudnessWeighting);
    }

    /** @brief Moves the sliders and the weighting toggle to the current settings. */
    void SyncControls(const SpatialClusteringDemoState& in_state)
    {
        const ClusterSettings& settings = in_state.settings;
        if (in_state.widthControl == nullptr)
            return;
        in_state.scenarioControl->SetSelectedIndex(static_cast<int>(in_state.scenario));
        in_state.widthControl->SetValue(settings.clusterWidth);
        in_state.maxDistanceControl->SetValue(settings.maxDistance);
        in_state.smoothingControl->SetValue(settings.smoothingTime);
        in_state.distanceControl->SetValue(settings.distanceSensitivity);
        in_state.holdControl->SetValue(settings.holdTime);
        in_state.objectLimitControl->SetValue(settings.objectLimit);
        in_state.weightingControl->SetSelectedIndex(settings.loudnessWeighting ? 1 : 0);
    }

    void SetEmitterPosition(AkGameObjectID in_id, const Vec3& in_position)
    {
        AkVector64 position;
        position.X = in_position.x;
        position.Y = in_position.y;
        position.Z = in_position.z;
        AkVector front;
        front.Zero();
        front.Z = 1.f;
        AkVector top;
        top.Zero();
        top.Y = 1.f;
        AkSoundPosition soundPosition;
        soundPosition.Set(position, front, top);
        AK::SoundEngine::SetPosition(in_id, soundPosition);
    }

    void StopScenario(SpatialClusteringDemoState& io_state)
    {
        for (const Emitter& emitter : io_state.emitters)
        {
            AK::SoundEngine::StopAll(emitter.id);
            AK::SoundEngine::UnregisterGameObj(emitter.id);
        }
        io_state.emitters.clear();
        io_state.playing = false;
    }

    void UpdateEmitters(SpatialClusteringDemoState& io_state)
    {
        const ScenarioDef& scenario = io_state.scenarios[io_state.scenario];
        io_state.shipCentres.resize(scenario.ships.size());
        for (size_t s = 0; s < scenario.ships.size(); ++s)
            io_state.shipCentres[s] = ShipCentre(scenario.ships[s], io_state.time);

        for (Emitter& emitter : io_state.emitters)
        {
            emitter.position = Add(io_state.shipCentres[static_cast<size_t>(emitter.ship)], emitter.offset);
            SetEmitterPosition(emitter.id, emitter.position);
        }
    }

    void StartScenario(SpatialClusteringDemoState& io_state, size_t in_scenario)
    {
        StopScenario(io_state);
        io_state.scenario = in_scenario;
        io_state.time = 0.0;
        io_state.random.seed(static_cast<unsigned>(1000 + in_scenario));
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        auto randomDirection = [&]() {
            const double z = 2.0 * unit(io_state.random) - 1.0;
            const double angle = 2.0 * kPi * unit(io_state.random);
            const double planar = std::sqrt(std::max(0.0, 1.0 - z * z));
            return Vec3{ planar * std::cos(angle), z * 0.3, planar * std::sin(angle) };
        };

        const ScenarioDef& scenario = io_state.scenarios[in_scenario];
        AkGameObjectID nextId = kFirstEmitterId;
        for (size_t s = 0; s < scenario.ships.size(); ++s)
        {
            const ShipDef& ship = scenario.ships[s];
            const double halfSize = ship.size * 0.5;
            auto addEmitter = [&](const Vec3& in_offset, AkUniqueID in_shotEvent, AkUniqueID in_loopEvent) {
                Emitter emitter;
                emitter.id = nextId++;
                emitter.ship = static_cast<int>(s);
                emitter.offset = in_offset;
                emitter.position = Vec3{ 0.0, 0.0, 0.0 };
                emitter.shotEvent = in_shotEvent;
                emitter.intervalMin = ship.intervalMin;
                emitter.intervalMax = ship.intervalMax;
                emitter.nextShot = unit(io_state.random) * ship.intervalMax;
                const std::string name = ship.name + (in_shotEvent != AK_INVALID_UNIQUE_ID ? " turret" : " loop");
                AK::SoundEngine::RegisterGameObj(emitter.id, name.c_str());
                io_state.emitters.push_back(emitter);
                if (in_loopEvent != AK_INVALID_UNIQUE_ID)
                    io_state.pendingLoops.push_back(std::make_pair(emitter.id, in_loopEvent));
            };

            if (ship.whine)
            {
                addEmitter(Vec3{ 0.0, 0.0, 0.0 }, AK_INVALID_UNIQUE_ID, AK::EVENTS::PLAY_SC_WHINE);
                continue;
            }
            for (int e = 0; e < ship.engines; ++e)
            {
                // Engines sit at the back of the ship, which faces the listener's front.
                const Vec3 offset{ (unit(io_state.random) - 0.5) * ship.size * 0.3, (unit(io_state.random) - 0.5) * ship.size * 0.1,
                                   -std::max(ship.minOffset, halfSize * (0.6 + 0.3 * unit(io_state.random))) };
                addEmitter(offset, AK_INVALID_UNIQUE_ID, AK::EVENTS::PLAY_SC_ENGINE);
            }
            for (int t = 0; t < ship.turrets; ++t)
            {
                const double distance = ship.minOffset + (halfSize - ship.minOffset) * (0.2 + 0.8 * unit(io_state.random));
                addEmitter(Scale(Normalize(randomDirection()), distance), ship.shotEvent, AK_INVALID_UNIQUE_ID);
            }
        }

        UpdateEmitters(io_state);
        for (const auto& loop : io_state.pendingLoops)
            AK::SoundEngine::PostEvent(loop.second, loop.first);
        io_state.pendingLoops.clear();
        io_state.playing = true;
        io_state.history.clear();
        io_state.clusterTracks.clear();
        io_state.liveMetricsTime = -1.0;
    }

    void FireShots(SpatialClusteringDemoState& io_state)
    {
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        for (Emitter& emitter : io_state.emitters)
        {
            if (emitter.shotEvent == AK_INVALID_UNIQUE_ID)
                continue;
            while (emitter.nextShot <= io_state.time)
            {
                AK::SoundEngine::PostEvent(emitter.shotEvent, emitter.id);
                emitter.nextShot += emitter.intervalMin + (emitter.intervalMax - emitter.intervalMin) * unit(io_state.random);
            }
        }
    }

    /** @brief Returns the ship whose emitter is nearest to a position. The plug-in sees positions a frame or two late, which is far less than the distance between ships. */
    int FindShip(const SpatialClusteringDemoState& in_state, const Vec3& in_position)
    {
        int ship = -1;
        double best = 1e300;
        for (const Emitter& emitter : in_state.emitters)
        {
            const Vec3 delta = Add(in_position, Scale(emitter.position, -1.0));
            const double distance = Dot(delta, delta);
            if (distance < best)
            {
                best = distance;
                ship = emitter.ship;
            }
        }
        return ship;
    }

    void RecordFrame(SpatialClusteringDemoState& io_state, const ObservedFrame& in_frame)
    {
        FrameRecord record;
        record.time = io_state.time;
        record.shipCentres = io_state.shipCentres;
        const size_t numShips = io_state.shipCentres.size();

        // A cluster ID keeps its track until the engine reports it as new again.
        std::unordered_map<AkUInt32, int> tracks;
        record.clusters.reserve(in_frame.clusters.size());
        for (const ObservedCluster& cluster : in_frame.clusters)
        {
            const auto it = io_state.clusterTracks.find(cluster.id);
            const int track = (cluster.isNew || it == io_state.clusterTracks.end()) ? io_state.nextTrack++ : it->second;
            tracks[cluster.id] = track;
            record.clusters.push_back(ClusterRecord{ track, Vec3{ cluster.x, cluster.y, cluster.z }, cluster.radius, cluster.members, -1, 0 });
        }
        io_state.clusterTracks.swap(tracks);

        record.inputs.reserve(in_frame.inputs.size());
        for (const ObservedInput& input : in_frame.inputs)
        {
            const Vec3 position{ input.x, input.y, input.z };
            record.inputs.push_back(InputRecord{ input.key, FindShip(io_state, position), position, input.loudness, -1, 0.f, -1, 0.f });
        }
        for (const ObservedLink& link : in_frame.links)
        {
            if (link.input >= record.inputs.size() || link.cluster >= record.clusters.size())
                continue;
            InputRecord& input = record.inputs[link.input];
            const int cluster = static_cast<int>(link.cluster);
            if (input.cluster < 0)
            {
                input.cluster = cluster;
                input.gain = link.gain;
            }
            else if (link.gain > input.gain)
            {
                input.fadeCluster = input.cluster;
                input.fadeGain = input.gain;
                input.cluster = cluster;
                input.gain = link.gain;
            }
            else
            {
                input.fadeCluster = cluster;
                input.fadeGain = link.gain;
            }
        }

        // Ships per cluster and clusters per ship, counting each input in the cluster it is mostly in.
        std::vector<std::vector<int>> shipCounts(record.clusters.size(), std::vector<int>(numShips, 0));
        record.clustersPerShip.assign(numShips, 0);
        for (const InputRecord& input : record.inputs)
        {
            if (input.cluster < 0 || input.ship < 0 || static_cast<size_t>(input.ship) >= numShips)
                continue;
            int& count = shipCounts[static_cast<size_t>(input.cluster)][static_cast<size_t>(input.ship)];
            if (count == 0)
                ++record.clustersPerShip[static_cast<size_t>(input.ship)];
            ++count;
        }
        for (size_t c = 0; c < record.clusters.size(); ++c)
        {
            int best = -1;
            int bestCount = 0;
            int ships = 0;
            for (size_t s = 0; s < numShips; ++s)
            {
                const int count = shipCounts[c][s];
                if (count > 0)
                    ++ships;
                if (count > bestCount)
                {
                    bestCount = count;
                    best = static_cast<int>(s);
                }
            }
            record.clusters[c].dominantShip = best;
            record.clusters[c].shipCount = ships;
        }
        io_state.history.push_back(std::move(record));
    }

    void DrainObservedFrames(SpatialClusteringDemoState& io_state)
    {
        std::vector<ObservedFrame> frames;
        {
            std::lock_guard<std::mutex> lock(g_observerQueue.mutex);
            frames.swap(g_observerQueue.frames);
            io_state.droppedFrames += g_observerQueue.dropped;
            g_observerQueue.dropped = 0;
        }
        for (const ObservedFrame& frame : frames)
            RecordFrame(io_state, frame);

        if (!io_state.Autorun())
        {
            const size_t keep = static_cast<size_t>(kLiveWindowSeconds / io_state.frameSeconds) + 1;
            while (io_state.history.size() > keep)
                io_state.history.pop_front();
        }
    }

    std::string WrapText(const std::string& in_text, size_t in_columns)
    {
        std::string out;
        size_t lineLength = 0;
        size_t start = 0;
        while (start < in_text.size())
        {
            size_t end = in_text.find(' ', start);
            if (end == std::string::npos)
                end = in_text.size();
            const std::string word = in_text.substr(start, end - start);
            if (lineLength > 0 && lineLength + 1 + word.size() > in_columns)
            {
                out += '\n';
                lineLength = 0;
            }
            else if (lineLength > 0)
            {
                out += ' ';
                ++lineLength;
            }
            out += word;
            lineLength += word.size();
            start = end + 1;
        }
        return out;
    }

    // -----------------------------------------------------------------------------------------
    // Autorun
    // -----------------------------------------------------------------------------------------

    std::string AutorunPath(const SpatialClusteringDemoState& in_state, const std::string& in_file)
    {
        return in_state.autorunFolder + "\\" + in_file;
    }

    std::string RunName(const SpatialClusteringDemoState& in_state, const AutorunRun& in_run)
    {
        return std::string(in_state.scenarios[in_run.scenario].key) + "_" + in_run.settings.key;
    }

    void StartAutorun(SpatialClusteringDemoState& io_state)
    {
        // SPATIAL_CLUSTERING_DEMO_SCENARIOS can name the scenarios to run, for example "fleet,brawl".
        char filter[256] = {};
        const DWORD filterLength = GetEnvironmentVariableA("SPATIAL_CLUSTERING_DEMO_SCENARIOS", filter, sizeof(filter));
        const std::string scenarios = (filterLength > 0 && filterLength < sizeof(filter)) ? "," + std::string(filter) + "," : std::string();

        for (size_t s = 0; s < io_state.scenarios.size(); ++s)
        {
            if (!scenarios.empty() && scenarios.find("," + std::string(io_state.scenarios[s].key) + ",") == std::string::npos)
                continue;
            for (const ClusterSettings& settings : kAutorunSettings)
                io_state.autorunRuns.push_back(AutorunRun{ s, settings });
        }

        std::ofstream results(AutorunPath(io_state, "results.csv"), std::ios::trunc);
        results << "scenario,settings,clusterWidth,maxDistance,smoothingMs,distanceSensitivity,holdTimeMs,objectLimit,weighting,frames,"
                   "droppedFrames,inputs,outputsMean,outputsMax,wobbleRmsDeg,backForthDegPerSec,stepP99Deg,stepMaxDeg,mixedPercent,"
                   "clustersPerShip,offsetMeanDeg,offsetP95Deg,movesPerSec\n";

        // The page measures what the plug-in does; nobody needs to hear thirty runs.
        AK::SoundEngine::SetOutputVolume(AK::SoundEngine::GetOutputID(AK_INVALID_UNIQUE_ID, 0), 0.f);
        io_state.autorunPhase = AutorunPhase::Gap;
        io_state.autorunPhaseStart = 0.0;
        io_state.autorunClock = 0.0;
    }

    void FinishAutorunRun(SpatialClusteringDemoState& io_state)
    {
        const AutorunRun& run = io_state.autorunRuns[io_state.autorunIndex];
        const Metrics metrics = ComputeMetrics(io_state.history, io_state.frameSeconds);

        const ClusterSettings& settings = run.settings;
        char line[512];
        snprintf(line, sizeof(line), "%s,%s,%.0f,%.0f,%.0f,%.2f,%.0f,%.0f,%s,%zu,%u,%.1f,%.2f,%u,%.3f,%.3f,%.3f,%.3f,%.1f,%.3f,%.3f,%.3f,%.3f\n",
                 io_state.scenarios[run.scenario].key, settings.key, settings.clusterWidth, settings.maxDistance, settings.smoothingTime,
                 settings.distanceSensitivity, settings.holdTime, settings.objectLimit, settings.loudnessWeighting ? "loudness" : "count",
                 metrics.frames, io_state.droppedFrames, metrics.inputs, metrics.outputsMean, metrics.outputsMax, metrics.wobbleRms, metrics.backForth,
                 metrics.stepP99, metrics.stepMax, metrics.mixedPercent, metrics.clustersPerShip, metrics.offsetMean, metrics.offsetP95,
                 metrics.movesPerSecond);
        std::ofstream(AutorunPath(io_state, "results.csv"), std::ios::app) << line;

        // Every cluster and ship position of the run, for plotting azimuth over time.
        std::ofstream trace(AutorunPath(io_state, "trace_" + RunName(io_state, run) + ".csv"), std::ios::trunc);
        trace << "frame,time,kind,id,azimuthDeg,elevationDeg,distance,members,radiusDeg,dominantShip,shipCount\n";
        for (size_t f = 0; f < io_state.history.size(); ++f)
        {
            const FrameRecord& frame = io_state.history[f];
            for (size_t s = 0; s < frame.shipCentres.size(); ++s)
            {
                const Vec3& centre = frame.shipCentres[s];
                snprintf(line, sizeof(line), "%zu,%.4f,ship,%zu,%.3f,%.3f,%.1f,0,0,%zu,1\n", f, frame.time, s, Azimuth(centre),
                         Elevation(centre), Length(centre), s);
                trace << line;
            }
            for (const ClusterRecord& cluster : frame.clusters)
            {
                snprintf(line, sizeof(line), "%zu,%.4f,cluster,%d,%.3f,%.3f,%.1f,%u,%.2f,%d,%d\n", f, frame.time, cluster.track,
                         Azimuth(cluster.position), Elevation(cluster.position), Length(cluster.position), cluster.members, cluster.radius,
                         cluster.dominantShip, cluster.shipCount);
                trace << line;
            }
        }
    }

    void AdvanceAutorun(SpatialClusteringDemoState& io_state, double in_deltaSeconds)
    {
        io_state.autorunClock += in_deltaSeconds;
        const double elapsed = io_state.autorunClock - io_state.autorunPhaseStart;
        switch (io_state.autorunPhase)
        {
        case AutorunPhase::Gap:
            if (elapsed < kAutorunGapSeconds)
                break;
            if (io_state.autorunIndex >= io_state.autorunRuns.size())
            {
                io_state.autorunDone = true;
                break;
            }
            io_state.settings = io_state.autorunRuns[io_state.autorunIndex].settings;
            ApplyParameters(io_state);
            SyncControls(io_state);
            StartScenario(io_state, io_state.autorunRuns[io_state.autorunIndex].scenario);
            io_state.droppedFrames = 0;
            io_state.autorunPhase = AutorunPhase::Warmup;
            io_state.autorunPhaseStart = io_state.autorunClock;
            break;
        case AutorunPhase::Warmup:
            if (elapsed < kAutorunWarmupSeconds)
                break;
            io_state.history.clear();
            io_state.droppedFrames = 0;
            io_state.autorunPhase = AutorunPhase::Measure;
            io_state.autorunPhaseStart = io_state.autorunClock;
            break;
        case AutorunPhase::Measure:
            if (elapsed < kAutorunMeasureSeconds)
                break;
            FinishAutorunRun(io_state);
            StopScenario(io_state);
            io_state.history.clear();
            ++io_state.autorunIndex;
            io_state.autorunPhase = AutorunPhase::Gap;
            io_state.autorunPhaseStart = io_state.autorunClock;
            break;
        }
    }

    // -----------------------------------------------------------------------------------------
    // Browser viewer frames and commands
    // -----------------------------------------------------------------------------------------

    void AppendJsonString(std::string& io_json, const std::string& in_text)
    {
        io_json += '"';
        for (char character : in_text)
        {
            if (character == '"' || character == '\\')
            {
                io_json += '\\';
                io_json += character;
            }
            else if (static_cast<unsigned char>(character) >= 0x20)
                io_json += character;
        }
        io_json += '"';
    }

    void AppendSettings(std::string& io_json, const ClusterSettings& in_settings)
    {
        char text[256];
        snprintf(text, sizeof(text),
                 "\"clusterWidth\":%g,\"maxDistance\":%g,\"smoothingTime\":%g,\"distanceSensitivity\":%g,\"holdTime\":%g,"
                 "\"objectLimit\":%g,\"loudness\":%s",
                 in_settings.clusterWidth, in_settings.maxDistance, in_settings.smoothingTime, in_settings.distanceSensitivity,
                 in_settings.holdTime, in_settings.objectLimit, in_settings.loudnessWeighting ? "true" : "false");
        io_json += text;
    }

    /** @brief Builds the frame the browser viewer draws: settings, ships, inputs, clusters and the live metrics. */
    std::string BuildViewerFrame(const SpatialClusteringDemoState& in_state)
    {
        std::string json;
        json.reserve(8192);
        char text[256];
        const ScenarioDef& scenario = in_state.scenarios[in_state.scenario];

        snprintf(text, sizeof(text), "{\"time\":%.3f,\"frameMs\":%.2f,\"autorun\":%s,\"scenario\":%zu,\"scenarios\":[", in_state.time,
                 in_state.frameSeconds * 1000.0, in_state.Autorun() ? "true" : "false", in_state.scenario);
        json += text;
        for (size_t s = 0; s < in_state.scenarios.size(); ++s)
        {
            if (s > 0)
                json += ',';
            AppendJsonString(json, in_state.scenarios[s].name);
        }
        json += "],\"description\":";
        AppendJsonString(json, scenario.description);

        json += ",\"settings\":{";
        AppendSettings(json, in_state.settings);
        json += "},\"presets\":[";
        for (size_t p = 0; p < sizeof(kPresets) / sizeof(kPresets[0]); ++p)
        {
            json += p > 0 ? ",{\"name\":" : "{\"name\":";
            AppendJsonString(json, kPresets[p].name);
            json += ',';
            AppendSettings(json, kPresets[p]);
            json += '}';
        }

        json += "],\"ships\":[";
        const std::vector<Vec3>& centres = in_state.history.empty() ? in_state.shipCentres : in_state.history.back().shipCentres;
        for (size_t s = 0; s < scenario.ships.size(); ++s)
        {
            const Vec3 centre = s < centres.size() ? centres[s] : Vec3{ 0.0, 0.0, 0.0 };
            json += s > 0 ? ",{\"name\":" : "{\"name\":";
            AppendJsonString(json, scenario.ships[s].name);
            snprintf(text, sizeof(text), ",\"p\":[%.2f,%.2f,%.2f]}", centre.x, centre.y, centre.z);
            json += text;
        }

        // Inputs as [x, y, z, ship, loudness, cluster, gain, fade cluster, fade gain] and clusters as
        // [track, x, y, z, angular radius, members, main ship, ships], to keep each frame small.
        json += "],\"inputs\":[";
        if (!in_state.history.empty())
        {
            const FrameRecord& frame = in_state.history.back();
            for (size_t i = 0; i < frame.inputs.size(); ++i)
            {
                const InputRecord& input = frame.inputs[i];
                snprintf(text, sizeof(text), "%s[%.2f,%.2f,%.2f,%d,%.4f,%d,%.3f,%d,%.3f]", i > 0 ? "," : "", input.position.x,
                         input.position.y, input.position.z, input.ship, input.loudness, input.cluster, input.gain, input.fadeCluster,
                         input.fadeGain);
                json += text;
            }
            json += "],\"clusters\":[";
            for (size_t c = 0; c < frame.clusters.size(); ++c)
            {
                const ClusterRecord& cluster = frame.clusters[c];
                snprintf(text, sizeof(text), "%s[%d,%.2f,%.2f,%.2f,%.3f,%u,%d,%d]", c > 0 ? "," : "", cluster.track, cluster.position.x,
                         cluster.position.y, cluster.position.z, cluster.radius, cluster.members, cluster.dominantShip, cluster.shipCount);
                json += text;
            }
        }
        else
        {
            json += "],\"clusters\":[";
        }

        const Metrics& live = in_state.live;
        snprintf(text, sizeof(text),
                 "],\"metrics\":{\"wobble\":%.3f,\"backForth\":%.3f,\"stepP99\":%.3f,\"stepMax\":%.3f,\"mixed\":%.1f,"
                 "\"perShip\":%.2f,\"offsetMean\":%.3f,\"offsetP95\":%.3f}}",
                 live.wobbleRms, live.backForth, live.stepP99, live.stepMax, live.mixedPercent, live.clustersPerShip, live.offsetMean,
                 live.offsetP95);
        json += text;
        return json;
    }

    /** @brief Applies one "name=value" command from the browser viewer. */
    void ApplyViewerCommand(SpatialClusteringDemoState& io_state, const std::string& in_command)
    {
        const size_t equals = in_command.find('=');
        if (equals == std::string::npos || io_state.Autorun())
            return;
        const std::string name = in_command.substr(0, equals);
        const double value = std::strtod(in_command.c_str() + equals + 1, nullptr);
        if (!std::isfinite(value))
            return;

        ClusterSettings& settings = io_state.settings;
        if (name == "scenario")
        {
            if (value >= 0.0 && value < static_cast<double>(io_state.scenarios.size()))
                StartScenario(io_state, static_cast<size_t>(value));
        }
        else if (name == "preset")
        {
            if (value >= 0.0 && value < static_cast<double>(sizeof(kPresets) / sizeof(kPresets[0])))
                settings = kPresets[static_cast<size_t>(value)];
        }
        else if (name == "clusterWidth")
            settings.clusterWidth = std::max(0.0, std::min(15.0, value));
        else if (name == "maxDistance")
            settings.maxDistance = std::max(0.0, std::min(10000.0, value));
        else if (name == "smoothingTime")
            settings.smoothingTime = std::max(0.0, std::min(2000.0, value));
        else if (name == "distanceSensitivity")
            settings.distanceSensitivity = std::max(0.0, std::min(1.0, value));
        else if (name == "holdTime")
            settings.holdTime = std::max(0.0, std::min(2000.0, value));
        else if (name == "objectLimit")
            settings.objectLimit = std::round(std::max(0.0, std::min(64.0, value)));
        else if (name == "loudness")
            settings.loudnessWeighting = value != 0.0;
        else
            return;
        ApplyParameters(io_state);
        SyncControls(io_state);
    }
}

// ---------------------------------------------------------------------------------------------
// Page
// ---------------------------------------------------------------------------------------------

DemoSpatialClustering::DemoSpatialClustering(Menu* in_pParentMenu)
    : Page(in_pParentMenu, "Spatial Clustering Demo")
    , m_pState(new SpatialClusteringDemoState())
{
    m_szHelp =
        "Ships fly around the listener at EVE distances. Their engines and turrets play through "
        "a bus with the Spatial Clustering plug-in, and the view shows what the plug-in does with them.\n\n"
        "View: the listener is in the centre, facing up. Distance is on a log scale with rings at "
        "100 m, 1 km, 5 km, 10 km and 20 km, so directions are exact.\n"
        "  - Coloured crosses are inputs, one colour per ship; squares are the ship centres.\n"
        "  - White circles are cluster outputs, with their angular width as an arc and a yellow "
        "trail of the last 1.5 s. A steady cluster has a short, smooth trail; a jittering one scribbles.\n"
        "  - Lines link each input to the cluster it is mixed into.\n\n"
        "Metrics over the last 5 s: wobble is the RMS angle between a cluster and its own 0.5 s "
        "moving average; back-and-forth is how many degrees per second a cluster moves and then undoes.\n\n"
        "Use LEFT/RIGHT to change the scenario and the plug-in parameters.";
}

DemoSpatialClustering::~DemoSpatialClustering()
{
    delete m_pState;
}

bool DemoSpatialClustering::Init()
{
    AkBankID bankID;
    if (AK::SoundEngine::LoadBank(SPATIAL_CLUSTERING_DEMO_BANK, bankID) != AK_Success)
    {
        SetLoadFileErrorMessage(SPATIAL_CLUSTERING_DEMO_BANK);
        return false;
    }

    SpatialClusteringDemoState& state = *m_pState;
    AkAudioSettings settings;
    if (AK::SoundEngine::GetAudioSettings(settings) == AK_Success && settings.uNumSamplesPerSecond > 0)
        state.frameSeconds = static_cast<double>(settings.uNumSamplesPerFrame) / static_cast<double>(settings.uNumSamplesPerSecond);

    SetEmitterPosition(LISTENER_ID, Vec3{ 0.0, 0.0, 0.0 });

    {
        std::lock_guard<std::mutex> lock(g_observerQueue.mutex);
        g_observerQueue.frames.clear();
        g_observerQueue.dropped = 0;
    }
    SetSpatialClusteringDebugObserver(&ObserveFrame, &g_observerQueue);

    const unsigned short port = GetViewerPort();
    char status[128];
    if (g_viewerServer.Start(port, GetViewerPagePath()))
        snprintf(status, sizeof(status), "Browser view: http://localhost:%u", static_cast<unsigned>(port));
    else
        snprintf(status, sizeof(status), "The browser view could not open port %u", static_cast<unsigned>(port));
    state.viewerStatus = status;

    state.autorunFolder = GetAutorunFolder();
    if (g_szCrashReportPath[0] == '\0')
    {
        const std::string report = state.Autorun() ? AutorunPath(state, "crash.txt") : std::string("SpatialClusteringDemoCrash.txt");
        snprintf(g_szCrashReportPath, sizeof(g_szCrashReportPath), "%s", report.c_str());
        SetUnhandledExceptionFilter(&WriteCrashReport);
    }
    ApplyParameters(state);
    if (state.Autorun())
        StartAutorun(state);
    else
        StartScenario(state, 0);
    state.lastUpdate = std::chrono::steady_clock::now();

    return Page::Init();
}

void DemoSpatialClustering::Release()
{
    g_viewerServer.Stop();
    SetSpatialClusteringDebugObserver(nullptr, nullptr);
    StopScenario(*m_pState);
    if (m_pState->Autorun())
        AK::SoundEngine::SetOutputVolume(AK::SoundEngine::GetOutputID(AK_INVALID_UNIQUE_ID, 0), 1.f);
    AK::SoundEngine::UnloadBank(SPATIAL_CLUSTERING_DEMO_BANK, NULL);
    Page::Release();
}

bool DemoSpatialClustering::Update()
{
    SpatialClusteringDemoState& state = *m_pState;
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    const double deltaSeconds = std::min(0.1, std::chrono::duration<double>(now - state.lastUpdate).count());
    state.lastUpdate = now;

    if (state.playing)
    {
        state.time += deltaSeconds;
        UpdateEmitters(state);
        FireShots(state);
    }
    DrainObservedFrames(state);

    std::vector<std::string> commands;
    g_viewerServer.TakeCommands(commands);
    for (const std::string& command : commands)
        ApplyViewerCommand(state, command);
    state.viewerClock += deltaSeconds;
    if (state.viewerClock - state.lastViewerFrame >= kViewerFrameInterval)
    {
        state.lastViewerFrame = state.viewerClock;
        g_viewerServer.Publish(BuildViewerFrame(state));
    }

    if (state.Autorun())
    {
        AdvanceAutorun(state, deltaSeconds);
        if (state.autorunDone)
            m_pParentMenu->QuitApplication();
    }
    else if (state.liveMetricsTime < 0.0 || state.time - state.liveMetricsTime >= kLiveMetricsInterval)
    {
        state.live = ComputeMetrics(state.history, state.frameSeconds);
        state.liveMetricsTime = state.time;
    }

    return Page::Update();
}

void DemoSpatialClustering::Draw()
{
    Page::Draw();

    const SpatialClusteringDemoState& state = *m_pState;
    const int width = m_pParentMenu->GetWidth();
    const int height = m_pParentMenu->GetHeight();
    const int lineHeight = GetLineHeight(DrawStyle_Text);

    View view;
    view.radius = std::min(width * 0.27, height * 0.42);
    view.centreX = width - view.radius - width * 0.02;
    view.centreY = height * 0.53;
    const int centreX = static_cast<int>(view.centreX);
    const int centreY = static_cast<int>(view.centreY);

    // Lines are drawn most important first, so a busy frame loses trail segments rather than clusters.
    g_iLineBudget = kMaxLinesPerFrame;

    // Distance rings and 30 degree spokes.
    const double rings[] = { 100.0, 1000.0, 5000.0, 10000.0, 20000.0 };
    const char* ringLabels[] = { "100 m", "1 km", "5 km", "10 km", "20 km" };
    for (size_t r = 0; r < sizeof(rings) / sizeof(rings[0]); ++r)
    {
        const double pixels = view.DistanceToPixels(rings[r]);
        Circle(centreX, centreY, pixels, kGridColor, 48);
        DrawTextOnScreen(ringLabels[r], centreX + 3, centreY - static_cast<int>(pixels) - lineHeight, DrawStyle_Text);
    }
    for (int degrees = 0; degrees < 360; degrees += 30)
    {
        const double angle = degrees / kDegreesPerRadian;
        Line(centreX, centreY, centreX + static_cast<int>(view.radius * std::sin(angle)), centreY - static_cast<int>(view.radius * std::cos(angle)), kGridColor);
    }
    Line(centreX - 5, centreY + 5, centreX, centreY - 7, kClusterColor);
    Line(centreX, centreY - 7, centreX + 5, centreY + 5, kClusterColor);

    // A value bar beside each slider, between the control labels and the view.
    NumericControl* const sliders[] = { state.widthControl, state.maxDistanceControl, state.smoothingControl,
                                        state.distanceControl, state.holdControl, state.objectLimitControl };
    const int controlHeight = GetLineHeight(DrawStyle_Control);
    const int barStart = static_cast<int>(width * 0.40);
    const int barEnd = static_cast<int>(width * 0.47);
    for (NumericControl* pSlider : sliders)
    {
        if (pSlider == nullptr)
            continue;
        int sliderX = 0;
        int sliderY = 0;
        pSlider->GetPosition(sliderX, sliderY);
        const double span = pSlider->GetMaxValue() - pSlider->GetMinValue();
        const double share = span > 0.0 ? (pSlider->GetValue() - pSlider->GetMinValue()) / span : 0.0;
        const int barY = sliderY + controlHeight / 2;
        const int filled = barStart + static_cast<int>((barEnd - barStart) * std::max(0.0, std::min(1.0, share)));
        Line(barStart, barY, barEnd, barY, kGridColor);
        for (int offset = -1; offset <= 1; ++offset)
            Line(barStart, barY + offset, filled, barY + offset, kZoneColor);
    }

    const ScenarioDef& scenario = state.scenarios[state.scenario];
    // The text starts below the last control.
    const int textX = width / 16;
    int textY = static_cast<int>(height * 0.45);
    if (!m_Controls.empty())
    {
        int controlX = 0;
        int controlY = 0;
        m_Controls.back()->GetPosition(controlX, controlY);
        textY = controlY + GetLineHeight(DrawStyle_Control) + lineHeight / 2;
    }
    char text[512];

    // The text column stays left of the view, about 70 characters wide with the setup's smaller text.
    const size_t columns = 70;
    DrawTextOnScreen(state.viewerStatus.c_str(), textX, textY, DrawStyle_Text);
    textY += lineHeight;
    if (state.Autorun())
    {
        const size_t run = std::min(state.autorunIndex + 1, state.autorunRuns.size());
        snprintf(text, sizeof(text), "Autorun %zu of %zu, sound muted", run, state.autorunRuns.size());
        DrawTextOnScreen(text, textX, textY, DrawStyle_Text);
        textY += lineHeight;
    }
    const std::string description = WrapText(scenario.description, columns);
    DrawTextOnScreen(description.c_str(), textX, textY, DrawStyle_Text);
    textY += lineHeight * (1 + static_cast<int>(std::count(description.begin(), description.end(), '\n'))) + lineHeight / 2;

    if (state.history.empty())
    {
        DrawTextOnScreen("Waiting for the plug-in's first frame...", textX, textY, DrawStyle_Text);
        return;
    }
    const FrameRecord& frame = state.history.back();

    // Ship centres.
    for (size_t s = 0; s < frame.shipCentres.size() && s < scenario.ships.size(); ++s)
    {
        int x = 0;
        int y = 0;
        view.ToScreen(frame.shipCentres[s], x, y);
        const Color color = ShipColor(static_cast<int>(s));
        Line(x - 3, y - 3, x + 3, y - 3, color);
        Line(x + 3, y - 3, x + 3, y + 3, color);
        Line(x + 3, y + 3, x - 3, y + 3, color);
        Line(x - 3, y + 3, x - 3, y - 3, color);
        DrawTextOnScreen(scenario.ships[s].name.c_str(), x + 6, y + 2, DrawStyle_Text);
    }

    // Inputs and the links into their clusters.
    std::vector<int> clusterX(frame.clusters.size());
    std::vector<int> clusterY(frame.clusters.size());
    for (size_t c = 0; c < frame.clusters.size(); ++c)
        view.ToScreen(frame.clusters[c].position, clusterX[c], clusterY[c]);
    for (const InputRecord& input : frame.inputs)
    {
        int x = 0;
        int y = 0;
        view.ToScreen(input.position, x, y);
        const Color color = ShipColor(input.ship);
        if (input.cluster >= 0)
            Line(x, y, clusterX[static_cast<size_t>(input.cluster)], clusterY[static_cast<size_t>(input.cluster)], Dim(color, 0.3f + 0.3f * input.gain));
        if (input.fadeCluster >= 0)
            Line(x, y, clusterX[static_cast<size_t>(input.fadeCluster)], clusterY[static_cast<size_t>(input.fadeCluster)], Dim(color, 0.3f));
        const int arm = 2 + static_cast<int>(std::max(0.0, std::min(3.0, std::log10(std::max(1e-6, static_cast<double>(input.loudness)) * 1000.0))));
        Line(x - arm, y, x + arm, y, color);
        Line(x, y - arm, x, y + arm, color);
    }

    // An arc across the given half angle in degrees around an azimuth, at a distance in pixels from the listener.
    auto arc = [&](double in_azimuth, double in_halfDegrees, double in_pixels, const Color& in_color) {
        const double halfWidth = std::min(180.0, in_halfDegrees) / kDegreesPerRadian;
        const int segments = 8;
        int arcX = 0;
        int arcY = 0;
        for (int i = 0; i <= segments; ++i)
        {
            const double angle = in_azimuth - halfWidth + 2.0 * halfWidth * i / segments;
            const int x = centreX + static_cast<int>(in_pixels * std::sin(angle));
            const int y = centreY - static_cast<int>(in_pixels * std::cos(angle));
            if (i > 0)
                Line(arcX, arcY, x, y, in_color);
            arcX = x;
            arcY = y;
        }
    };

    // Clusters. The blue arc just outside is the zone an input must be in to join, which Max Distance
    // narrows at range; the white arc is how wide the cluster's inputs actually spread.
    for (size_t c = 0; c < frame.clusters.size(); ++c)
    {
        const ClusterRecord& cluster = frame.clusters[c];
        const double range = Length(cluster.position);
        const double pixels = view.DistanceToPixels(range);
        const double azimuth = std::atan2(cluster.position.x, cluster.position.z);
        if (pixels > 1.0)
        {
            double joinDegrees = state.settings.clusterWidth;
            if (state.settings.maxDistance > 0.0 && range > 1.0)
                joinDegrees = std::min(joinDegrees, std::atan(state.settings.maxDistance / range) * kDegreesPerRadian);
            if (joinDegrees > 0.2)
                arc(azimuth, joinDegrees, pixels + 7.0, kZoneColor);
            if (cluster.radius > 0.5f)
                arc(azimuth, static_cast<double>(cluster.radius), pixels, Dim(kClusterColor, 0.45f));
        }
        Circle(clusterX[c], clusterY[c], 4.0 + 1.5 * std::sqrt(static_cast<double>(cluster.members)), kClusterColor);
    }

    // Trails, newest segments first, through every third frame.
    const size_t trailStride = 3;
    for (size_t c = 0; c < frame.clusters.size(); ++c)
    {
        const ClusterRecord& cluster = frame.clusters[c];
        int lastX = clusterX[c];
        int lastY = clusterY[c];
        for (size_t f = state.history.size() - 1; f >= trailStride;)
        {
            f -= trailStride;
            const FrameRecord& older = state.history[f];
            if (older.time < frame.time - kTrailSeconds)
                break;
            for (const ClusterRecord& past : older.clusters)
            {
                if (past.track != cluster.track)
                    continue;
                int x = 0;
                int y = 0;
                view.ToScreen(past.position, x, y);
                Line(lastX, lastY, x, y, kTrailColor);
                lastX = x;
                lastY = y;
                break;
            }
        }
    }

    // Metrics.
    const Metrics live = state.Autorun() ? Metrics() : state.live;
    snprintf(text, sizeof(text), "Inputs %zu   Clusters %zu   Frame %.1f ms   %.0f s   %s weights", frame.inputs.size(), frame.clusters.size(),
             state.frameSeconds * 1000.0, state.time, state.settings.loudnessWeighting ? "Loudness" : "Count");
    DrawTextOnScreen(text, textX, textY, DrawStyle_Text);
    textY += lineHeight;
    if (!state.Autorun())
    {
        snprintf(text, sizeof(text), "Last 5 s: wobble %.2f deg, back-and-forth %.2f deg/s", live.wobbleRms, live.backForth);
        DrawTextOnScreen(text, textX, textY, DrawStyle_Text);
        textY += lineHeight;
        snprintf(text, sizeof(text), "Step per frame: 99%% %.2f deg, max %.2f deg", live.stepP99, live.stepMax);
        DrawTextOnScreen(text, textX, textY, DrawStyle_Text);
        textY += lineHeight;
        snprintf(text, sizeof(text), "Off its main ship by %.2f deg (95%%: %.2f deg)", live.offsetMean, live.offsetP95);
        DrawTextOnScreen(text, textX, textY, DrawStyle_Text);
        textY += lineHeight;
        snprintf(text, sizeof(text), "Ships mixed %.0f%%   Clusters per ship %.2f", live.mixedPercent, live.clustersPerShip);
        DrawTextOnScreen(text, textX, textY, DrawStyle_Text);
        textY += lineHeight;
    }

    // The largest clusters, with the ships in them and how fast they turn.
    std::vector<size_t> order(frame.clusters.size());
    for (size_t c = 0; c < order.size(); ++c)
        order[c] = c;
    std::sort(order.begin(), order.end(), [&frame](size_t in_a, size_t in_b) { return frame.clusters[in_a].members > frame.clusters[in_b].members; });
    textY += lineHeight / 2;
    for (size_t i = 0; i < order.size() && i < 5; ++i)
    {
        const size_t c = order[i];
        const ClusterRecord& cluster = frame.clusters[c];
        std::vector<int> counts(scenario.ships.size(), 0);
        for (const InputRecord& input : frame.inputs)
        {
            if (input.cluster == static_cast<int>(c) && input.ship >= 0 && static_cast<size_t>(input.ship) < counts.size())
                ++counts[static_cast<size_t>(input.ship)];
        }
        std::string ships;
        for (size_t s = 0; s < counts.size(); ++s)
        {
            if (counts[s] == 0)
                continue;
            if (!ships.empty())
                ships += ", ";
            ships += scenario.ships[s].name + " " + std::to_string(counts[s]);
        }

        double speed = 0.0;
        for (size_t f = state.history.size() - 1; f-- > 0;)
        {
            const FrameRecord& older = state.history[f];
            if (frame.time - older.time < 0.5)
                continue;
            for (const ClusterRecord& past : older.clusters)
            {
                if (past.track == cluster.track && frame.time > older.time)
                    speed = AngleBetween(past.position, cluster.position) / (frame.time - older.time);
            }
            break;
        }
        snprintf(text, sizeof(text), "#%d: %.1f deg wide, turning %.1f deg/s: %s", cluster.track, static_cast<double>(cluster.radius),
                 speed, ships.c_str());
        const std::string wrapped = WrapText(text, columns);
        DrawTextOnScreen(wrapped.c_str(), textX, textY, DrawStyle_Text);
        textY += lineHeight * (1 + static_cast<int>(std::count(wrapped.begin(), wrapped.end(), '\n')));
    }
}

void DemoSpatialClustering::InitControls()
{
    ToggleControl* scenarioControl = new ToggleControl(*this);
    scenarioControl->SetLabel("Scenario:");
    for (const ScenarioDef& scenario : m_pState->scenarios)
        scenarioControl->AddOption(scenario.name);
    scenarioControl->SetDelegate((PageMFP)&DemoSpatialClustering::OnScenarioChanged);
    m_Controls.push_back(scenarioControl);
    m_pState->scenarioControl = scenarioControl;

    ToggleControl* presetControl = new ToggleControl(*this);
    presetControl->SetLabel("Preset:");
    for (const ClusterSettings& preset : kPresets)
        presetControl->AddOption(preset.name);
    presetControl->SetDelegate((PageMFP)&DemoSpatialClustering::OnPresetChanged);
    m_Controls.push_back(presetControl);

    // Sliders: drag with the mouse or use LEFT/RIGHT.
    auto addSlider = [this](const char* in_szLabel, double in_min, double in_max, double in_step, PageMFP in_delegate) {
        NumericControl* pControl = new NumericControl(*this);
        pControl->SetLabel(in_szLabel);
        pControl->SetMinValue(in_min);
        pControl->SetMaxValue(in_max);
        pControl->SetIncrement(in_step);
        pControl->SetDelegate(in_delegate);
        m_Controls.push_back(pControl);
        return pControl;
    };
    SpatialClusteringDemoState& state = *m_pState;
    state.widthControl = addSlider("Cluster Width (deg):", 0.0, 15.0, 1.0, (PageMFP)&DemoSpatialClustering::OnClusterWidthChanged);
    state.maxDistanceControl = addSlider("Max Distance (m):", 0.0, 10000.0, 100.0, (PageMFP)&DemoSpatialClustering::OnMaxDistanceChanged);
    state.smoothingControl = addSlider("Smoothing Time (ms):", 0.0, 1000.0, 25.0, (PageMFP)&DemoSpatialClustering::OnSmoothingTimeChanged);
    state.distanceControl = addSlider("Distance Sensitivity:", 0.0, 1.0, 0.05, (PageMFP)&DemoSpatialClustering::OnDistanceSensitivityChanged);
    state.holdControl = addSlider("Hold Time (ms):", 0.0, 2000.0, 50.0, (PageMFP)&DemoSpatialClustering::OnHoldTimeChanged);
    state.objectLimitControl = addSlider("Object Limit:", 0.0, 64.0, 1.0, (PageMFP)&DemoSpatialClustering::OnObjectLimitChanged);

    state.weightingControl = new ToggleControl(*this);
    state.weightingControl->SetLabel("Weighting:");
    state.weightingControl->AddOption("Count (fixed)");
    state.weightingControl->AddOption("Loudness (3.0.0, debug)");
    state.weightingControl->SetDelegate((PageMFP)&DemoSpatialClustering::OnWeightingChanged);
    m_Controls.push_back(state.weightingControl);

    SyncControls(state);
}

void DemoSpatialClustering::OnPresetChanged(void* in_pSender, ControlEvent*)
{
    if (m_pState->Autorun())
        return;
    const int index = static_cast<ToggleControl*>(in_pSender)->SelectedIndex();
    if (index >= 0 && static_cast<size_t>(index) < sizeof(kPresets) / sizeof(kPresets[0]))
        m_pState->settings = kPresets[index];
    SyncControls(*m_pState);
    ApplyParameters(*m_pState);
}

void DemoSpatialClustering::OnScenarioChanged(void* in_pSender, ControlEvent*)
{
    if (m_pState->Autorun())
        return;
    StartScenario(*m_pState, static_cast<size_t>(static_cast<ToggleControl*>(in_pSender)->SelectedIndex()));
}

void DemoSpatialClustering::OnClusterWidthChanged(void* in_pSender, ControlEvent*)
{
    m_pState->settings.clusterWidth = static_cast<NumericControl*>(in_pSender)->GetValue();
    ApplyParameters(*m_pState);
}

void DemoSpatialClustering::OnMaxDistanceChanged(void* in_pSender, ControlEvent*)
{
    m_pState->settings.maxDistance = static_cast<NumericControl*>(in_pSender)->GetValue();
    ApplyParameters(*m_pState);
}

void DemoSpatialClustering::OnSmoothingTimeChanged(void* in_pSender, ControlEvent*)
{
    m_pState->settings.smoothingTime = static_cast<NumericControl*>(in_pSender)->GetValue();
    ApplyParameters(*m_pState);
}

void DemoSpatialClustering::OnDistanceSensitivityChanged(void* in_pSender, ControlEvent*)
{
    m_pState->settings.distanceSensitivity = static_cast<NumericControl*>(in_pSender)->GetValue();
    ApplyParameters(*m_pState);
}

void DemoSpatialClustering::OnHoldTimeChanged(void* in_pSender, ControlEvent*)
{
    m_pState->settings.holdTime = static_cast<NumericControl*>(in_pSender)->GetValue();
    ApplyParameters(*m_pState);
}

void DemoSpatialClustering::OnObjectLimitChanged(void* in_pSender, ControlEvent*)
{
    m_pState->settings.objectLimit = static_cast<NumericControl*>(in_pSender)->GetValue();
    ApplyParameters(*m_pState);
}

void DemoSpatialClustering::OnWeightingChanged(void* in_pSender, ControlEvent*)
{
    m_pState->settings.loudnessWeighting = static_cast<ToggleControl*>(in_pSender)->SelectedIndex() == 1;
    ApplyParameters(*m_pState);
}

/** @brief Creates the page; declared in BaseMenuPage.cpp by tools/integration-demo/setup.py. */
Page* CreateDemoSpatialClustering(Menu* in_pParentMenu)
{
    return new DemoSpatialClustering(in_pParentMenu);
}

/** @brief Returns true when SPATIAL_CLUSTERING_DEMO_AUTORUN names an output folder. */
/**
 * @brief Returns true when the page opens at start: SPATIAL_CLUSTERING_DEMO_AUTORUN names an output folder,
 * or SPATIAL_CLUSTERING_DEMO_OPEN is set to use the page with the browser viewer.
 */
bool IsSpatialClusteringDemoAutorun()
{
    char buffer[8] = {};
    return !GetAutorunFolder().empty() || GetEnvironmentVariableA("SPATIAL_CLUSTERING_DEMO_OPEN", buffer, sizeof(buffer)) > 0;
}

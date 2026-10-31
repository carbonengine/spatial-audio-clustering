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

#pragma once

#include "Page.h"

struct SpatialClusteringDemoState;

/**
 * @brief Integration Demo page for the Spatial Clustering plug-in.
 * @details Flies ships with engines and turrets around the listener at EVE distances, plays them
 * through a bus with the plug-in and draws the clusters it forms, with trails and jitter metrics.
 * With SPATIAL_CLUSTERING_DEMO_AUTORUN set to a folder, it runs every scenario at several
 * Cluster Widths without sound, writes the metrics there and quits.
 */
class DemoSpatialClustering : public Page
{
public:
    /** @brief Creates the page. */
    explicit DemoSpatialClustering(Menu* in_pParentMenu);

    /** @brief Destroys the page. */
    ~DemoSpatialClustering() override;

    /** @brief Loads the bank, starts the observer and the first scenario. */
    bool Init() override;

    /** @brief Stops the sounds and unloads the bank. */
    void Release() override;

    /** @brief Moves the ships, fires the turrets and reads the plug-in's frames. */
    bool Update() override;

    /** @brief Draws the listener view, the clusters and the metrics. */
    void Draw() override;

private:
    /** @brief Creates the scenario and parameter controls. */
    void InitControls() override;

    /** @brief Starts the scenario chosen in the toggle. */
    void OnScenarioChanged(void* in_pSender, ControlEvent* in_pEvent);

    /** @brief Applies the preset chosen in the toggle and moves the sliders to it. */
    void OnPresetChanged(void* in_pSender, ControlEvent* in_pEvent);

    /** @brief Sends the Cluster Width to the plug-in. */
    void OnClusterWidthChanged(void* in_pSender, ControlEvent* in_pEvent);

    /** @brief Sends the Max Distance to the plug-in. */
    void OnMaxDistanceChanged(void* in_pSender, ControlEvent* in_pEvent);

    /** @brief Sends the Smoothing Time to the plug-in. */
    void OnSmoothingTimeChanged(void* in_pSender, ControlEvent* in_pEvent);

    /** @brief Sends the Distance Sensitivity to the plug-in. */
    void OnDistanceSensitivityChanged(void* in_pSender, ControlEvent* in_pEvent);

    /** @brief Sends the Hold Time to the plug-in. */
    void OnHoldTimeChanged(void* in_pSender, ControlEvent* in_pEvent);

    /** @brief Sends the Object Limit to the plug-in. */
    void OnObjectLimitChanged(void* in_pSender, ControlEvent* in_pEvent);

    /** @brief Switches the plug-in between counting each input once and the debug-only loudness weighting of 3.0.0. */
    void OnWeightingChanged(void* in_pSender, ControlEvent* in_pEvent);

    SpatialClusteringDemoState* m_pState; ///< Scenario, observed frames and metrics.
};

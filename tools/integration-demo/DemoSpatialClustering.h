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

/// Integration Demo page that flies ships around the listener through the plug-in and draws the clusters
/// it forms, with trails and jitter metrics. With SPATIAL_CLUSTERING_DEMO_AUTORUN set to a folder, it
/// runs every scenario without sound, writes the metrics there and quits.
class DemoSpatialClustering : public Page
{
public:
    explicit DemoSpatialClustering(Menu* in_pParentMenu);

    ~DemoSpatialClustering() override;

    bool Init() override;

    void Release() override;

    bool Update() override;

    void Draw() override;

private:
    void InitControls() override;

    void OnScenarioChanged(void* in_pSender, ControlEvent* in_pEvent);

    void OnPresetChanged(void* in_pSender, ControlEvent* in_pEvent);

    void OnClusterWidthChanged(void* in_pSender, ControlEvent* in_pEvent);

    void OnMaxDistanceChanged(void* in_pSender, ControlEvent* in_pEvent);

    void OnSmoothingTimeChanged(void* in_pSender, ControlEvent* in_pEvent);

    void OnDistanceSensitivityChanged(void* in_pSender, ControlEvent* in_pEvent);

    void OnHoldTimeChanged(void* in_pSender, ControlEvent* in_pEvent);

    SpatialClusteringDemoState* m_pState;
};

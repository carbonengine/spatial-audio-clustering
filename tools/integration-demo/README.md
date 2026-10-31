# Integration Demo Page

A Spatial Clustering page for the Wwise Integration Demo. It flies ships with engines and turrets around the listener at EVE distances, plays them through a bus with the plug-in, and draws the clusters the plug-in forms, with trails and jitter metrics. The plug-in runs in the real sound engine on the real audio, so the loudness it weights by is the measured RMS of each voice.

The Integration Demo is Audiokinetic sample code, so it is not in this repository. `setup.py` copies it from your Wwise SDK and adds the page.

## Setup

Prerequisites:
- Wwise 2025.1 with the SDK and the vc170 Windows libraries.
- The Spatial Clustering authoring plug-in installed in that Wwise. See [Building](../../docs/building.md); the CMake `Authoring` install component does this.
- Visual Studio 2022 with the v143 toolset, and Python 3.

```
python tools/integration-demo/setup.py
```

The script:
1. Copies `SDK\samples\IntegrationDemo` to `SDK\samples\IntegrationDemo_SpatialClustering`. The original stays untouched.
2. Patches the copy. It builds into its own `bin\IntegrationDemo_SpatialClustering` folder, adds a **Spatial Clustering Demo** button to the main menu, draws smaller text, fixes a line buffer overflow in the D3D11 renderer that crashes busy frames, gives the window an arrow cursor and passes the mouse to the pages (the stock Windows demo does neither), opens a 1280 x 720 window instead of covering the screen, and compiles the page and the plug-in from this repository with `SPATIAL_CLUSTERING_DEBUG` defined.
3. Generates the page's sounds, and uses WAAPI to add them to the copy's Wwise project with a bus, attenuation, events and a bank:
   - The bus is an Audio Objects bus with the plug-in as a ShareSet.
   - Game parameters `SC_ClusterWidth`, `SC_MaxDistance`, `SC_SmoothingTime`, `SC_DistanceSensitivity`, `SC_HoldTime` and `SC_ObjectLimit` drive the plug-in through RTPCs.
4. Generates the Windows banks and builds `Profile(StaticCRT)`.

After you edit the page or the plug-in, rebuild with `--steps build`. `--force` copies the demo again from scratch.

## Browser View

The page serves a black and white view of the same data on <http://localhost:8765> while it is open. Start the demo with the page already open, then open that address in any browser:

```
set SPATIAL_CLUSTERING_DEMO_OPEN=1
"%WWISEROOT%\SDK\x64_vc170\Profile(StaticCRT)\bin\IntegrationDemo_SpatialClustering\IntegrationDemo.exe"
```

- The left column chooses the scenario and a preset, and its sliders drive the plug-in through the same RTPCs as the page.
- Max Distance is a box you type into: metres, or with `km`, up to 10 km, and 0 or `off` turns it off. Enter or clicking away sends it, and Escape puts back the current value. It starts at the preset's value.
- The numbers across the top are the live metrics of the last 5 s.
- The centre shows the listener from above. Drag to pan, scroll to zoom, and double-click to fit. Hover a cluster to see its inputs, and click it to follow it.
- The chart follows the selected cluster's direction over the last 10 s next to the true direction of its main ship. A cluster that jitters draws a jagged line beside a smooth dashed one.

The demo window itself only needs to stay open. The page in the repository, `viewer/index.html`, is read on every load, so edits show on reload without a rebuild. `SPATIAL_CLUSTERING_DEMO_PORT` sets another port. The server only listens on 127.0.0.1.

## The Page

The listener is in the centre, facing up. Distance uses a log scale with rings at 100 m, 1 km, 5 km, 10 km and 20 km, so the directions on screen are exact.

- Coloured crosses are inputs, one colour per ship. Squares are the ship centres.
- White circles are cluster outputs. Each has an arc for its angular width and a yellow trail of the last 1.5 s. A steady cluster leaves a short, smooth trail; a jittering one scribbles.
- Lines link each input to the cluster it is mixed into.

The controls choose the scenario and a preset, and the sliders set the plug-in's Cluster Width, Max Distance, Smoothing Time, Distance Sensitivity, Hold Time and Object Limit. Drag a slider with the mouse or use LEFT/RIGHT. The bar beside each slider shows where it is in its range.

| Preset | Settings |
|---|---|
| Fixed, tuned for EVE | Cluster Width 10, Max Distance 1000 m, Smoothing Time 250 ms |
| Fixed, plug-in defaults | Cluster Width 10, no Max Distance, Smoothing Time 250 ms |
| 3.0.0 behaviour | Cluster Width 15, no Max Distance, no smoothing, positions weighted by loudness |

**Weighting** switches between counting each input once, which is what the plug-in does, and the loudness weighting of 3.0.0. The loudness option exists only in `SPATIAL_CLUSTERING_DEBUG` builds, for comparison.

The blue arc outside each cluster is the zone a new input must be in to join it. Max Distance narrows it at range.

| Metric | Meaning |
|---|---|
| Wobble | RMS angle between a cluster and its own 0.5 s moving average. |
| Back-and-forth | Degrees per second that a cluster moves and then undoes within 1 s blocks. 0 for smooth motion. |
| Step per frame | 99th percentile and largest angle a cluster moves in one audio frame. |
| Off its main ship | Angle between a cluster and the centre of the ship with the most inputs in it. |
| Ships mixed | Share of clusters with two or more inputs that hold inputs from more than one ship. |
| Clusters per ship | How many clusters a ship's inputs are spread over. |

## Autorun

Set `SPATIAL_CLUSTERING_DEMO_AUTORUN` to a folder and start the demo. It opens the page and mutes the output. It then plays every scenario with each preset, and with the EVE tuning at 5 and 15 degrees and without smoothing. Each run is measured for 8 s. Finally it writes `results.csv` and one `trace_*.csv` per run with every cluster and ship position, and quits. `SPATIAL_CLUSTERING_DEMO_SCENARIOS` limits the run to some scenarios, for example `fleet,brawl`.

```
set SPATIAL_CLUSTERING_DEMO_AUTORUN=D:\results
"%WWISEROOT%\SDK\x64_vc170\Profile(StaticCRT)\bin\IntegrationDemo_SpatialClustering\IntegrationDemo.exe"
```

## Debug Hook

The page reads each frame through `SetSpatialClusteringDebugObserver` in `wwise/SoundEnginePlugin/SpatialClusteringDebug.h`. It sees the inputs the plug-in receives, the clusters it reports and the gain of every input in every cluster. The hook and the equal weighting switch only exist when `SPATIAL_CLUSTERING_DEBUG` is defined, so release builds are unchanged. A game can use the same hook for its own debug view.

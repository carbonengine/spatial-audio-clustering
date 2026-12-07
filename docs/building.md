# Building from Source

See Audiokinetic's [Creating Audio Plug-ins](https://www.audiokinetic.com/en/public-library/2025.1.7_9143/?source=SDK&id=effectplugin_tools_newplugin.html) for the full toolchain setup. Wwise offers a free personal license that includes the C++ SDK and the tools needed to build this plug-in.

## Prerequisites

- Wwise 2025.1 with the SDK (C++) and the Windows deployment platform for Visual Studio 2026 (vc180), installed through the Audiokinetic Launcher. The Windows plug-in build scripts and SDK libraries come with that deployment platform.
- Visual Studio 2026 with the C++ desktop workload for the runtime plug-in, and the Windows 11 SDK 10.0.22621.0, an individual component in the Visual Studio Installer. The Wwise 2025.1 build scripts target that SDK version, and the build fails if only a newer SDK is installed.
- For the authoring plug-in, the vc170 toolset with MFC: Visual Studio 2022, or the MSVC v143 build tools and C++ MFC for v143 in Visual Studio 2026. The Wwise 2025.1 plug-in scripts do not accept Visual Studio 2026 for the Authoring target.
- Python 3, with the `markdown` and `jinja2` packages for the property help pages: `python -m pip install markdown jinja2`.

## Build

Run these commands from the `wwise` folder in a Developer Command Prompt for VS 2026, with `WWISEROOT` set to your Wwise install:

```
python "%WWISEROOT%\Scripts\Build\Plugins\wp.py" premake Windows_vc180 -t vc180
python "%WWISEROOT%\Scripts\Build\Plugins\wp.py" build Windows_vc180 -c Release -x x64 -t vc180

python "%WWISEROOT%\Scripts\Build\Plugins\wp.py" premake Authoring -t vc170
python "%WWISEROOT%\Scripts\Build\Plugins\wp.py" build Authoring -c Release -x x64 -t vc170

python "%WWISEROOT%\Scripts\Build\Plugins\wp.py" build Documentation
```

Repeat the `build Windows_vc180` line with `-c Debug` and `-c Profile` for the other runtime configurations.

With only Visual Studio 2026 installed, `wp.py build Authoring` stops with "Could not find the Visual Studio Build Tools for vc170", because it looks for a Visual Studio 2022 installation to find MSBuild. The v143 toolset in Visual Studio 2026 builds the plug-in fine; run MSBuild on the solution that premake generated instead. `scripts/package.py` does this for you.

```
msbuild SpatialClustering_Authoring_Windows_vc170.sln /t:Build /p:Configuration=Release /p:Platform=x64 /m
```

The build copies its outputs into the Wwise install:
- Runtime plug-in: `%WWISEROOT%\SDK\x64_vc180\<Config>\lib\SpatialClusteringFX.lib` for static linking, and `%WWISEROOT%\SDK\x64_vc180\<Config>\bin\SpatialClustering.dll` with its `.pdb` for dynamic loading.
- Factory header: `%WWISEROOT%\SDK\include\AK\Plugin\SpatialClusteringFXFactory.h`, copied by the authoring build.
- Authoring plug-in: `%WWISEROOT%\Authoring\x64\Release\bin\Plugins\SpatialClustering.dll` and `SpatialClustering.xml`.
- Property help: `%WWISEROOT%\Authoring\Data\Plugins\SpatialClustering\Html\`, built from `wwise\WwisePlugin\res\Md`.

To also copy the runtime DLL somewhere else after each build, set `CUSTOM_WWISE_PLUGIN_DLL_PATH` for both premake and build. The DLL is then copied to `<path>\<platform>\<arch>\<toolset>\<config>\`, for example `<path>\Windows\x64\v145\Release\`.

## Build with CMake

The root `CMakeLists.txt` builds the runtime plug-in as a static library and installs it as the `SpatialClustering` CMake package, for games that build their Wwise plug-ins from source. It uses a `Wwise::Wwise` target when one exists or a `Wwise` CMake package provides it, such as a vcpkg port. Otherwise it uses the SDK folder in `WWISE_SDK_DIR`, which defaults to the `WWISESDK` environment variable, and defines `AK_OPTIMIZED` in the Release configuration like the Release sound engine libraries.

The library has no debug suffix, so install Debug and Release builds to separate prefixes.

With `-DSPATIALCLUSTERING_BUILD_SHARED=ON` it also builds the runtime plug-in as `SpatialClustering.dll` for dynamic loading, and the `SharedRuntime` install component installs it with its PDB. Build Release for the Release sound engine and RelWithDebInfo for the Profile sound engine, since only Release defines `AK_OPTIMIZED`, and install each to its own prefix:

```
cmake -S . -B build/shared -G "Visual Studio 18 2026" -A x64 -DSPATIALCLUSTERING_BUILD_SHARED=ON -DWWISE_SDK_DIR=<Wwise SDK folder>
cmake --build build/shared --config Release --target SpatialClusteringShared
cmake --install build/shared --config Release --component SharedRuntime --prefix <release folder>
```

A game can also add the repository to its own build with `add_subdirectory`, for example as a git subtree, and link `SpatialClustering::SpatialClusteringFX`. The plug-in then builds with the game's configurations and its `Wwise::Wwise` target, and generates no install rules unless `SPATIALCLUSTERING_INSTALL` is on.

With `-DSPATIALCLUSTERING_BUILD_AUTHORING=ON` it also builds the authoring plug-in, on Windows only. The `Authoring` install component copies it into a Wwise install with the same layout as the Launcher, which is useful for a Wwise install kept in source control: the plug-in is built against that install's exact SDK. Use the vc170 toolset, `-T v143`, because Wwise Authoring ships the Visual Studio 2022 runtime. The Visual Studio 2026 generator needs CMake 4.2 or later, such as the one that comes with Visual Studio 2026.

```
cmake -S . -B build/authoring -G "Visual Studio 18 2026" -A x64 -T v143 -DSPATIALCLUSTERING_BUILD_AUTHORING=ON -DWWISE_SDK_DIR=<Wwise SDK folder>
cmake --build build/authoring --config Release
cmake --install build/authoring --config Release --component Authoring --prefix <Wwise install>
```

The install copies `SpatialClustering.dll`, `.pdb` and `.xml` to `Authoring\x64\Release\bin\Plugins`, and the property help to `Authoring\Data\Plugins\SpatialClustering\Html`. Generate the help with `wp.py build Documentation` before configuring, since CMake only picks it up at configure time.

## Package a Release

`scripts/package.py` builds the runtime plug-in in Debug, Profile and Release, the authoring plug-in and the help, and packages them as a Wwise Launcher bundle. Run it from the repository root, in the same kind of command prompt:

```
python scripts\package.py
```

It packages what is in the Wwise install that `WWISEROOT` points to, and writes `dist\SpatialClustering_<version>_Wwise<year>.<major>\` with the bundle and the license files, plus a zip of that folder for the GitHub release. `--skip-build` packages what is already built, without building the help either.

The plug-in version is set in `wwise/SpatialClusteringVersion.h`. Update both the major, minor and patch numbers and the version string: `package.py` reads the numbers and CMake reads the string. The bundle version puts the Wwise version first and the plug-in version last, because the Launcher reads the first two numbers as the Wwise version the bundle is for: plug-in 3.0.0 built against Wwise 2025.1 becomes bundle version 2025.1.300.0. The minor version must stay below 100.

## Testing Without a Game

The `core/tests` folder builds a standalone program around `ClusterEngine`. It does not need the Wwise SDK. It contains an assertion test suite, 15 seeded scenarios (static groups, crossing groups, one-shots, jitter, tightly packed groups, near field, passthrough, a space battle and more) and a benchmark.

```
cmake -S core/tests -B build/tests
cmake --build build/tests --config Release
cd build/tests
ctest -C Release
Release\cluster_tests bench
Release\cluster_tests shake
Release\cluster_tests list
Release\cluster_tests scenario oneshots --csv oneshots.csv
```

`shake` prints how steady the clusters of every scenario are, without and with Smoothing Time: how far clusters move beyond their own inputs, the largest jump in one frame, and how often inputs change cluster. Compare it before and after a change to the clustering.

Run `cluster_tests` with no arguments to see all modes and options. On Linux and macOS the program is in `build/tests` instead of `build/tests/Release`.

### Watching a Scenario

`--trace` writes every frame of a scenario to a JSON file, which `core/tests/viewer.html` plays back in a browser. Open the viewer and drop the trace on it.

```
Release\cluster_tests scenario battle --trace battle.json
Release\cluster_tests scenario battle --seed 42 --join-angle 10 --trace battle.json
```

The viewer shows the scene from above twice, side by side: without clustering, where every voice needs its own audio object, and with Spatial Clustering. It counts the objects in both against an endpoint limit (128 by default, editable on the page), marks the voices that would fall back to the main mix without clustering, and sums up the peak, average and saving over the whole run. `--seed` picks a different random scene, `--join-angle` overrides the scenario's join angle, and `--smoothing` sets a Smoothing Time in milliseconds (scenarios run without smoothing otherwise). Adding `#t=3.2` to the viewer's address opens it paused at that time.

## Testing in a Game

Once the plug-in builds, you'll want a scene to exercise it in. A few options:
- **Unreal Engine 5 or Unity** with the Wwise integration.
- **[Wwise Integration Demo Sample](https://www.audiokinetic.com/en/public-library/2025.1.7_9143/?source=SDK&id=soundengine_integration_samplecode.html)**: a lightweight executable with various demos that you can build and modify yourself.
- **[Wwise sample games](https://www.audiokinetic.com/en/learning/samples/?searchToken=eyJwZ0Nfc2FtIjoiMSIsInBnU19zYW0iOiIxMDAiLCJzYW1fc3QiOiIifQ%3D%3D)** provided by Audiokinetic.

[tools/integration-demo](../tools/integration-demo/README.md) adds a Spatial Clustering page to a copy of the Integration Demo, with ships at EVE distances, a live view of the clusters and jitter metrics.

## Debugging

To place breakpoints and debug the plug-in, follow [these steps](https://www.audiokinetic.com/qa/7840/wwise-sdk-how-step-through-code-using-visual-studio-debugger).

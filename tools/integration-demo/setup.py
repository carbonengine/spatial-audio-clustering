# Copyright 2026 CCP ehf.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Sets up a copy of the Wwise Integration Demo with a Spatial Clustering demo page.

The Integration Demo is Audiokinetic sample code, so it is never copied into this repository.
This script copies it next to the original in the Wwise SDK as IntegrationDemo_SpatialClustering,
patches it to add the page and to link the plug-in from this repository, adds a bus with the
plug-in, sounds and events to the copy's Wwise project through WAAPI, generates its Windows
banks and builds it.

    python tools/integration-demo/setup.py                 # every step
    python tools/integration-demo/setup.py --steps build   # rebuild after editing the page or the plug-in

Requires the Spatial Clustering authoring plug-in in the Wwise install (see docs/building.md) and
Visual Studio 2022 with the v143 toolset.
"""

import argparse
import glob
import json
import math
import os
import random
import shutil
import struct
import subprocess
import sys
import time
import urllib.error
import urllib.request
import wave

REPO_ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
DEMO_SOURCE_DIR = os.path.join(REPO_ROOT, "tools", "integration-demo")
DEMO_NAME = "IntegrationDemo_SpatialClustering"
PATCH_MARKER = "Spatial Clustering demo"

# Plug-in IDs from wwise/SpatialClusteringConfig.h. WAAPI class IDs are (plug-in ID << 16) | (company ID << 4) | plug-in type.
COMPANY_ID = 64
PLUGIN_ID = 6973
PLUGIN_TYPE_EFFECT = 3
EFFECT_CLASS_ID = (PLUGIN_ID << 16) | (COMPANY_ID << 4) | PLUGIN_TYPE_EFFECT

WAAPI_URL = "http://127.0.0.1:{port}/waapi"
SAMPLE_RATE = 48000

# Wwise objects created in the copy's project. Busses live in the default work unit, everything
# else in work units of its own, so the demo's other objects stay untouched.
WORK_UNIT = "SpatialClustering"
BUS_PARENT = "\\Busses\\Default Work Unit\\Main Audio Bus"
BUS_NAME = "Spatial_Clustering_Bus"
SHARESET_NAME = "SC_Clustering"
ATTENUATION_NAME = "SC_Space"
BANK_NAME = "SpatialClustering"

# Audio Objects channel configuration: AK_ChannelConfigType_Objects (3) in bits 8 to 11.
AUDIO_OBJECTS_CHANNEL_CONFIG = 3 << 8

# Volume falloff in dB over distance in metres, about 1 / (1 + d / 4 km), out to 30 km.
ATTENUATION_POINTS = [(0, 0.0), (2000, -3.5), (4000, -6.0), (8000, -9.5), (12000, -12.0), (20000, -15.6), (30000, -18.0)]

# Game parameters that the page drives, the plug-in property each one controls, and its range.
GAME_PARAMETERS = [
    ("SC_ClusterWidth", "CCP:clusterWidth", 0.0, 15.0, 10.0),
    ("SC_MaxDistance", "CCP:maxDistance", 0.0, 10000.0, 0.0),
    ("SC_SmoothingTime", "CCP:smoothingTime", 0.0, 2000.0, 250.0),
    ("SC_DistanceSensitivity", "CCP:distanceSensitivity", 0.0, 1.0, 0.0),
    ("SC_HoldTime", "CCP:holdTime", 0.0, 2000.0, 200.0),
]

# Game parameters that earlier versions of the page created, removed from an existing copy's project.
RETIRED_GAME_PARAMETERS = ["SC_ObjectLimit"]

# Sounds: file name, Wwise name, event name, looping, volume in dB, pitch randomization in cents.
SOUNDS = [
    ("sc_shot_large.wav", "SC_Shot_Large", "Play_SC_Shot_Large", False, 0.0, 150),
    ("sc_shot_medium.wav", "SC_Shot_Medium", "Play_SC_Shot_Medium", False, -2.0, 150),
    ("sc_shot_small.wav", "SC_Shot_Small", "Play_SC_Shot_Small", False, -4.0, 200),
    ("sc_engine_loop.wav", "SC_Engine", "Play_SC_Engine", True, -8.0, 0),
    ("sc_whine_loop.wav", "SC_Whine", "Play_SC_Whine", True, -3.0, 0),
]


def log(message):
    print("[setup] " + message, flush=True)


def wwise_root(args):
    root = args.wwise_root or os.environ.get("WWISEROOT")
    if not root and os.environ.get("WWISESDK"):
        root = os.path.dirname(os.path.normpath(os.environ["WWISESDK"]))
    if not root or not os.path.isdir(os.path.join(root, "SDK")):
        sys.exit("Set WWISEROOT or WWISESDK, or pass --wwise-root, to a Wwise install with the SDK.")
    return os.path.normpath(root)


def demo_paths(root):
    samples = os.path.join(root, "SDK", "samples")
    return os.path.join(samples, "IntegrationDemo"), os.path.join(samples, DEMO_NAME)


# ---------------------------------------------------------------------------------------------
# Copy and patch
# ---------------------------------------------------------------------------------------------

def copy_demo(source, dest, force):
    if os.path.isdir(dest):
        if not force:
            log("Keeping the existing copy at " + dest + " (pass --force to copy again).")
            return
        log("Removing the previous copy at " + dest)
        shutil.rmtree(dest)

    banks_root = os.path.join(source, "WwiseProject", "GeneratedSoundBanks")

    def ignore(directory, names):
        skipped = {".vs", ".cache"}
        if os.path.normcase(os.path.normpath(directory)) == os.path.normcase(banks_root):
            # Only the Windows banks are needed; the other platforms take most of the space.
            skipped |= {name for name in names if os.path.isdir(os.path.join(directory, name)) and name != "Windows"}
        return [name for name in names if name in skipped or name.endswith(".validationcache") or name.endswith(".wsettings")]

    log("Copying " + source + " to " + dest)
    shutil.copytree(source, dest, ignore=ignore)


def read_text(path):
    with open(path, "r", encoding="utf-8-sig", newline="") as handle:
        return handle.read()


def write_text(path, text):
    with open(path, "w", encoding="utf-8", newline="") as handle:
        handle.write(text)


def replace_once(text, old, new, path):
    if old not in text:
        sys.exit("Could not patch " + path + ": did not find " + repr(old))
    return text.replace(old, new, 1)


def patch_platform_header(dest):
    path = os.path.join(dest, "Windows", "Platform.h")
    text = read_text(path)
    new = "samples\\\\" + DEMO_NAME + "\\\\WwiseProject"
    if new in text:
        return
    text = replace_once(text, "samples\\\\IntegrationDemo\\\\WwiseProject", new, path)
    write_text(path, text)
    log("Patched the bank path in " + path)


def patch_project(dest):
    path = os.path.join(dest, "Windows", "IntegrationDemo_Windows_vc170.vcxproj")
    text = read_text(path)

    # Separate output and intermediate folders, so the copy never overwrites the original demo.
    # The project spells these paths with both separators, for example for the shader headers.
    for separator in ("\\", "/"):
        text = text.replace(separator + "bin" + separator + "IntegrationDemo" + separator,
                            separator + "bin" + separator + DEMO_NAME + separator)
        text = text.replace(separator + "obj" + separator + "$(ProjectName)" + separator,
                            separator + "obj" + separator + DEMO_NAME + separator)
    if PATCH_MARKER in text:
        write_text(path, text)
        return
    eol = "\r\n" if "\r\n" in text else "\n"

    includes = ";".join([
        DEMO_SOURCE_DIR,
        os.path.join(REPO_ROOT, "wwise", "SoundEnginePlugin"),
        os.path.join(REPO_ROOT, "wwise"),
        os.path.join(REPO_ROOT, "core", "src"),
    ])
    text = text.replace("<PreprocessorDefinitions>", "<PreprocessorDefinitions>SPATIAL_CLUSTERING_DEBUG;")
    text = text.replace("<AdditionalIncludeDirectories>", "<AdditionalIncludeDirectories>" + includes + ";")

    plugin_sources = [
        os.path.join(REPO_ROOT, "wwise", "SoundEnginePlugin", "SpatialClusteringAllocator.cpp"),
        os.path.join(REPO_ROOT, "wwise", "SoundEnginePlugin", "SpatialClusteringFX.cpp"),
        os.path.join(REPO_ROOT, "wwise", "SoundEnginePlugin", "SpatialClusteringFXParams.cpp"),
    ]
    plugin_sources += sorted(glob.glob(os.path.join(REPO_ROOT, "core", "src", "*.cpp")))
    lines = ["  <!-- " + PATCH_MARKER + ": the page and the plug-in, built from the repository. -->",
             "  <ItemGroup>",
             '    <ClCompile Include="' + os.path.join(DEMO_SOURCE_DIR, "DemoSpatialClustering.cpp") + '" />']
    for source in plugin_sources:
        lines += ['    <ClCompile Include="' + source + '">',
                  "      <PrecompiledHeader>NotUsing</PrecompiledHeader>",
                  "    </ClCompile>"]
    lines += ['    <ClInclude Include="' + os.path.join(DEMO_SOURCE_DIR, "DemoSpatialClustering.h") + '" />',
              "  </ItemGroup>"]
    end = text.rindex("</Project>")
    text = text[:end] + eol.join(lines) + eol + text[end:]
    write_text(path, text)
    log("Patched " + path)


def patch_text_size(dest):
    """The demo draws text at 32 (plain) and 36 (controls) of 720 layout units at any resolution. 20 and 26 leave
    room for the metrics and for ten controls."""
    path = os.path.join(dest, "FreetypeRenderer", "FreetypeGraphicRenderer.cpp")
    text = read_text(path)
    patched = False
    for old, new in (("32", "20"), ("36", "26")):
        anchor = "\t\treturn " + old + ";"
        if anchor in text:
            text = replace_once(text, anchor, "\t\treturn " + new + "; // " + PATCH_MARKER + ": smaller text, was " + old + ".", path)
            patched = True
    if patched:
        write_text(path, text)
        log("Patched the text sizes in " + path)


def patch_line_renderer(dest):
    """The D3D11 renderer checks its 64 KB vertex buffer only after copying into it, so a frame with more than
    about 1600 lines overruns the stack and the mapped buffer and crashes. Checks before the copy instead."""
    path = os.path.join(dest, "Windows", "Render_D3D11.cpp")
    text = read_text(path)
    if PATCH_MARKER in text:
        return
    eol = "\r\n" if "\r\n" in text else "\n"
    copy = "memcpy((void*)&bufferData[bufferPos], &vertData, sizeof(vertData));"
    if text.count(copy) != 2:
        sys.exit("Could not patch " + path + ": expected two vertex copies.")
    lines = text.split(eol)
    for index in range(len(lines) - 1, -1, -1):
        if lines[index].strip() == copy:
            indent = lines[index][:len(lines[index]) - len(lines[index].lstrip())]
            lines[index:index] = [indent + "// " + PATCH_MARKER + ": stop before the buffer overflows, not after.",
                                  indent + "if (bufferPos + sizeof(vertData) > VERTEX_BUFFER_SIZE)",
                                  indent + "\tbreak;"]
    write_text(path, eol.join(lines))
    log("Patched the vertex buffer check in " + path)


def patch_main_window(dest):
    """The Windows demo registers its window without a cursor, so the busy cursor from start-up stays, and it never
    passes the mouse to pages, so sliders cannot be dragged. Sets the arrow cursor and forwards the left button."""
    path = os.path.join(dest, "Windows", "Main.cpp")
    text = read_text(path)
    if PATCH_MARKER in text:
        return
    eol = "\r\n" if "\r\n" in text else "\n"

    class_name = 'wc.lpszClassName = L"DemoWindowClass";'
    text = replace_once(text, class_name, class_name + eol + "\twc.hCursor = LoadCursor( NULL, IDC_ARROW ); // " + PATCH_MARKER, path)

    definition = "LRESULT CALLBACK WindowProc( HWND in_hWnd, UINT in_unMsg, WPARAM in_wParam, LPARAM in_lParam )"
    helper = eol.join([
        "// " + PATCH_MARKER + ": passes the left mouse button to the pages in layout coordinates, which keep their",
        "// aspect ratio centred in the window like Drawing.cpp draws them.",
        "static void ForwardPointerEvent( HWND in_hWnd, PointerEventType in_eType, LPARAM in_lParam )",
        "{",
        "\tRECT client;",
        "\tGetClientRect( in_hWnd, &client );",
        "\tconst float fWidth = (float)( client.right - client.left );",
        "\tconst float fHeight = (float)( client.bottom - client.top );",
        "\tif ( fWidth <= 0.f || fHeight <= 0.f )",
        "\t\treturn;",
        "\tconst float fScaleX = fWidth / (float)INTEGRATIONDEMO_LAYOUT_WIDTH;",
        "\tconst float fScaleY = fHeight / (float)INTEGRATIONDEMO_LAYOUT_HEIGHT;",
        "\tconst float fScale = fScaleX < fScaleY ? fScaleX : fScaleY;",
        "\tconst float fOffsetX = ( fWidth - (float)INTEGRATIONDEMO_LAYOUT_WIDTH * fScale ) * 0.5f;",
        "\tconst float fOffsetY = ( fHeight - (float)INTEGRATIONDEMO_LAYOUT_HEIGHT * fScale ) * 0.5f;",
        "\tconst int x = (int)( ( (float)GET_X_LPARAM( in_lParam ) - fOffsetX ) / fScale );",
        "\tconst int y = (int)( ( (float)GET_Y_LPARAM( in_lParam ) - fOffsetY ) / fScale );",
        "\tIntegrationDemo::Instance().OnPointerEvent( in_eType, x, y );",
        "}",
        "",
        ""])
    text = replace_once(text, definition, helper + definition, path)

    switch = "\tswitch ( in_unMsg )" + eol + "\t{" + eol
    cases = switch + eol.join([
        "\tcase WM_LBUTTONDOWN:",
        "\t\tSetCapture( in_hWnd );",
        "\t\tForwardPointerEvent( in_hWnd, PointerEventType_Pressed, in_lParam );",
        "\t\treturn 0;",
        "\tcase WM_MOUSEMOVE:",
        "\t\tif ( in_wParam & MK_LBUTTON )",
        "\t\t\tForwardPointerEvent( in_hWnd, PointerEventType_Moved, in_lParam );",
        "\t\treturn 0;",
        "\tcase WM_LBUTTONUP:",
        "\t\tReleaseCapture();",
        "\t\tForwardPointerEvent( in_hWnd, PointerEventType_Released, in_lParam );",
        "\t\treturn 0;",
        ""])
    text = replace_once(text, switch, cases, path)

    include = '#include "stdafx.h"'
    text = replace_once(text, include, include + eol + "#include <windowsx.h> // " + PATCH_MARKER, path)
    write_text(path, text)
    log("Patched the cursor and mouse input in " + path)


def patch_window_size(dest):
    """The demo opens a borderless window over the whole screen, which hides the browser viewer. Opens a normal
    1280 x 720 window instead, which can sit next to the browser."""
    path = os.path.join(dest, "Windows", "Main.cpp")
    text = read_text(path)
    if "WS_POPUP," not in text:
        return
    text = replace_once(text, "AkUInt32 width = (AkUInt32)GetSystemMetrics(SM_CXSCREEN);",
                        "AkUInt32 width = 1280; // " + PATCH_MARKER + ": a window beside the browser viewer, was the screen width.", path)
    text = replace_once(text, "AkUInt32 height = (AkUInt32)GetSystemMetrics(SM_CYSCREEN);",
                        "AkUInt32 height = 720; // " + PATCH_MARKER + ": was the screen height.", path)
    eol = "\r\n" if "\r\n" in text else "\n"
    indent = "                           "
    text = replace_once(text, "WS_POPUP,", "WS_OVERLAPPEDWINDOW,", path)
    text = replace_once(text, indent + "0," + eol + indent + "0," + eol,
                        indent + "CW_USEDEFAULT," + eol + indent + "CW_USEDEFAULT," + eol, path)
    write_text(path, text)
    log("Patched the window size in " + path)


def patch_menu(dest):
    header = os.path.join(dest, "DemoPages", "BaseMenuPage.h")
    text = read_text(header)
    if PATCH_MARKER not in text:
        eol = "\r\n" if "\r\n" in text else "\n"
        anchor = "void OpenChannelsDemoPage(void* in_pSender, ControlEvent* in_pEvent);"
        addition = (anchor + eol + eol + "\t// " + PATCH_MARKER + eol +
                    "\tvoid OpenSpatialClusteringDemoPage(void* in_pSender, ControlEvent* in_pEvent);")
        write_text(header, replace_once(text, anchor, addition, header))
        log("Patched " + header)

    source = os.path.join(dest, "DemoPages", "BaseMenuPage.cpp")
    text = read_text(source)
    if PATCH_MARKER in text:
        return
    eol = "\r\n" if "\r\n" in text else "\n"

    # Button below the Channels Demo button.
    label = 'newBtn->SetLabel("Channels Demo");'
    start = text.index(label)
    push = text.index("m_Controls.push_back", start)
    line_end = text.index("\n", push) + 1
    button = eol.join([
        "",
        "\t// " + PATCH_MARKER,
        "\tnewBtn = new ButtonControl(*this);",
        '\tnewBtn->SetLabel("Spatial Clustering Demo");',
        "\tnewBtn->SetDelegate((PageMFP)&BaseMenuPage::OpenSpatialClusteringDemoPage);",
        "\tm_Controls.push_back(newBtn);",
        ""])
    text = text[:line_end] + button + text[line_end:]

    # Opens the page right away when the demo runs unattended.
    anchor = "bool BaseMenuPage::Update()" + eol + "{" + eol
    addition = anchor + eol.join([
        "\t// " + PATCH_MARKER + ": opens the page when SPATIAL_CLUSTERING_DEMO_AUTORUN is set.",
        "\tstatic bool s_bOpenSpatialClustering = IsSpatialClusteringDemoAutorun();",
        "\tif (s_bOpenSpatialClustering)",
        "\t{",
        "\t\ts_bOpenSpatialClustering = false;",
        "\t\tOpenSpatialClusteringDemoPage(NULL, NULL);",
        "\t\treturn true;",
        "\t}",
        ""])
    text = replace_once(text, anchor, addition, source)

    text += eol.join([
        "",
        "// " + PATCH_MARKER,
        "Page* CreateDemoSpatialClustering(Menu* in_pParentMenu);",
        "bool IsSpatialClusteringDemoAutorun();",
        "",
        "void BaseMenuPage::OpenSpatialClusteringDemoPage(void*, ControlEvent*)",
        "{",
        "\tPage* pg = CreateDemoSpatialClustering(m_pParentMenu);",
        "\tm_pParentMenu->StackPage(pg);",
        "}",
        ""])
    # The declarations must come before BaseMenuPage::Update uses them.
    include = '#include "BaseMenuPage.h"'
    text = replace_once(text, include, include + eol + "Page* CreateDemoSpatialClustering(Menu* in_pParentMenu);" + eol +
                        "bool IsSpatialClusteringDemoAutorun();", source)
    write_text(source, text)
    log("Patched " + source)


# ---------------------------------------------------------------------------------------------
# Sounds
# ---------------------------------------------------------------------------------------------

def write_wav(path, samples):
    peak = max(1e-9, max(abs(sample) for sample in samples))
    scale = 0.7 * 32767.0 / peak
    with wave.open(path, "wb") as handle:
        handle.setnchannels(1)
        handle.setsampwidth(2)
        handle.setframerate(SAMPLE_RATE)
        handle.writeframes(b"".join(struct.pack("<h", int(round(sample * scale))) for sample in samples))


def one_pole(samples, cutoff):
    coefficient = 1.0 - math.exp(-2.0 * math.pi * cutoff / SAMPLE_RATE)
    state = 0.0
    out = []
    for sample in samples:
        state += coefficient * (sample - state)
        out.append(state)
    return out


def make_shot(seconds, start_hz, end_hz, decay, noise_cutoff, noise_mix, rng):
    count = int(seconds * SAMPLE_RATE)
    noise = one_pole([rng.uniform(-1.0, 1.0) for _ in range(count)], noise_cutoff)
    out = []
    phase = 0.0
    for index in range(count):
        t = index / SAMPLE_RATE
        frequency = end_hz + (start_hz - end_hz) * math.exp(-t / (decay * 0.5))
        phase += 2.0 * math.pi * frequency / SAMPLE_RATE
        attack = min(1.0, t / 0.004)
        envelope = attack * math.exp(-t / decay)
        tone = math.sin(phase) + 0.4 * math.sin(2.0 * phase)
        out.append(envelope * ((1.0 - noise_mix) * tone + noise_mix * 4.0 * noise[index]))
    fade = int(0.01 * SAMPLE_RATE)
    for index in range(fade):
        out[count - 1 - index] *= index / fade
    return out


def make_loop(seconds, tones, noise_cutoff, noise_mix, modulation_hz, rng):
    """Returns a loop whose tones and modulation complete whole cycles and whose noise is crossfaded at the seam."""
    count = int(seconds * SAMPLE_RATE)
    seam = int(0.25 * SAMPLE_RATE)
    noise = one_pole([rng.uniform(-1.0, 1.0) for _ in range(count + seam)], noise_cutoff)
    for index in range(seam):
        weight = index / seam
        noise[index] = weight * noise[index] + (1.0 - weight) * noise[count + index]
    out = []
    for index in range(count):
        t = index / SAMPLE_RATE
        tone = sum(gain * math.sin(2.0 * math.pi * round(hz * seconds) / seconds * t) for hz, gain in tones)
        modulation = 1.0 + 0.3 * math.sin(2.0 * math.pi * round(modulation_hz * seconds) / seconds * t)
        out.append(modulation * ((1.0 - noise_mix) * tone + noise_mix * 6.0 * noise[index]))
    return out


def make_sounds(folder):
    os.makedirs(folder, exist_ok=True)
    rng = random.Random(1337)
    sounds = {
        "sc_shot_large.wav": make_shot(1.6, 160.0, 42.0, 0.38, 900.0, 0.45, rng),
        "sc_shot_medium.wav": make_shot(1.0, 260.0, 75.0, 0.22, 1800.0, 0.4, rng),
        "sc_shot_small.wav": make_shot(0.6, 1500.0, 320.0, 0.11, 4000.0, 0.3, rng),
        "sc_engine_loop.wav": make_loop(2.0, [(55.0, 1.0), (110.0, 0.5), (165.0, 0.25)], 400.0, 0.5, 0.5, rng),
        "sc_whine_loop.wav": make_loop(2.0, [(880.0, 0.6), (1320.0, 0.3), (2640.0, 0.1)], 3000.0, 0.25, 3.0, rng),
    }
    for name, samples in sounds.items():
        write_wav(os.path.join(folder, name), samples)
    log("Wrote " + str(len(sounds)) + " sounds to " + folder)


# ---------------------------------------------------------------------------------------------
# Wwise project through WAAPI
# ---------------------------------------------------------------------------------------------

class Waapi:
    def __init__(self, port):
        self.url = WAAPI_URL.format(port=port)

    def call(self, uri, args=None, options=None):
        body = json.dumps({"uri": uri, "args": args or {}, "options": options or {}}).encode("utf-8")
        request = urllib.request.Request(self.url, data=body, headers={"Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(request, timeout=600) as response:
                return json.loads(response.read().decode("utf-8") or "{}")
        except urllib.error.HTTPError as error:
            detail = error.read().decode("utf-8", "replace")
            raise RuntimeError(uri + " failed: " + detail) from None

    def ready(self):
        try:
            self.call("ak.wwise.core.getInfo")
            return True
        except Exception:
            return False


def start_waapi_server(root, project, port):
    waapi = Waapi(port)
    if waapi.ready():
        log("Using the WAAPI server that is already running on port " + str(port))
        return None, waapi

    console = os.path.join(root, "Authoring", "x64", "Release", "bin", "WwiseConsole.exe")
    command = [console, "waapi-server", project, "--allow-migration", "--http-port", str(port), "--wamp-port", "0"]
    log("Starting " + " ".join(command))
    server = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    deadline = time.time() + 180
    while time.time() < deadline:
        if server.poll() is not None:
            sys.exit("WwiseConsole stopped before WAAPI was ready (exit code " + str(server.returncode) + ").")
        if waapi.ready():
            return server, waapi
        time.sleep(1.0)
    server.kill()
    sys.exit("WAAPI did not answer on port " + str(port) + " within 3 minutes.")


def ensure_work_unit(waapi, root_path, name):
    waapi.call("ak.wwise.core.object.create", {
        "parent": root_path, "type": "WorkUnit", "name": name, "onNameConflict": "merge"})
    return root_path + "\\" + name


def set_object(waapi, path, values):
    # Lists such as RTPCs and effect slots are replaced, so running the step again changes nothing.
    waapi.call("ak.wwise.core.object.set", {"objects": [dict({"object": path}, **values)], "listMode": "replaceAll"})


def build_wwise_project(waapi, sounds_folder):
    types = waapi.call("ak.wwise.core.object.getTypes").get("return", [])
    if not any(entry.get("classId") == EFFECT_CLASS_ID for entry in types):
        sys.exit("The Spatial Clustering authoring plug-in is not installed in this Wwise. See docs/building.md.")

    # Bus with Audio Objects channels and the clustering effect as a ShareSet, so RTPCs can drive it.
    effects = ensure_work_unit(waapi, "\\Effects", WORK_UNIT)
    shareset = effects + "\\" + SHARESET_NAME
    # object.create takes no class ID, so plug-in objects are created as children through object.set.
    waapi.call("ak.wwise.core.object.set", {
        "objects": [{"object": effects, "children": [
            {"type": "Effect", "name": SHARESET_NAME, "classId": EFFECT_CLASS_ID}]}],
        "onNameConflict": "merge"})

    parameters = ensure_work_unit(waapi, "\\Game Parameters", WORK_UNIT)
    rtpcs = []
    for name, prop, low, high, default in GAME_PARAMETERS:
        waapi.call("ak.wwise.core.object.create", {
            "parent": parameters, "type": "GameParameter", "name": name, "onNameConflict": "merge",
            "@Min": low, "@Max": high, "@InitialValue": default})
        rtpcs.append({
            "type": "RTPC", "name": "",
            "@PropertyName": prop,
            "@ControlInput": parameters + "\\" + name,
            "@Curve": {"type": "Curve", "points": [
                {"x": low, "y": low, "shape": "Linear"},
                {"x": high, "y": high, "shape": "Linear"}]}})
    set_object(waapi, shareset, {"@RTPC": rtpcs})
    existing = waapi.call("ak.wwise.core.object.get",
                          {"from": {"path": [parameters]}, "transform": [{"select": ["children"]}]},
                          {"return": ["name", "path"]}).get("return", [])
    for entry in existing:
        if entry.get("name") in RETIRED_GAME_PARAMETERS:
            waapi.call("ak.wwise.core.object.delete", {"object": entry["path"]})
            log("Removed the game parameter " + entry["name"] + ", which the page no longer uses")

    waapi.call("ak.wwise.core.object.create", {
        "parent": BUS_PARENT, "type": "Bus", "name": BUS_NAME, "onNameConflict": "merge",
        "@BusChannelConfig": AUDIO_OBJECTS_CHANNEL_CONFIG})
    bus = BUS_PARENT + "\\" + BUS_NAME
    set_object(waapi, bus, {"@Effects": [{"type": "EffectSlot", "name": "", "@Effect": shareset}]})

    attenuations = ensure_work_unit(waapi, "\\Attenuations", WORK_UNIT)
    waapi.call("ak.wwise.core.object.create", {
        "parent": attenuations, "type": "Attenuation", "name": ATTENUATION_NAME, "onNameConflict": "merge",
        "@RadiusMax": ATTENUATION_POINTS[-1][0]})
    attenuation = attenuations + "\\" + ATTENUATION_NAME
    waapi.call("ak.wwise.core.object.setAttenuationCurve", {
        "object": attenuation, "curveType": "VolumeDryUsage", "use": "Custom",
        "points": [{"x": x, "y": y, "shape": "Linear"} for x, y in ATTENUATION_POINTS]})

    containers = ensure_work_unit(waapi, "\\Containers", WORK_UNIT)
    events = ensure_work_unit(waapi, "\\Events", WORK_UNIT)
    waapi.call("ak.wwise.core.audio.import", {
        "importOperation": "replaceExisting",
        "default": {"importLanguage": "SFX"},
        "imports": [{"audioFile": os.path.join(sounds_folder, file_name),
                     "objectPath": containers + "\\<Sound>" + name}
                    for file_name, name, _, _, _, _ in SOUNDS]})

    for _, name, event, looping, volume, pitch_cents in SOUNDS:
        sound = containers + "\\" + name
        set_object(waapi, sound, {
            "@OverrideOutput": True,
            "@OutputBus": bus,
            "@3DSpatialization": 1,
            "@SpeakerPanning3DSpatializationMix": 100,
            "@EnableAttenuation": True,
            "@Attenuation": attenuation,
            "@IsLoopingEnabled": looping,
            "@IsLoopingInfinite": looping,
            "@Volume": volume})
        if pitch_cents:
            waapi.call("ak.wwise.core.object.setRandomizer", {
                "object": sound, "property": "Pitch", "enabled": True, "min": -pitch_cents, "max": pitch_cents})
        waapi.call("ak.wwise.core.object.create", {
            "parent": events, "type": "Event", "name": event, "onNameConflict": "replace",
            "children": [{"name": "", "type": "Action", "@ActionType": 1, "@Target": sound}]})

    banks = ensure_work_unit(waapi, "\\SoundBanks", WORK_UNIT)
    waapi.call("ak.wwise.core.object.create", {
        "parent": banks, "type": "SoundBank", "name": BANK_NAME, "onNameConflict": "merge"})
    waapi.call("ak.wwise.core.soundbank.setInclusions", {
        "soundbank": banks + "\\" + BANK_NAME, "operation": "replace",
        "inclusions": [{"object": events, "filter": ["events", "structures", "media"]}]})

    waapi.call("ak.wwise.core.project.save")
    log("Saved the Wwise project")

    shareset_info = waapi.call("ak.wwise.core.object.get",
                               {"from": {"path": [shareset]}},
                               {"return": ["shortId"]})
    return shareset_info["return"][0]["shortId"]


def generate_banks(waapi):
    log("Generating the Init and " + BANK_NAME + " banks for Windows")
    waapi.call("ak.wwise.core.soundbank.generate", {
        "soundbanks": [{"name": BANK_NAME}],
        "platforms": ["Windows"],
        "writeToDisk": True})


def write_ids_header(dest, shareset_id):
    path = os.path.join(dest, "DemoPages", "SpatialClusteringDemoIDs.h")
    write_text(path, "\n".join([
        "// Generated by tools/integration-demo/setup.py from the copy's Wwise project.",
        "#pragma once",
        "",
        "#define SPATIAL_CLUSTERING_DEMO_BANK \"" + BANK_NAME + ".bnk\"",
        "#define SPATIAL_CLUSTERING_DEMO_SHARESET_ID " + str(shareset_id) + "u",
        ""]))
    log("Wrote " + path)


def setup_wwise(root, dest, port):
    project = os.path.join(dest, "WwiseProject", "IntegrationDemo.wproj")
    sounds_folder = os.path.join(dest, "WwiseProject", "SpatialClusteringSources")
    make_sounds(sounds_folder)
    server, waapi = start_waapi_server(root, project, port)
    try:
        shareset_id = build_wwise_project(waapi, sounds_folder)
        generate_banks(waapi)
    finally:
        if server is not None:
            server.terminate()
            try:
                server.wait(timeout=30)
            except subprocess.TimeoutExpired:
                server.kill()
    write_ids_header(dest, shareset_id)


# ---------------------------------------------------------------------------------------------
# Authoring plug-in
# ---------------------------------------------------------------------------------------------

def install_authoring_plugin(root):
    """Builds the authoring plug-in from this repository and installs it, so that WAAPI knows its current properties."""
    build = os.path.join(REPO_ROOT, "build", "authoring")
    sdk = os.path.join(root, "SDK")
    commands = [
        ["cmake", "-S", REPO_ROOT, "-B", build, "-G", "Visual Studio 17 2022", "-A", "x64", "-T", "v143",
         "-DSPATIALCLUSTERING_BUILD_AUTHORING=ON", "-DWWISE_SDK_DIR=" + sdk],
        ["cmake", "--build", build, "--config", "Release", "--parallel"],
        ["cmake", "--install", build, "--config", "Release", "--component", "Authoring", "--prefix", root],
    ]
    for command in commands:
        log(" ".join(command))
        if subprocess.run(command, stdout=subprocess.DEVNULL).returncode != 0:
            sys.exit("Building or installing the authoring plug-in failed. Close Wwise and WwiseConsole, which lock the DLL.")
    log("Installed the authoring plug-in into " + root)


# ---------------------------------------------------------------------------------------------
# Build
# ---------------------------------------------------------------------------------------------

def find_msbuild():
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                           "Microsoft Visual Studio", "Installer", "vswhere.exe")
    if os.path.isfile(vswhere):
        found = subprocess.run([vswhere, "-version", "[17.0,18.0)", "-requires", "Microsoft.Component.MSBuild",
                                "-find", r"MSBuild\**\Bin\MSBuild.exe"], capture_output=True, text=True).stdout.splitlines()
        if found:
            return found[0]
    sys.exit("Could not find MSBuild for Visual Studio 2022.")


def build_demo(dest, configuration):
    project = os.path.join(dest, "Windows", "IntegrationDemo_Windows_vc170.vcxproj")
    command = [find_msbuild(), project, "/m", "/nologo", "/v:minimal",
               "/p:Configuration=" + configuration, "/p:Platform=x64"]
    log("Building " + configuration)
    result = subprocess.run(command)
    if result.returncode != 0:
        sys.exit("The build failed.")
    exe = os.path.join(os.path.dirname(dest), "..", "x64_vc170", configuration, "bin", DEMO_NAME, "IntegrationDemo.exe")
    log("Built " + os.path.normpath(exe))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--wwise-root", help="Wwise install folder (defaults to WWISEROOT or the parent of WWISESDK)")
    parser.add_argument("--steps", default="copy,authoring,wwise,build",
                        help="Comma-separated steps: copy, authoring, wwise, build")
    parser.add_argument("--force", action="store_true", help="Copy the Integration Demo again even if the copy exists")
    parser.add_argument("--configuration", default="Profile(StaticCRT)", help="Build configuration")
    parser.add_argument("--waapi-port", type=int, default=8095, help="HTTP port for the WAAPI server")
    args = parser.parse_args()

    root = wwise_root(args)
    source, dest = demo_paths(root)
    steps = {step.strip() for step in args.steps.split(",") if step.strip()}

    if "copy" in steps:
        copy_demo(source, dest, args.force)
        patch_platform_header(dest)
        patch_project(dest)
        patch_text_size(dest)
        patch_line_renderer(dest)
        patch_main_window(dest)
        patch_window_size(dest)
        patch_menu(dest)
    if not os.path.isdir(dest):
        sys.exit("No copy at " + dest + ". Run the copy step first.")
    if "authoring" in steps:
        install_authoring_plugin(root)
    if "wwise" in steps:
        setup_wwise(root, dest, args.waapi_port)
    if "build" in steps:
        build_demo(dest, args.configuration)


if __name__ == "__main__":
    main()

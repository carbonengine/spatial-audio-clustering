# Best Practices

## Bus Setup

- Insert the plug-in as an Effect on an Audio Objects bus. It cannot be inserted on sounds or containers and cannot be used for offline rendering.
- Use it on busses that carry many one-shots that are expensive to render as objects, such as weapon fire, impacts and debris.
- Inputs with more than two channels, such as ambience loops, always pass through untouched.
- Keep important sounds, such as dialogue or the player's own weapons, out of clusters by giving them a priority above the Priority Threshold, or by routing them to another bus.
- Use the Proximity Radius to keep sounds close to the listener separate.
- Use separate busses with their own settings for different categories, for example a smaller Cluster Width for dense sources such as turret fire and a larger one for spread-out sounds such as shields.

## Object Count

The plug-in only groups nearby inputs. It does not limit the number of outputs, so a busy scene can still need more objects than the audio device has. Wwise handles that:

- The audio device mixes the audio objects it cannot take into the main mix.
- To set your own cap, add the Wwise **3D Audio Bed Mixer** effect to a bus after the plug-in, such as the bus that the plug-in's bus routes into. Its **System-Eligible Audio Object Limit**, 0 to 512 and 64 by default, is the largest number of eligible System Audio Objects it outputs. It mixes the ones beyond the limit into the main mix.
- The limit applies while the bed mixer preserves System Audio Objects, as set by **Preserve System-Eligible Audio Objects**: with **Always**, or with **When Audio Device supports it**, the default, on a device that supports them. Otherwise it mixes them all into the main mix.
- The game must load the 3D Audio Bed Mixer too, see [Use it in your game](integration.md).

## Profiling

- In **Audio Devices > System**, monitor the system audio object consumption in real time.
- In **Views > Profiler > Audio Object List**, select the bus. The Post-Effects stage shows the plug-in's outputs, `Cluster <id>` and the passthrough outputs. The Pre-Effects stage shows its inputs.
- Selections in the Audio Object List drive the Audio Object 3D Viewer, the Audio Object Meter and the Audio Object Metadata views. Use the 3D Viewer to see the clusters in space.
- Start a capture and check the Capture Log. The plug-in posts a message when it is not on an Audio Objects bus, when it cannot create output objects and when it runs out of memory. The last two can repeat every frame, so each is posted at most once every 5 seconds.

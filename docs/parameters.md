# Parameters

All parameters can be driven by RTPCs. The Wwise property editor groups them like the table below, and its help panel has the same descriptions. Most scenes only need **Cluster Width**.

| Group | Parameter | Range | Default | Description |
|---|---|---|---|---|
| Clustering | Cluster Width, degrees | 0 to 15 | 10 | Largest angle between an input and a cluster for the input to join it. 0 turns off merging. |
| Clustering | Max Distance, game units | 0 to 1,000,000 | 0 | Largest distance between an input and a cluster for the input to join it, on top of the Cluster Width. Set it to about the size of the objects whose sounds should merge, such as a ship. 0 means no limit. The slider goes to 10000; type larger values. |
| Exclusions | Priority Threshold | 0 to 100 | 100 | Inputs with a priority above this value are never merged. 100 excludes nothing. |
| Exclusions | Proximity Radius, game units | 0 to 1,000,000 | 0 | Inputs closer to the listener than this are never merged. The slider goes to 1000; type larger values. |
| Advanced | Hold Time, ms | 0 to 5000 | 200 | Time an input must stay outside its cluster before it leaves, and time two clusters must stay close before they merge. |
| Advanced | Crossfade Time, ms | 0 to 1000 | 50 | Time over which a moving input fades between clusters. |
| Advanced | Distance Sensitivity | 0 to 1 | 0 | How much a difference in distance counts against the Cluster Width. 0 uses the angle only. |
| Advanced | Cluster Spread | 0 to 1 | 1 | Share of the cluster's angular size used as its minimum spread. |
| Advanced | Smoothing Time, ms | 0 to 2000 | 250 | Time over which an input's pull on its cluster's position fades in when it starts and fades out when it stops or moves. 0 changes the position at once. |

Hold Time and Crossfade Time are rounded to whole audio frames. At 48 kHz with 1024-sample buffers, one frame is about 21 ms. A crossfade always lasts at least one frame.

See [How it works](how-it-works.md) for what each parameter does in detail.

## Upgrading from 3.x

Version 4.0.0 removes the Object Limit and the loudness weighting of 3.0.0. The plug-in only groups nearby inputs, and each input counts once in its cluster's position, as in 3.1.0. To cap the number of objects, use Wwise itself, see [Object Count](best-practices.md#object-count).

- Update the plug-in in Wwise and in the game together. A 3.x plug-in in the game rejects the settings in banks made with 4.0.0 and does not start.
- Banks made with 3.0.0 or 3.1.0 still load, and their Object Limit value is ignored, including an RTPC on it.
- Delete any RTPC on Object Limit from your effects and ShareSets. Wwise keeps it in the project without a warning and writes it into new banks, where the plug-in ignores it.
- Banks made with 3.0.0 also get Max Distance off, the default Smoothing Time, and a Cluster Width above 15 treated as 15, since it went up to 180 degrees before 3.1.0.

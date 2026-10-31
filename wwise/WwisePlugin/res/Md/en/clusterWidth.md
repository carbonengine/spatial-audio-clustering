## Cluster Width

Largest angle, as heard from the listener, between an input and a cluster for the input to join that cluster. A larger angle merges more inputs into fewer outputs. A smaller angle keeps more spatial detail. Values between 5 and 10 degrees suit most scenes; the largest is 15.

At 0, inputs are not merged.

The plug-in does not limit the number of outputs. To cap it, set the System-Eligible Audio Object Limit of a 3D Audio Bed Mixer effect on a bus after this one.

**Note**: With Distance Sensitivity above 0, a difference in distance from the listener is added to the angle before it is compared with the Cluster Width. With Max Distance above 0, an input must also be within that distance of the cluster.

Units: degrees

## Max Distance

Largest distance between an input and a cluster for the input to join that cluster, on top of the Cluster Width. Set it to about the size of the objects whose sounds should merge, such as a ship, so that two objects in nearly the same direction keep separate outputs.

An input leaves its cluster after it has been farther than 1.5 × Max Distance from it for the Hold Time. Two clusters merge only when they are within Max Distance of each other. The Object Limit can still merge clusters that are farther apart.

At 0, distance does not limit clustering.

**Note**: The slider goes to 10000. Type larger values in the field.

Units: game units

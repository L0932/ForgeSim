# World-space units and scale audit

ForgeSim uses **one world unit = one meter**. This matches the glTF 2.0
[coordinate-system and units convention](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#coordinate-system-and-units).
Linear values include world positions, camera clipping distances, point/spot
light ranges, and distances returned by picking with a normalized world-space ray.
Camera fly speed is meters per second. Transform scale is a unitless multiplier;
rotations in scene files are radians. Light intensity has not been assigned a
physical unit by this convention.

Import preserves authored dimensions. A valid millimeter-size model stays small;
there is no automatic bounding-box normalization or unit guessing. A camera can
frame a tiny asset without enlarging its geometry. Export incorrect units again
from the authoring tool, or apply an explicit, inspectable instance Scale in the
Inspector (for example, 0.01 when deliberately converting centimeter coordinates
to meters). Such correction changes the scene instance, not the source file. Do
not apply that factor to an already meter-correct glTF merely because it looks small.

## Transform path

The importer reads mesh positions and authored node TRS/matrices directly. It
neither recenters nor rescales the source mesh to a preview size.

For each vertex the rendered world transform is:

```text
instance model matrix * ancestor node matrices * node matrix * node adjustment * vertex
```

Each ancestor adjustment participates beside its own authored node matrix.
`SceneNodeTransform.hpp` uses the authored matrix when present; otherwise it
composes translation, quaternion rotation and scale. `Transform::ModelMatrix()`
composes instance translation, rotation, scale and the negative pivot offset.
Choosing a new pivot compensates position to preserve geometry placement.

| Stage | Code | Scale behavior |
| --- | --- | --- |
| Mesh and node import | `engine/Assets/src/GltfLoader.cpp` | Retains source positions and transforms |
| Imported hierarchy | `apps/Sandbox/SceneNodeTransform.hpp` | Parent-first matrix composition; no unit factor |
| Instance placement | `apps/Sandbox/Transform.cpp` | Explicit instance scale and pivot |
| Rendering | `SandboxRenderer::AppendSceneNodeSubmissions` | Instance times evaluated hierarchy |
| Bounds | `ModelNodeQuery` and `CalculateSceneBounds` | Imported hierarchy followed by instance transform |
| Picking | `ModelNodeQuery::Pick`, `ViewportSelectionController` | Same instance and node transforms |
| Directional shadows | `SandboxRenderer` / directional projection | Fits world object bounds; no geometry resizing |

Model bounds include current node adjustments and generated displacement where
applicable. Displacement amplitude is in mesh-local units and is subsequently
scaled by node and instance transforms; it is not always a world-space meter value.
Bounds are axis-aligned enclosures. Rotation, separated meshes and repeated
transforming of an enclosure may increase reported extents compared with an
oriented or exact vertex measurement. They are not a substitute for CAD dimensions.

## Material gallery provenance

Audited at commit `a23be9d` and verified unchanged at main commit `f30a17b`, using
`apps/Sandbox/assets/models/PbrMaterialGallery.glb` (Git blob
`f38f9183206e078aaac171003eb451ffde7bea6e`). The GLB identifies its exporter as
`Khronos glTF Blender I/O v5.2.40`. Its active scene has 134 nodes, 117 meshes and
559,750 vertex records across active mesh instances.

The following measurements decode the actual POSITION buffer samples and apply
all active authored node transforms; they are not inferred from the saved camera.

| Measurement | X (m) | Y (m) | Z (m) |
| --- | ---: | ---: | ---: |
| Union of mesh-local minima before node transforms | -0.0026892091 | -0.0003500000 | -0.0003500000 |
| Union of mesh-local maxima before node transforms | 0.0017768554 | 0.0003500000 | 0.0005104981 |
| Model/world minimum | -0.0022400000 | -0.0079199999 | -0.0033499593 |
| Model/world maximum | 0.0064765626 | 0.0064941408 | 0.0003499593 |
| Final dimensions | 0.0087165626 | 0.0144141406 | 0.0036999186 |

`MaterialGallery.scene.json` uses instance position/pivot/rotation zero and scale
`[1,1,1]`, with no node adjustments or displacement. Its world dimensions are
therefore about **8.72 x 14.41 x 3.70 millimeters**. Most sphere meshes are already
about 0.0007 meters across, and adjacent sphere node translations are about 0.001
meters apart. The only nonidentity authored node scale is node 78's X multiplier
of about 1.0002326, which cannot explain an orders-of-magnitude size difference.

A second check using the production `LoadGltfScene` and `ModelNodeQuery` path
returned dimensions `0.00871656253, 0.01441414049, 0.00369991869` meters, agreeing
with the independent POSITION-buffer measurements to float precision.

The small values are in the exported mesh samples and translations. No extra unit
conversion was found in the inspected import/render/picking path. This identifies
the scale of this GLB; it does not establish whether that size was intended in the
original Blender project. The saved speed of about 0.0154743 m/s is a scene-authored
navigation value, not evidence of an importer applying that scale factor.

## Diagnostics and verification

Select an object, then expand **Inspector > Dimensions** for its model-space
bounds before the instance transform and world bounds afterward. With multiple
objects selected, these values describe the active object. Imported-node selections
show world extents under **World Bounds**. **ForgeSim Debug > Scene scale** shows
aggregate bounds for all objects, including hidden ones. An empty scene reports
no model geometry rather than presenting the workspace fallback as an asset size.
Six significant digits keep millimeter measurements visible.

`ForgeSim.Sandbox.WorldScale` loads `tests/assets/WorldScale.gltf` through the real
loader and verifies a one-meter cube, a millimeter cube with small mesh coordinates,
parent/child nonuniform scaling and translation, authored matrix scale, a rotated
negative-scale instance, pivot preservation, and matching geometry-pick distances.
The existing `SceneBounds` tests cover mixed objects and signed transforms.

For Windows, run Debug and Release CTest suites, then:

1. Open the Material Gallery sample. Its Dimensions should be approximately
   `0.00871656, 0.0144141, 0.00369992` meters at instance Scale 1.
2. Import `tests/assets/WorldScale.gltf`. Alt-select the Meter cube and Millimeter
   cube nodes; their World Bounds sizes should be 1 and 0.001 meters respectively.
3. Use an isolated one-meter cube to compare Scale 1 and 2. Rotate it and observe
   how an axis-aligned enclosure differs from physical edge lengths.
4. Change pivot, undo/redo, save/reopen and confirm placement and scale are retained.
5. Check object/node picking, focus, light placement and directional shadows.
   Compare a small prop and large scene without rescaling either for convenience.

The audit and diagnostics do not change existing camera framing, light marker
sizing or shadow fitting. Predictable editor markers and navigation across model
sizes remain the separate follow-up in #167.

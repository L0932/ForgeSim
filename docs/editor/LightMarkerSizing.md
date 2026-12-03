# Light marker sizing

The first increment of #167 separates editor light visualization and picking
from imported-model/scene size. The prerequisites and world-unit audit are in
[World-space units](../WorldSpaceUnits.md).

Markers use camera depth, vertical projection scale and the Scene viewport's
logical height. The origin cross has a nominal radius of 12 logical pixels; the
directional guide has a nominal length of 96. Camera-facing projections retain
those sizes as distance, FOV and viewport height change. The guide's world-space
direction is preserved, so it foreshortens when pointing toward the camera.
The cross is world-aligned and also foreshortens along individual axes.

Rendering and picking share `CalculateLightMarkerLayout`. The origin cross and
its picking sphere use the same world radius. Select the origin marker, rather
than the full directional ray bundle or point/spot range outline. Picking targets
are rebuilt after camera navigation and entity edits, using the current frame's
view/projection. The logical height is passed separately from framebuffer size
so display scaling does not change the interaction target's logical size.

An origin behind the camera, beyond far clipping, or with invalid projection
or viewport data gets no marker/picking target. Origins inside the scene near
plane remain visible and pickable. The editor-light guide pass enables depth
clamping and restores its previous GL state even if drawing fails; model rendering,
shadow passes, and the saved camera projection keep their normal clipping.
In very short or wide-FOV views, guide length is capped at half the origin depth
so its geometry cannot extend through the camera plane. Point/spot influence
volumes can still be visible when their origins are clipped; those world-space guides keep
the authored ranges and cone angles. Offscreen render callers default to output
pixel height unless they supply a logical viewport height.

No scene field, light position, direction, intensity, range, model transform or
shadow-fitting calculation changes. Suggested initial light placement when
opening a model directly still uses its bounds, under `CalculateInitialLightAnchor`.
Existing lights never move when importing unrelated objects.

This increment does not change selection focus/orbit neighborhoods, navigation
speed policy, or import-scale controls. Light focus currently still derives a
neighborhood from scene size; that and the explicit speed-to-selection workflow
remain follow-ups within #167. Do not close #167 after this patch alone.

## Verification

`ForgeSim.Sandbox.LightMarkerLayout` checks projected cross size and geometry-pick
agreement across millimeter, ordinary and large distances; several FOVs and
viewport heights; 1x/2x framebuffer scaling; a rotated off-axis camera; and invalid
or clipped origins. It also checks the generated directional marker's radius
against the picking sphere. These are CPU geometry checks, not Windows rendering
validation. A separate offscreen Mesa OpenGL smoke check drew a line fully
inside the near plane: normal clipping produced zero lit pixels, depth clamping
produced 26, and restoring normal clipping returned to zero. This checks GL
clipping semantics; it is not a native Windows ForgeSim visual test.

In Windows Debug/Release:

1. Open Material Gallery, then an ordinary prop and a large architectural scene.
   Check light-origin crosses remain readable at different viewing distances.
2. Click near the origin crosses to select directional, point and spot lights.
   Check the displayed cross and the selection target stay together while moving
   the camera, resizing the Scene panel and changing Windows display scale.
3. Without moving the camera/light, add a distant object or scale an unrelated
   model substantially. Existing markers must not change size. Delete/undo it.
4. Confirm point/spot ranges and cone angles retain their world-space sizes.
   Check directional shadow coverage and the lighting itself remain unchanged.
5. Check hidden lights, disabled lights, a maximized Scene view, near-camera
   markers, and screenshot capture. Move inside the camera's near clipping distance:
   the guide must remain whole and selectable while scene meshes still clip.
   Markers behind the camera must not be picked.

Keep visual results separate from the existing scene-dependent focus behavior,
which this increment deliberately leaves for the next patch.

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

## Focus and navigation

Light focus no longer uses the aggregate scene size. Directional-light anchors
use a fixed 0.25-meter radius neighborhood (0.5 meters across). Point and spot
lights use 10% of their own range, clamped to a radius of 0.0001 to 10 meters.
Adding, scaling or moving unrelated objects cannot change these neighborhoods.
The normal focus camera still adapts clipping to retain the scene in view.

Under **ForgeSim Debug > Camera**, **Adjust speed to selection** behaves as follows:

- Objects and imported nodes: set the base fly speed once to half the longest
  selected world-space bounds extent per second (about two seconds across it).
- Lights: set the base speed from half the current camera-to-light distance and
  enable temporary distance tracking for that selected light. Effective speed
  slows as the camera approaches and increases when moving away.

Both suggestions are clamped to 0.0001–10000 m/s. Ctrl adds the existing 10x slow
movement modifier. Selecting the gallery at Scale 1 still suggests about 0.0072 m/s.
A light 0.02 m away instead starts at 0.01 m/s, then slows further as it approaches;
it does not use the light's fixed focus neighborhood or rendered marker size.

**Base fly speed** remains the scene-saved value. The separate **Light distance
tracking** readout shows effective m/s while the mode is active. Movement uses a
temporary controller copy, so it never rewrites base speed or dirties the scene
on each frame. **Use fixed speed** stops tracking and keeps the current effective
speed as the new base. Editing the speed slider, resetting speed, or scrolling
fly speed also stops tracking; scrolling starts from the current effective value.
Selection changes, deleted lights and scene switching clear the temporary mode.
Click Adjust speed to selection again to activate it for another light.

Save/reopen preserves base speed, not tracking mode. Focus, Frame scene, imports
and orbit preserve base speed; effective speed follows camera distance while the
explicit light-tracking mode is active. A scene with no saved speed opens at the
default 10 m/s. Framing preserves the existing controller instead of substituting
the framing helper's default. Import unit correction remains the explicit instance
Scale described in #72, without automatic normalization or unit guessing.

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

Also verify navigation:

1. Select a tiny prop and click Adjust speed to selection. Verify a small m/s
   value appears, fine movement is practical, and Ctrl slows it further.
2. Set a recognizable manual speed. Focus (F), return with F, Frame scene, orbit,
   import another model, and return from orbit; speed must stay unchanged.
3. Save/reopen the scene and check its speed. Open a different scene without a
   saved speed and check the default 10 m/s is restored.
4. Select each light type and focus it before/after moving an unrelated object
   far away. The focused neighborhood must stay the same. F must still toggle
   back to the previous viewpoint.

CPU CameraNavigation checks cover speed suggestions and existing precision/manual
speed rules. SelectionFocus checks fixed/range-based light neighborhoods against
empty and huge unrelated scenes. Windows interaction and persistence checks remain
manual validation.

For distance tracking, select a directional/point/spot light, click Adjust speed
to selection, and approach it with RMB+W. Effective speed should decrease as you
approach. Try Use fixed speed, a wheel adjustment, manual slider changes, another
selection and save/reopen; each must leave the temporary mode off as described.
CameraNavigation tests cover this transient state, decreasing approach steps,
bounded distance calculations and preservation of the base controller speed.

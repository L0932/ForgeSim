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

The Camera checkbox **Adapt fly speed while focused (F)** defaults to checked and
applies for the editor session. Unchecking immediately restores the saved base
speed; rechecking waits for the next F press. It is not yet a persisted user setting.

Press **F** on an object, imported node, multi-selection or light to focus it and
activate temporary distance-aware fly speed. Moving toward the selection slows
navigation; moving away speeds it up. Objects use distance to their combined
world AABB surface, with a minimum proportional to their size so movement remains
usable on or inside the box. Lights use distance to the actual anchor, independent
of their framing neighborhoods, ranges and rendered marker sizes. All effective
speeds are clamped to 0.00000001–10000 m/s; Ctrl retains its 10x precision modifier.

**Current fly speed** shows the effective speed used for navigation. While adapting,
the Camera panel also shows the saved base speed. Editing the slider, resetting
speed, or scrolling fly speed stops adaptation; scrolling starts from the current
effective value. **Use fixed speed** keeps that value as the new saved base speed.
Changing the selection, deleting the target, framing the scene, starting orbit,
switching scenes, or pressing F again to restore the previous view clears the mode.
Free movement preserves adaptation to the same selection after the focus return
view has ended. The next F press exits adaptation and restores the original fixed
speed immediately, keeping the current viewpoint after movement. Without movement,
F also restores the previous viewpoint. A further F starts a fresh focus. Press F
again to reactivate it after a manual speed change.

Save/reopen preserves base speed, not the transient focus target or effective
speed. F and per-frame distance changes never rewrite saved speed or dirty the
scene. A scene with no saved speed opens at the default 10 m/s. Framing preserves
the existing controller instead of substituting the framing helper's default.
Import unit correction remains the explicit instance Scale described in #72,
without automatic normalization or unit guessing.

Light guide vertices are generated around a local origin. Camera-relative anchor
translation is calculated with double-precision subtraction before conversion to
the rendering matrix. Tiny marker segments therefore do not collapse when added
to a larger world coordinate. Point/spot range guides use the same local rendering
path while retaining their world-space ranges and cone angles.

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

1. Select a tiny prop, press F, and approach with RMB+W. Current fly speed should
   decrease; Ctrl slows it further. Repeat with the gallery, an imported node,
   multiple selected objects, and directional/point/spot lights.
2. Approach a light anchor extremely closely and rotate the view. Its guide must
   remain connected while in front of the camera. Passing behind the camera may
   hide the origin marker, as before.
3. Set fixed speed to 11, press F, move closer and farther, then press F again:
   speed must immediately return to 11 at the current viewpoint. A further F
   starts a new focus. Without movement, the second F also restores the previous
   viewpoint. Uncheck the Camera preference and verify F preserves fixed speed;
   recheck it and verify adaptation starts only on the next F.
4. Edit the speed slider, reset speed, scroll while flying, or use fixed speed;
   adaptation must stop and the displayed value must match subsequent movement.
   Change selection, delete the target, frame the scene, and switch scenes as well.
5. Save/reopen: only base speed persists. Focus and movement must not keep making
   the scene dirty. A different scene without saved speed should open at 10 m/s.

CameraNavigation checks cover target identity, surface-distance behavior, tiny
models, manual cancellation, decreasing approach steps and preserved base speed.
LightMarkerLayout also checks local segments and projected cross radius within
micrometers of a nonzero world anchor. SelectionFocus checks fixed/range-based
light neighborhoods against empty and huge unrelated scenes. Windows interaction
and persistence checks remain manual validation.

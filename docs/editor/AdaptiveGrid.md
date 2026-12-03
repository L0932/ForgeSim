# Camera-adaptive reference grid

The grid is visualization on world Y=0, replacing the old plane at Y=-0.75.
One unit remains one meter. No object, light, camera speed or saved scene changes.

Minor spacing uses powers of ten from 0.000001 to 1000000 meters. Camera altitude,
view direction, projection and logical viewport height select the tier. Major
lines occur every ten intervals. Red marks the real world X axis; blue marks Z.
The spacing readout is in **ForgeSim Debug > Viewport**, alongside grid visibility.

The finite patch follows the ground-plane view in snapped major-cell steps.
Placement hysteresis limits cell-boundary jitter. Adjacent decades blend
continuously using a smooth logarithmic transition. Shared lines are partitioned
into fine, middle and coarse layers, preserving their opacity at tier boundaries;
world axes are drawn separately. Nearly horizontal views use bounded look-ahead. Coverage adapts to viewport aspect with a bounded line count. This
increment does not implement an infinite horizon. Fine and distant lines fade
when their projected separation approaches a pixel. A continuous radial fade
hides the finite patch edge.

Vertices use local coordinates around the snapped anchor. Double-precision
camera-relative translation avoids adding tiny offsets to distant world positions.
Invalid/minimized or unsupported numeric views skip generation safely. Logical
viewport dimensions keep display scaling independent of framebuffer pixel count.

Layout, geometry and view-translation helpers belong to Renderer and require no
OpenGL context. Sandbox owns the cached layout. A dedicated instance of the
existing OpenGL DebugLineRenderer retains the grid VBO, rebuilding/uploading only
when geometry changes. Opacity/fade updates only change uniforms; they do not
re-upload vertices. Ordinary frames update matrices and draw. Shader hot
reload updates both grid and immediate debug-line renderers. Grid drawing restores
the depth-write mask, blend enable, blend equations and blend factors, and does
not occlude models resting on Y=0. Other debug geometry remains opaque.

## Verification

ForgeSim.Renderer.AdaptiveGrid covers scale tiers, hysteresis, signed snapping,
minor/major/axis colors, distant-anchor precision, portrait/wide and horizon views,
bounded geometry and invalid/minimized views.

On Windows, in Debug and Release:

1. Check Y=0 placement and the spacing readout in an empty scene.
2. Focus tiny models, ordinary props and large environments; approach and retreat.
   Spacing should adapt without changing dimensions or camera speed.
3. Navigate across positive/negative X and Z. The patch follows in snapped steps,
   while colored axes remain at the true world origin.
4. Zoom slowly across tier boundaries in both directions. Fine lines should fade
   and shared coarse lines should retain brightness, with no whole-grid switch.
   Look toward the horizon and check that the dense white band fades away.
5. Toggle visibility, resize/maximize, minimize/restore and capture a screenshot.
6. Check models on Y=0, selection, light markers and shadows, including higher DPI.

Manipulation snapping, rotated planes, user grid presets, and procedural infinite
shading remain out of scope.

## Grid depth range and extended coverage

The grid has its own perspective depth range. Its near plane decreases with
camera height above Y=0, and its far plane covers the visible faded patch. The
scene camera, saved clips, meshes, picking and shadows retain their original
projection. Drawing still does not write depth, so grid-only clipping cannot
occlude scene objects.

Coverage extends three times farther than the initial implementation; the radial
fade is wider and gentler. The line budget remains capped at 2048 intervals on
each side (16388 vertices across all four disjoint layers). Ordinary views may
have more lines, while cached geometry, uniform-only fades and four draw calls
remain unchanged. This is additional line work rather than a free distance change;
Windows frame-time comparison remains part of visual validation.

Check close ground inspection above/below Y=0, startup horizon extent, and scenes
with deliberately short saved clips. Mesh clipping must stay unchanged.

## Viewport scale badge

A small scale badge in the lower-right Scene viewport shows minor-cell
and major-line spacing using micrometers, millimeters, centimeters, meters or
kilometers. It also states that one world unit is one meter. The icon is a symbolic
grid, not a screen-space ruler: perspective means projected cell size varies
across the view. The values describe the active grid tiers, not model rescaling.

The badge follows the displayed grid, hides with grid visibility, moves above the
orbit hint, and uses a compact label in narrow viewports. The information readout does not capture input or appear in renderer-only
screenshot output. **Grid speed** remains available in **Debug > Camera**;
the viewport badge is a readout only.

## Precision navigation and small units

The badge uses ASCII `um` for micrometers so missing font glyphs cannot display
question marks. `100 um` is 0.1 mm, `10 um` is 0.01 mm, and `1 um` is 0.001 mm.
The grid still stops refining at 1 um; reaching the plane can make cells disappear.
It does not imply that models have changed size.

Fly speed can be set as low as 0.00000001 m/s. The slider, wheel, focused navigation
and scene validation share that limit. Ctrl retains its additional 10x precision.
Fractional camera translations accumulate across frames rather than being lost
when smaller than a float position increment. This does not make scene geometry
arbitrarily precise: float positions still impose resolution limits far from zero.

**Debug > Camera > Grid speed** is enabled by default and applies only while the
grid is visible. It slows navigation at small scales without rewriting saved
base speed and works without a focused selection. Users can toggle it off;
hiding/showing the grid preserves that choice for the editor session. Editing
speed, resetting it, using fixed speed, or scrolling fly speed disables adaptation
so explicit speed choices take precedence.

## Grid precision speed curve

Grid precision uses the current view's continuous ground-plane scale, before
power-of-ten quantization or the 1 um grid refinement floor. A smooth monotone
logarithmic curve prioritizes precise work rather than fast traversal. Approximate
guide points are:

| View scale | Speed | Approximate cells per second |
| --- | --- | --- |
| 1 cm | 0.03 m/s | 3 |
| 1 mm | 0.002 m/s | 2 |
| 10 um | 0.00001 m/s | 1 |
| 1 um | 0.0000005 m/s | 0.5 |

Normal speed returns at about 10 cm, with a smooth approach to the precision
range. These are curve guide points, not fixed speed bands; speed varies while
the badge describes discrete grid spacing. Ctrl adds the existing 10x slowdown.

Below 1 um, speed decreases further down to the supported minimum. A manual base
speed or slower focused-object speed remains an upper limit. Neither saved
speed nor grid refinement limits are changed. The setting is session-only and
defaults on; hiding the grid bypasses it without changing the checkbox.

## Sub-cell stability

Live grid rendering and speed-scale calculation use the camera's accumulated
position before rounding to float world coordinates. This prevents a slow movement
at micrometer spacing from advancing the grid in whole float-position steps.
Ordinary scene geometry retains its current float representation. Zero mouse
rotation no longer reconstructs the camera orientation unnecessarily.

A deterministic distant-anchor test verifies that slow sub-cell descent reuses
the same grid geometry and changes the local view continuously. Rebuilds still
occur for genuine spacing/coverage/snapped-region changes. World-fixed cells also
naturally grow on screen as the camera approaches Y=0; they are not screen-fixed.

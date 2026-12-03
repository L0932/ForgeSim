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

A small, noninteractive badge in the lower-right Scene viewport shows minor-cell
and major-line spacing using micrometers, millimeters, centimeters, meters or
kilometers. It also states that one world unit is one meter. The icon is a symbolic
grid, not a screen-space ruler: perspective means projected cell size varies
across the view. The values describe the active grid tiers, not model rescaling.

The badge follows the displayed grid, hides with grid visibility, moves above the
orbit hint, and uses a compact label in narrow viewports. It does not capture
input or appear in renderer-only screenshot output.

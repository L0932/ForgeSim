# Camera-adaptive reference grid

The grid is visualization on world Y=0, replacing the old plane at Y=-0.75.
One unit remains one meter. No object, light, camera speed or saved scene changes.

Minor spacing uses powers of ten from 0.000001 to 1000000 meters. Camera altitude,
view direction, projection and logical viewport height select the tier. Major
lines occur every ten intervals. Red marks the real world X axis; blue marks Z.
The spacing readout is in **ForgeSim Debug > Viewport**, alongside grid visibility.

The finite patch follows the ground-plane view in snapped major-cell steps.
Hysteresis limits tier/cell-boundary flicker. Nearly horizontal views use bounded
look-ahead. Coverage adapts to viewport aspect with a bounded line count. This
increment does not implement an infinite horizon or cross-fading tier changes.

Vertices use local coordinates around the snapped anchor. Double-precision
camera-relative translation avoids adding tiny offsets to distant world positions.
Invalid/minimized or unsupported numeric views skip generation safely. Logical
viewport dimensions keep display scaling independent of framebuffer pixel count.

Layout, geometry and view-translation helpers belong to Renderer and require no
OpenGL context. Sandbox owns the cached layout. A dedicated instance of the
existing OpenGL DebugLineRenderer retains the grid VBO, rebuilding/uploading only
when layout changes. Ordinary frames only update matrices and draw. Shader hot
reload updates both grid and immediate debug-line renderers. Grid drawing restores
the depth-write mask and does not occlude models resting on Y=0.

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
4. Move slightly back and forth near tier boundaries to check for flicker.
5. Toggle visibility, resize/maximize, minimize/restore and capture a screenshot.
6. Check models on Y=0, selection, light markers and shadows, including higher DPI.

Manipulation snapping, rotated planes, user grid presets, and procedural infinite
shading remain out of scope.

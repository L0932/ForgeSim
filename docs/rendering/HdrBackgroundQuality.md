# HDR background quality

Issue #165 starts by correcting filtering in the existing environment path.
HDR uploads already generate mipmaps. The panorama conversion sampler now uses
trilinear minification, and the conversion shader uses explicit texture gradients
with corrected longitude derivatives across the panorama's 0/1 wrap seam.
The background shader selects a cubemap mip level from the projected pixel
footprint instead of always forcing the base level.

The explicit-gradient semantics are defined in the Khronos GLSL specification:
https://registry.khronos.org/OpenGL/specs/gl/GLSLangSpec.4.60.html

## Current dimensions

This first increment retains the existing 512-pixel cubemap faces, 32-pixel diffuse
irradiance faces, and 128-pixel specular-prefilter faces. It provides a comparison
of filtering changes before configurable background resolution is introduced.
Filtering the conversion can affect lighting/reflections as well as the visible
background because they currently share the converted environment cubemap.

A 16K source still passes through the 512-pixel cubemap. Correct filtering can
reduce aliasing, but cannot retain detail beyond that cubemap's spatial resolution.
Separate background-resolution settings and transactional quality changes remain
follow-up work within #165.

## Automated checks performed

The exact old/new fragment shaders compiled and linked in a temporary EGL test
harness using Mesa llvmpipe. A software OpenGL 4.6/GLSL 460 version override was
used; this is not native Windows GPU validation. The test harness generated its
own fullscreen vertex shader, textures, mip chains, and floating-point target.

| Synthetic case | Before | After |
| --- | ---: | ---: |
| High-frequency panorama stripe variance after minification | 0.054515 | 0.001028 |
| Color-coded mip-level discontinuity across longitude seam | 0.698527 | 0.000356 |
| High-frequency cubemap stripe variance when drawn smaller | 0.112627 | 0.000494 |

Stripe cases used detail beyond the output sampling rate, for which an averaged
result should replace alias patterns. The seam case used distinct uniform colors
at each mip level to expose erroneous selection of very coarse mips at the wrap.
These results validate synthetic filtering behavior, not photographic HDR quality,
loading performance, or GPU memory consumption on Windows.

## Windows visual comparison

1. Use the same Release build, scene, camera, viewport dimensions, exposure,
   environment intensity and display scale for all comparisons.
2. Capture the existing 4K and 16K `brown_photostudio_02` backgrounds before applying
   the patch. Save the viewpoint so it can be restored exactly.
3. Apply the patch, rebuild that configuration, restart ForgeSim and reopen the
   saved scene. Restarting also recreates the cubemap with the corrected sampler;
   shader hot reload alone does not regenerate an already converted environment.
4. Compare window frames, branches and foliage while stationary and rotating.
   Inspect the panorama wrap and cubemap boundaries for new blur bands or seams.
5. Compare a reflective and a rough object under the same environment. Record any
   visible lighting/reflection changes instead of assuming they are unchanged.

Record actual Windows results in the PR. Configurable background resolution will
need its own matched comparison of detail, resource costs and failure recovery.

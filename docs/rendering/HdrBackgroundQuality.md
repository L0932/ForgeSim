# HDR background quality

Issue #165 starts by correcting filtering in the existing environment path.
HDR uploads already generate mipmaps. The panorama conversion sampler now uses
trilinear minification, and the conversion shader uses explicit texture gradients
with corrected longitude derivatives across the panorama's 0/1 wrap seam.
The background shader selects a cubemap mip level from the projected pixel
footprint instead of always forcing the base level.

The explicit-gradient semantics are defined in the Khronos GLSL specification:
https://registry.khronos.org/OpenGL/specs/gl/GLSLangSpec.4.60.html

## Background resolution

Under **ForgeSim Debug > Environment asset > Background resolution**, select
512, 1024 or 2048 pixels per cubemap face. The default is **2048**. Changes apply
after the editor frame; no restart is needed to compare resolutions. The source
image must contain sufficient detail for higher resolutions to improve it.

Resolution is saved with the scene under
`rendering.environment.backgroundFaceSize`. Changing it marks the scene dirty;
Save or Save As records it, and opening that scene restores it even if the HDR
path is unchanged. New scenes and older scenes without the field use 2048.
Unsupported values and malformed JSON values are rejected before scene replacement.
The former local `environment-background.json` preference is no longer read or
written; an existing copy may remain unused on disk.

Resolution changes do not add scene undo entries, matching the existing rendering
controls. Changing HDR, duplicating objects, and transferring a scene to another
project preserve its selected resolution. A failed runtime quality change leaves
both the authored scene value and active cubemap intact. A startup allocation
failure keeps the working 512 background and logs a warning without rewriting the
scene's requested value. The UI shows the active fallback separately and offers a
retry, so saving cannot silently substitute it for the authored setting.

| Resource | Face size | Relationship to background setting |
| --- | ---: | --- |
| Lighting-source cubemap | 512 | Fixed |
| Diffuse irradiance | 32 | Fixed |
| Specular prefilter | 128, five mips | Fixed |
| Visible background | 512 / 1024 / 2048 | Scene setting; default 2048 |

At 512 the background reuses the lighting-source cubemap. Higher resolutions
create a separate background cubemap from the retained HDR texture. Changing
only background resolution does not regenerate the lighting maps or decode the
HDR again. Source conversion filtering from the first increment still applies
consistently to both background and lighting conversions.

Full RGB16F mip-chain texel storage is approximately 12 MiB at 512, 48 MiB at
1024 and 192 MiB at 2048. At higher settings, the separate background is in
addition to the existing 512 lighting-source cube. Driver padding, source HDR,
other lighting maps, and temporary resources are excluded. During replacement,
the old and new background may coexist until the new one commits.

Quality validation, device cubemap limits, and texture-storage allocation checks
run before replacement. Failed runtime changes retain the active background and
setting; scene settings change only after successful application. Environment
switches stage background, source and lighting resources together. HDR source
texture dimensions/storage and capture depth storage are checked as well. Save/reopen uses the normal scene document writer and reader.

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

Record actual Windows results in the PR. Use the resolution controls for a matched comparison of detail and resource costs.

## Resolution-control checks

Headless CTest coverage:

- `ForgeSim.Sandbox.EnvironmentBackgroundQuality`: supported sizes, malformed
  scene fields, save/reopen and independent scene resolutions, dirty-state tracking,
  legacy defaults, fixed lighting dimensions and texel-size estimates.
- `ForgeSim.Renderer.TextureCubeAllocation`: mocked GL device limits and storage
  failures, preserving an existing cubemap and releasing failed temporary handles.
  This also covers HDR source texture limit/storage failures; no real OOM is forced.

An additional temporary EGL harness exercised the actual C++ Texture2D,
TextureCube and EnvironmentMapProcessor implementations with the checked-in
shaders on Mesa llvmpipe. Its 4096 x 2048 synthetic panorama produced these
base-face stripe variances: 512: 0.0140182; 1024: 0.0538924; 2048: 0.0668491.
The higher-resolution cubes retained more of the test pattern. The existing 512
lighting-source cube read back identically before and after those conversions,
and the harness completed without GL errors. These are synthetic software-renderer
checks, not native Windows visual/performance results or a measured GPU budget.

For Windows validation, use the same 16K HDR/viewpoint and switch between 512,
1024 and 2048. Inspect window frames and foliage while stationary and rotating,
then compare reflective/rough objects for unchanged lighting. Save and restart to confirm the chosen resolution persists. Save one scene at
512 and another at 2048 using the same HDR, then alternate between them to verify
scene-specific application. Older files without the field should start at 2048. Use `--loading-diagnostics` to record background conversion wall time.
Record actual viewport resolution, selected quality, loading timings, and observed
artifacts in the PR; do not claim synthetic checks establish photographic quality.

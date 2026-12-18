# Changelog

This file records meaningful changes in published ForgeSim releases.

Changes under Unreleased have not yet been published. Git history
contains the detailed implementation record.

## [Unreleased]

## [0.1.0-preview.16] - 2026-12-18

### Changed

- Preview downloads now use consistent filenames for the portable ZIP,
  Windows installer, and their SHA-256 checksums (#154).
- Move the Asset Browser, thumbnail previews, workspace docking, and editor
  themes into a reusable Editor module. Existing layouts and preferences
  carry forward (#161).

### Added

- Launch a scene in the standalone ForgeSimPlayer, navigate with the free
  camera, or run a hidden one-frame rendering check (#187).
- Double-click ForgeSimPlayer to open the scene configured in
  `ForgeSimPlayer.json`. Relative paths keep working when you move the
  package folder (#188).
- Export a saved scene with **Build → Windows x64…**. Each build creates
  a new runnable folder with the player, dependencies, and notices (#189).
- Remember recovered asset folders per scene across editor restarts without
  rewriting scene files (#111).
- Offer a one-time texture fallback when opening scenes with unusable glTF
  texture coordinates, with details on affected materials and textures (#111).
- Add a Windows camera orbit script in `tools/presentation/` for showcase
  capture, with configurable duration, speed, direction, and startup delay.
- Start Sandbox in windowed mode with a custom `--width` or `--height`.
- Hide the main menu bar in F11 Presentation Mode and expand the Scene viewport
  to fill the application client area. Restore the previous view with F11 or Escape.

## [0.1.0-preview.15] - 2026-12-09

- Rename individual scene objects in the Inspector or inline in the Hierarchy,
  including linked and detached models.
- Duplicate or delete scene objects from the Hierarchy context menu, or create
  an empty group directly under an object.
- Navigate scene objects and imported nodes with the arrow keys.
- Reveal objects selected in the viewport in the Hierarchy.

- Create, rename, and transform empty scene groups with undo and save support (#153).
- Set and clear scene object parents from the Inspector with world placement
  preserved, undo/redo, and scene persistence. Reparent multi-object selections
  as one operation through the Inspector or Hierarchy (#153).
- Create empty groups from the Hierarchy context menu and drag scene objects
  onto a parent or the scene root. Collapse parent rows, omit cyclic parent
  choices, and move multi-object selections with a centered gizmo (#153).
- Duplicate scene subtrees with remapped parents and delete them after
  confirmation. Each operation supports undo and redo (#153).
- Focus a selected group or parent using the bounds of its visible descendants (#153).

- Track imported model source revisions in scene files and retain unresolved
  overrides without applying them when the source revision or targets cannot be
  verified (#152).

- Show linked model and override status in the Hierarchy and Inspector, reveal
  model sources in the Asset Browser, and support undoable source reverts (#152).

- Detach a linked model into an independent project copy with its dependencies,
  preserving its instance edits and supporting undo and redo (#152).

- Store imported node deletions as reversible scene overrides without copying
  model files and allow restoring individual removed nodes. Keep detachment
  snapshots in a generated directory and reuse identical model data across
  Save As transfers (#152).

- Extract a detached model subtree as a separate scene object.
- Save a detached model subtree as a reusable model asset in the Asset Browser
  using the selected node name. Export the visible nodes of a detached object
  directly from its Inspector using the object name.

- Keep verified overrides through glTF JSON formatting and exporter metadata
  changes while continuing to reject changed node and material bindings (#152).

### Fixed

- Keep imported models pickable after scaling them down.

## [0.1.0-preview.14] - 2026-12-03

### Added

- Add a camera-adaptive reference grid on Y=0 with power-of-ten minor spacing,
  distinct major lines and world axes, snapped camera-following placement, and
  a spacing readout in Debug > Viewport. Cache geometry and GPU uploads until the
  layout changes; preserve model dimensions, camera speed and scene coordinates (#60).
  Blend adjacent grid levels smoothly, preserve shared-line brightness, and fade
  dense horizon lines and finite patch edges. Keep fade updates in shader uniforms.
  Extend visible coverage with a gentler fade and retain the vertex cap. Give the
  grid an independent depth range for close inspection without changing scene clips.
  Show a viewport scale badge with readable minor/major spacing and the fixed
  meter-based world-unit convention. Use font-safe micrometer labels and add
  optional grid precision navigation, lower saved fly speeds, and accumulated
  fractional camera translation for tiny-scale inspection. Tune grid precision
  with a continuous scale-based curve that retains normal speed at larger scales
  and remains practical from centimeters down to micrometers. Use accumulated
  camera precision for stable sub-cell grid movement without unnecessary geometry
  rebuilds. Keep the viewport scale badge informational and Grid speed in Camera.
  Default Grid speed on while the grid is visible, preserve an explicit off choice,
  and favor a few cells per second for small-scale precision work.

- Activate temporary distance-aware fly speed when focusing objects, model nodes,
  multiple objects or lights with F. Show the current effective speed in the Camera
  control, preserve the saved base speed, and stop adaptation on manual speed edits
  or selection changes. Remove the separate Adjust speed to selection action.
  Preserve fly speed during framing and remove unrelated scene bounds from light
  focus neighborhoods (#167). Add a session checkbox for F speed adaptation and
  restore the original fixed speed on the next F press, including after flying.

- Size editor light markers and their picking targets from camera depth and
  viewport height rather than scene bounds. Keep marker sizing stable across
  asset scales and display scaling, without changing light ranges or shadows
  (#167; marker-sizing increment). Enlarge close-inspection guides and keep
  front-facing markers visible and pickable inside the scene near plane, with
  depth-clamp state scoped to the editor-light pass. Build guides in local coordinates
  with camera-relative translation to prevent close-up line collapse.

- Document meter-based world units and audit the material gallery's authored scale.
  Show model/world dimensions in the Inspector and scene bounds in Debug, label
  camera speed and clipping in meters, and test known-size imports through node
  and instance transforms, pivot changes, and picking (#72).

- Add Asset Browser name search across the current folder and subfolders, with
  case-insensitive ASCII matching, relative paths, Clear, and cached results.
  Filter models, GLB, glTF, textures, HDR images, and scene files by type.
  Right-click a file or folder to show and select it in Windows Explorer.

- Add scene-saved 512/1024/2048 HDR background resolution controls with a 2048
  default for new and older scenes without the field. Restore each scene's value
  independently of its HDR path, keep lighting-map sizes fixed, and preserve the
  active scene and environment when a quality change fails (#165).

- Confirm cross-project Save As, collect each scene's model/image dependencies,
  copy into a fresh destination folder, and rewrite portable references.
  Stage renderer resources before saving, roll back new files on failure,
  and require consent for new manifests and clearing old-project undo/redo (#145).

- Keep external HDR and height-image copies out of the application directory.
  Guide users to choose a project folder and refresh Asset Browser after image
  imports (#145).

- Add explicit project-folder selection for new unsaved scenes and confirm
  copying external glTF/GLB models, buffers and textures into the project.
  Preserve existing asset files, return portable references, refresh Asset
  Browser, and clean up new model copies if loading fails (#145).

### Fixed

- Use mipmapped HDR-to-cubemap sampling with corrected panorama-seam
  derivatives and footprint-based skybox mip selection to reduce environment
  background aliasing (#165).

## [0.1.0-preview.13] - 2026-12-01

  ### Fixed

- Center thumbnail labels beneath their icons and improve folder-tree
  text alignment and selection padding (#125).
- Allow viewport mouse navigation while the Asset Browser is selected (#125).
- Reject scene saves into a different project asset root when existing
  asset references would become invalid. Report the conflict before
  writing the destination file (#125).

### Added

- Add an Asset Browser under View with project folder navigation, breadcrumbs,
  refresh, model-file labels and viewport drag-and-drop importing. Place models
  at the cursor's ground-plane intersection, preserve the camera view, and
  support import undo/redo. Reject stale or outside-project drag references (#125).
- Show folder/model/file icons and a thumbnail grid in Asset Browser, with a List
  toggle, background image decoding, bounded preview caching, and image-size
  limits. Clear previews on Refresh and project changes (#125).

  ### Changed

- Open the Asset Browser by default alongside Console and increase the
  bottom panel's default height. Start Debug categories collapsed (#125).
- Preserve editor control opacity while navigating the viewport and when
  controls are disabled (#125).

## [0.1.0-preview.12] - 2026-11-25

### Fixed

- Fix portable packaging by removing an incorrect duplicate sky HDR install path
  (#150).
- Reduce repeated scene-loading work by reusing unchanged self-contained GLB CPU
  and GPU resources, validating source size/time and texture import policy.
  Rebuild per-scene displacement and preserve saved node overrides (#135).
- Keep up to four image-decode workers busy across uneven image sets, preserving
  source image indices, ordered errors and graphics-context ownership (#135).
- Accelerate decoded-pixel cache integrity checks with CRC32, compute write
  checksums outside the mutex, and safely rebuild stale/corrupt v2 entries (#135).
- Keep the HDR image picker folder history separate from Open Scene.
- Remove shadowed bounds variables in orbit controls, resolving MSVC warning C4456.

### Added

- Store eligible decoded images losslessly with LZ4 in the versioned v3 cache,
  retaining raw fallback, stored-byte budgets, CRC checks, and source recovery.
  Add compression/restoration timings and package the static LZ4 license (#148).
  The reference scene cache uses 45.4% less disk space, with a three-run median
  restarted load of 2.68 seconds.
- Opt-in decoded-image cache benchmark comparing raw pixels, LZ4 and lossless DEFLATE
  storage sizes, write costs and warm restore times with exact pixel validation (#148).
- Load startup and New Scene from a bundled default scene template as an unsaved
  copy, restoring its camera viewpoint, directional light and sky environment.
  Include the template and Lonely Road Afternoon PureSky HDR in packages (#149).
- Accelerate PNG decompression with pinned, statically linked libdeflate while
  retaining stb pixel conversion, native 16-bit height decoding and an optional
  stb-only build. Include the dependency notice in runtime packages (#135).
- Add optional scene-loading diagnostics for per-model resources, image decode,
  cache checksums/I/O/lock waits, environment stages and CPU payload sizes, with
  a three-scenario benchmark guide and measured results (#135).
- Add Console Copy log and per-entry Copy line actions for copying retained
  messages and commands, including log entries hidden by display filters.
- CPU height displacement with linear 8/16-bit PNG sampling, bounded triangle
  subdivision, rebuilt normals/tangents, and optional smooth-seam stitching.
- Per-object material height controls with embedded/external PNG selection,
  independent height UV mapping, undo/redo, duplication, and scene persistence.
  External height images are copied into the project without overwriting files.
- Opt-in displacement tools for flat/displaced comparison scenes and baking static
  GLB geometry while preserving source materials and textures. Document both
  ForgeSim height overrides and Blender modifier-based GLB export (#132).
- Native Windows HDR environment image picker with active asset-root display.
  Images outside the asset root are copied into its environments folder without
  overwriting existing files; selected environments save as portable references.

## [0.1.0-preview.11] - 2026-11-21

### Fixed

- Improve depth precision and automatic framing with scale-aware clipping.
  Restore temporary focus clipping during navigation, prevent overlapping focus
  and orbit modes, and accept focus shortcuts over the viewport (#136).
- Keep Ctrl+F object orbit and the Camera checkbox synchronized through the same
  saved orbit action.
- Save viewport grid, light guide, bounds, selection highlight and transform gizmo
  visibility per scene, restoring defaults for older files and new scenes.
- Correct split-sum environment specular lighting to use normal-incidence
  reflectance, avoiding duplicate Fresnel brightening at grazing view angles.
- Correct normal-map bitangent handedness for glTF meshes without tangents and
  for transformed normal-map UVs, preserving authored tangent attributes.
- Correct Inspector base-color and emissive previews using independent source-color
  textures. Add packed RGB, roughness (G), and metallic (B) views without changing
  rendering textures, source images, or material factors.
- Startup and New Scene now share an empty workspace with a reference grid,
  directional light, neutral background, studio environment lighting, and an angled
  camera with a 0.1 near clip. The Material Gallery remains available through Samples.
  Empty scene startup no longer loads an unused gallery model.
- Creating a new scene restores default viewport visibility, including the reference
  grid, scene light guides, selection highlight and transform gizmo.

### Added

- A scene-persistent Camera checkbox for orbiting one selected showcase object,
  restoring its target, viewpoint and Orbit mode hint when opened.
- Separate GUI controls for selection highlighting and transform gizmo visibility,
  with Shift+H retained as a combined hide/show shortcut.
- Shift+H toggles the selection tint and transform gizmo together,
  keeping the Inspector selection active. It works over viewport content.
- Scene-persistent Standard/sRGB display output alongside the default ACES
  approximation, with exposure retained and HDR highlights clipped for comparison.
- Full-resolution Inspector texture inspection with fit, 1:1, pointer-centered
  zoom, drag panning, and source pixel values for comparing exported texture data.
  Fit follows window resizing; manual zoom and pan remain stable until Fit is selected.
- Support glTF `KHR_materials_unlit` materials, including required extension
  declarations, base-color textures, vertex colors and existing alpha modes.

## [0.1.0-preview.10] - 2026-11-16

### Added

- Bundled Chess Board sample with chess pieces, a wooden tea table, Thatch
  Chapel HDRI, saved viewpoint, node adjustments, preview image, and packaged
  Poly Haven asset attribution.
- Scene and full-editor PNG screenshots through Capture, F9, and Ctrl+F9,
  with an output-folder picker, unique filenames, and capture feedback.
- Shift+Space maximizes or restores Scene while preserving the dock layout.
- Per-scene vertical HDRI flipping, applied consistently to the environment
  background, diffuse lighting, and specular reflections.
- Persistent editor preferences for reference grid, scene light guides,
  and object bounds visibility across scene changes and application restarts.
- Imported model node selection through Hierarchy or Alt-click geometry,
  with subtree highlighting, focus, and inspection of local transforms,
  world bounds, mesh references, and associated materials.
- Per-instance node transform adjustments through Inspector and scene gizmos,
  including translation, rotation, local-axis scale, world/local axes, Reset,
  undo/redo, and version 5 scene persistence. Rendering, shadows, picking,
  bounds, and focus follow the adjusted hierarchy. Model instances retain
  independent adjustments without changing shared source assets.
- Toggle selection focus and the previous camera view with F, Hierarchy label
  double-clicks, or Camera controls. Supports objects, groups, node subtrees,
  and lights.
- Ctrl+F selection orbit with RMB-drag rotation, wheel zoom, Camera controls,
  and an on-screen navigation hint. Exiting orbit can restore the previous view.
- Shift+H toggles selection highlighting without clearing the selection.

### Changed

- Startup loads the bundled Material Gallery scene with its saved camera,
  navigation speed, lighting, and rendering settings.
- Group environment background visibility and vertical flipping under
  Environment asset.
- Centralize JSON schema-version constants for editor preferences and
  project manifests.

### Fixed

- Refresh model bounds immediately after node undo/redo so model picking
  and directional shadow fitting use the current geometry.

## [0.1.0-preview.9] - 2026-11-12

### Added

- Ctrl/Shift multi-selection for model instances in Scene and Hierarchy, with
  group highlighting, focus, transforms, pivots, visibility, deletion and
  duplication. Group edits support one-step undo/redo; Inspector values and
  materials describe the active member. Internal glTF nodes remain read-only.
- Expand model instances in Hierarchy to browse read-only glTF nodes, meshes,
  primitive counts, and material references.
- Scene authoring controls: GameObject menus for built-in cubes and directional,
  point, and spot lights; deletion with Delete; and duplication with Ctrl+D for
  model instances, cubes, point lights, and spot lights. Creation, deletion, and
  duplication support undo/redo, selection, visibility, and scene persistence.
- Read-only Inspector material values and texture-map previews with dimensions,
  UV sets, packed-channel descriptions, hover previews, responsive columns, and
  a compact summary of unassigned maps.
- Searchable Help > Keyboard Controls reference and context-aware F focus for
  selected model instances and lights, shared with the Camera-panel action.
- Import glTF models into the active scene for side-by-side comparisons, with
  independent model materials, bounds, selection, and save/reopen support.
- Camera fly-speed and near/far clipping controls, mouse-wheel speed adjustment
  during right-mouse navigation, Ctrl precision movement, and scene framing.
- Per-scene fly-speed persistence, independent of explicit viewpoint capture.
- Bundled directional-shadow starter and material-gallery scenes, available from
  File > Open Sample without project-root configuration.
- Samples browser with screenshot previews, editable sample copies, and local
  scene opening using automatic asset-root discovery.
- Sample setup, asset provenance, and distribution guidance in the application
  package, with package-relative credit links and its build version.
- Project and sample-pack manifests with portable asset roots, shared discovery
  for editor and command-line opens, and a bundled application manifest.
- `project.root.auto` to clear explicit root overrides for subsequent scene opens.
- Missing-asset recovery with model and folder pickers, retry, and cancellation.
- A checked-by-default texture-fallback option for local sample opens, without
  changing the global texture policy.

### Changed

- Default camera fly speed to 10 units/s for new scenes and files without saved
  navigation speed; replace automatic speed with a reset-to-10 action.
- Allow directional lights to be removed entirely, saved as absent, and recreated.
- Place the default directional light above the grid in new scenes.
- Number duplicated object names instead of accumulating Copy suffixes.
- Identify saved scenes by filename in the toolbar and load/save messages.
- Remember model-import and missing-model dialog folders independently from
  scene Open and Save As across Windows sessions.

### Fixed

- Reset camera navigation from the active scene after New, Open, and model import,
  including when viewpoint restoration bypasses automatic framing.
- Use workspace clipping defaults for empty scenes so the reference grid is not
  cut off by placeholder bounds. Give empty-scene light guides and picking a
  consistent workspace size after New/Open.
- Fit selection focus to the current view for tighter framing of long, flat models;
  retain scene-wide far clipping after focusing lights or small objects.
- Direct external model imports discover their project manifest, or use the
  model folder when none exists, avoiding invalid scene references after GPU
  loading. Incompatible explicit roots are rejected before loading.
- Unused source materials no longer cause GPU upload failures after texture
  fallback creates compatible material variants for actual mesh primitives.
- Reset Layout restores the Samples window's default size and position,
  including clearing saved placement when the window is closed.
- Windows asset-root tests compare filesystem identity rather than path spelling.
- Link light validation into scene-edit-history tests and remove a shadowed
  local bounds variable in the model-import path.

## [0.1.0-preview.2] - 2026-10-26

### Added

- Windows installer generated through CPack NSIS.
- Start Menu shortcuts and application uninstallation.
- Detection of existing installations when installing a replacement version.
- GitHub Actions validation for Windows Debug and Release builds and headless tests.

### Fixed

- Scene-save path tests now compare filesystem identity rather than path spelling.

## [0.1.0-preview.1] - 2026-10-24

### Added

- Relocatable Sandbox installation with bundled resources and compiler runtime dependencies.
- User-data directories for editor settings and default scene saves.
- Portable Windows ZIP generation through CPack with a SHA-256 checksum.
- Installation instructions, release notes, and third-party notices.
- Application version information generated from CMake configuration.
- Version reporting in startup diagnostics and the Sandbox debug panel.
- Release numbering and tagging conventions documented in docs/Releasing.md.

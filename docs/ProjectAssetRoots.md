# Project asset roots

Scene opening through **File > Open Scene**, the local-scene Samples browser,
and `--scene` uses the same root discovery policy. The Console command `project.root "directory"` sets an explicit
override for subsequent ordinary opens; `project.root.auto` restores discovery.
Querying `project.root` does not disable discovery. A CLI `--project-root` remains
an explicit override for editor opens until cleared.

## Manifest format

Place `ForgeSim.project.json` in the project or sample-pack folder:

```json
{
  "version": 1,
  "assetRoot": "."
}
```

`assetRoot` is required. Use `.` for the manifest folder, or a portable relative
subfolder such as `content`. Paths use forward slashes; absolute paths, drive
prefixes, empty components, and `.` or `..` components within a subfolder path
are rejected. The asset-root directory must already exist. Unknown fields are
ignored; unsupported manifest versions are rejected.

Scene model and project-environment references remain relative to this asset
root. The manifest does not change scene documents or copy assets. Keep the
manifest, scenes, and required assets together when moving a project or pack.

## Standalone scene bundle convention

A portable bundle can contain `ForgeSim.project.json`, `scenes/`, `models/`,
`hdri/`, `screenshots/`, `ATTRIBUTIONS.md` and `README.md` at its root. Set
`assetRoot` to `"."`; scene references then use `models/model.glb` and
`hdri/environment.hdr`. Include external model buffers/textures if the format
uses them. A saved scene JSON references assets; it does not embed them.

Folder names are a convention rather than a loader requirement. Built-in samples
share the application's `assets/models`, `assets/environments` and `assets/previews`
folders to avoid duplicating common assets. Neither layout requires an absolute path.

## Resolver policy

1. An explicit root override wins and must name an existing directory.
2. Otherwise search the scene's containing directory and each ancestor for the
   nearest `ForgeSim.project.json`. Resolve its asset root against that manifest.
3. If no manifest exists, retain the caller's legacy root (normally the executable
   directory).

The scene must be an existing regular file. Callers should pass an absolute scene
path: a relative scene path has the usual filesystem meaning at the API boundary.
Once the scene is resolved, discovery does not use the working directory. An
invalid or unreadable nearest manifest fails visibly instead of trying a parent
manifest or legacy root. Results identify the chosen policy and manifest path.

## Opening and recovering scenes

Discovery selects an asset root; scene loading then validates model and
project-environment references. Bundled sample menus always use their bundled
root. One manifest beside the executable also covers bundled scenes opened
through the ordinary scene dialog.

The Samples browser requires only an absolute scene path; use **Browse scene...**
to select it. **Allow texture fallbacks** is checked by default for local sample
opens and applies only to that load. Ordinary scene opens retain the global
texture policy.

When editor loading finds missing model or project-environment files, a recovery
window lists their stored references, attempted root, and resolved paths. Use:

- **Locate model...** to select a GLB or glTF file and infer its root from the
  stored reference.
- **Choose asset folder...** to select the folder those references are relative to.
- **Retry** after restoring missing files.
- **Cancel** to keep the current scene.

Every reference is checked again before a replacement is adopted. Cancellation
and failed loading preserve the active scene and its edits. After a successful
recovery through **Open Scene...**, ForgeSim remembers the chosen root for that
scene in its local editor settings. If normal discovery finds missing assets on
a later open, ForgeSim checks the remembered root before showing the recovery
window. Choosing a new root and opening successfully updates the preference.
Scene documents and global overrides are unaffected.

An explicit project-root override takes precedence over remembered roots.
After finding the assets, **Open Scene...** can also offer a
[texture fallback](GltfTextureFallbacks.md) for unusable material UVs.
Invalid manifests and startup recovery UI remain separate work.

Locating a model does not rewrite scene references. For a reference such as
`Cathedral_01/cathedral.glb`, selecting `C:/Assets/Cathedral_01/cathedral.glb`
infers `C:/Assets`. A file in `Cathedral_01-test` cannot satisfy that unchanged
reference: restore the original folder name or update the authored reference.

## Creating a project or pack

Create the manifest manually for now; saving a scene does not create one. For
`assetRoot: "."`, a pack can contain `ForgeSim.project.json`,
`scenes/Example.scene.json`, and `models/Example.glb`. The scene stores
`models/Example.glb`, and discovery finds the manifest above `scenes`.

Save scenes inside the project tree. A scene saved in the default user-data
folder cannot discover a manifest in an unrelated asset folder. Such legacy
scenes can still use explicit root overrides or editor recovery.

## Verification before merging

Build and run the headless tests in Windows Debug and Release. Check these
editor workflows as well:

- Open both bundled samples and a scene from an extracted project pack.
- Move the complete pack and open it again without a root override.
- Launch from a different working directory with an absolute `--scene` path.
- Verify explicit CLI/Console overrides, then clear them with `project.root.auto`.
- Retry missing assets using both pickers; try an incorrect folder and cancel.
- Confirm cancellation preserves unsaved edits, selection, and undo history.
- Check the local-scene texture-fallback checkbox with strict and fallback loads.
- Move/resize the Samples window and reset the layout, including while it is closed.

## Direct model imports

An explicit model filename also discovers the nearest project manifest. Without
a manifest or override, its containing folder becomes the asset root. A root
that does not contain the model is rejected before image decoding or GPU upload.
The default bundled startup model retains the application root. Relative model
arguments retain the existing bundled `assets/models` lookup; use an absolute
path for external models. This change does not create a manifest or copy assets.

## Import models into the active scene

Use **File > Import Model...** to append a `.glb` or `.gltf` model without
replacing the active scene or discarding its edits. The new object is selected,
placed beside the existing objects along X, and the viewport frames the combined
scene. Move or scale it with the normal transform controls for closer comparison.
Each model retains its own materials, textures, hierarchy, and bounds. Repeated
imports of the same file create separate objects sharing the loaded resources.

The first import into a new, unsaved empty scene discovers its asset root
automatically from the project manifest or model folder. To start a comparison
from external files, choose **File > New Scene**, then **Import Model...**.

Place further comparison models under the active scene's asset root before importing.
For example, open `C:/ForgeSimAssets/Hidden_Alley/plain.glb`, then import
`C:/ForgeSimAssets/Hidden_Alley/normal.glb`. Keep any external `.gltf` buffers and
images in their authored relative locations. Import does not copy files or rewrite
material maps. Files outside the active asset root are rejected with the folder
location so scene references remain portable.

Save the scene to retain all model references and object transforms. Reopening it
through the editor or `--scene` restores the different models together. Canceling
the file picker or a failed import preserves the current scene. Import itself is
not an undo-history action; transform edits still support undo/redo.

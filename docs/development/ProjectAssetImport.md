# Project asset import

Issue #145 begins with a filesystem-only import API in `ForgeSim::Assets`.
The editor uses it for external model imports and confirmed cross-project
Save As. Direct session saves retain their asset-root guard.

`PlanModelImport` reads a glTF 2.0 or GLB document and returns its distinct
model, buffer, and image files plus their total byte size. Embedded data stays
embedded. Percent-encoded relative URIs are decoded for filesystem access;
the original document and dependency bytes are copied unchanged.

`CopyModelIntoProject` preflights the source before touching the destination.
It reuses models already within the chosen root. External models are copied
into a fresh `models/<model-stem>/` directory; collisions choose `_1`, `_2`,
and so on. It returns a project-relative model path. A failed copy removes
only the new model directory created by that operation. The parent `models`
directory may remain empty after a failure.

The first increment supports standard buffer/image dependencies beneath the
selected model's folder. Missing files, parent-directory references, absolute
or network URIs, out-of-folder symlink targets, extension-provided URIs, and
nonportable or conflicting filenames produce errors. JSON documents/chunks
are limited to 64 MiB. This preflight checks dependency collection, not mesh,
material, image-format, or renderer validity; the normal loader still performs
those checks. It does not verify that source files remain unchanged while
another process edits them.

## Editor workflow

1. Start a New Scene, then select **Choose Project Folder...** in Asset Browser before
   adding objects. Choose a writable folder outside the application directory.
   Existing project manifests are respected, including a manifest in a parent
   directory. A folder without a discovered manifest receives a version-1
   `ForgeSim.project.json` with `assetRoot` set to `.`. Existing manifests are
   never overwritten. The folder is checked with a temporary write probe.
2. Use **File > Import Model...**. A model already in the project is reused.
   For an external model, review the source, project, dependency count, and
   byte summary, then select **Copy and import** or **Cancel**.
3. Successful imports refresh Asset Browser and retain the existing import
   placement, selection and undo/redo behavior. Undo removes the instance and
   keeps the project files, allowing redo and reuse. A load failure removes only
   the newly copied asset directory and preserves the authored scene state.
4. Save the scene beneath the project folder. Reopen it after restarting and
   verify that it still loads with the original source directory unavailable.

Changing project folders is restricted to unsaved scenes without allocated
object identities or project-relative environment images. This protects assets
retained by undo history. Start a New Scene to choose another project; the command
is not a way to move an existing scene. Native model import no longer adopts an
external model's parent folder implicitly. Explicit CLI project-root overrides
continue to govern scene opening.

## Remaining work

External HDR and height-image copies now reject the application directory and
its subdirectories before creating destination folders. Existing images beneath
the active root can still be reused without copying. Custom project imports keep
the existing portable paths, collision handling and copy rollback. Successful
image imports request an Asset Browser refresh on its next frame, preserving
thumbnail textures referenced by the current frame's draw commands.

Review startup/sample root policy and complete the installed-build validation.

Cross-project Save As uses the confirmed transfer workflow below. Direct calls
to `EditorSession::SaveAs` retain the original root guard; only the editor's
completed staged transfer may replace the session with rewritten references.

## Scene transfer preflight

`PlanSceneAssetTransfer` collects unique file destinations for the active scene,
including model buffer/image dependencies, the project HDR, and external height
images even when displacement is disabled. Three instances of one model collect
one model/dependency set. Built-in cubes and bundled environment choices need no
project file copies. The result provides a source root, file list, distinct model
count and total bytes for the future copy confirmation.

Preflight is read-only. It rejects missing files, dependencies outside the source
root, malformed references, unsupported model dependencies, and ASCII case or
file/directory path conflicts. It does not copy, rewrite, save, change the active
root, or modify undo history. The direct Save As guard remains enabled. Assets retained only by undo history
are not part of this active-scene plan; the editor requires explicit consent
to clear undo/redo after a successful transfer.

## Staged scene copying

`StageSceneAssetTransfer` preflights and copies the active scene's asset set into
an exclusively created `imports/scene` directory beneath an existing destination
root. Existing folders select `scene-1`, `scene-2`, and so on. It preserves the
collected directory layout so glTF buffer/image URIs do not need editing.

The returned document prefixes model, project HDR and external height references
with the new directory. Built-in references and bundled environment choices stay
unchanged. Object IDs, transforms, material settings, visibility, lights and camera
remain in the document copy. The copied dependencies are checked again before
returning. Source files must remain stable during copying; size changes are
rejected, but same-size concurrent edits are not detected.

The move-only staging object owns its new directory. Destruction removes that
directory unless `Commit()` has been called, so a caller can attempt resource
loading and atomic scene saving before retaining the files. Cleanup never targets
existing destination assets; an empty parent `imports` folder may remain. Cleanup
uses best-effort filesystem removal if another process locks a staged file.

The editor connects staging to Save As. `CreateProjectManifest()` stages a new
version-1 manifest only after explicit consent, without overwriting an existing
manifest. Destruction also removes this newly created manifest on failure.
`Commit()` releases cleanup ownership after successful saving; it is never an
early editor action.

## Cross-project Save As

Save or Save As resolves the selected destination before writing. Existing
manifests define the destination root. A save outside the current project with
no discovered manifest proposes its containing folder as a new project, and
requires consent to create `ForgeSim.project.json`. No existing manifest changes.
Destinations inside the application directory are rejected for transfers.

The confirmation shows source/destination roots, scene filename, distinct model
count, file count and total bytes. It offers copying and saving, choosing another
location, or cancellation. When undo/redo history exists, the user must agree to
clear it after saving. Cancellation and failure preserve history; successful
transfer retains live object IDs, transforms, material/node overrides, selection,
camera and lighting while clearing old-project undo/redo references.

The editor stages asset files and a replacement session, then stages model and
environment GPU resources. A renderer commit hook performs the atomic scene save
only after resource preparation succeeds. Save failure leaves active bindings,
authored scene state and history intact, and destroys the staged asset/manifest
copies. After saving succeeds, session ownership, resource bindings and project
root switch to the destination. Asset Browser refreshes on its next frame.

Normal saves within one project preserve history. The Save and Continue path
uses the same transfer confirmation before completing New/Open/Close. Success
reports the full saved path; transfer failure reports that the active scene and
previous destination remain unchanged. Explicit CLI root overrides still govern
later scene opening; omit an old `--project-root` override when reopening a scene
from a different project.

Native dialogs, GPU resource staging and installed Windows builds require manual
validation. Headless tests cover file/manifest staging, writer/reader round trips,
collisions, rollback, and relocation without the original project files.

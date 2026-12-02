# Project asset import

Issue #145 begins with a filesystem-only import API in `ForgeSim::Assets`.
The editor now uses it for external model imports. The existing cross-project
Save As guard remains in place.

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

Apply writable-project selection consistently to HDR and height-image imports,
and review startup/sample root policy. The current change protects external
model import from writing into the bundled application directory.

Cross-project Save As additionally needs collection and reference rewriting
for all scene models, HDR and displacement images, renderer rebinding, and
an explicit undo-history policy. Do not remove the current save guard until
that complete transfer succeeds.

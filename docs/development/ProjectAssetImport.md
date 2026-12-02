# Project asset import

Issue #145 begins with a filesystem-only import API in `ForgeSim::Assets`.
It is not connected to an editor command yet. The existing cross-project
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

## Remaining editor integration

Establish an explicit writable project before importing external assets, with
user-visible source/destination and confirmation before copying. Keep installed
bundled samples unchanged. Load staged assets before committing the scene,
refresh Asset Browser after success, and preserve scene state on failure.
Undo should remove the scene instance, not delete project asset files.

Cross-project Save As additionally needs collection and reference rewriting
for all scene models, HDR and displacement images, renderer rebinding, and
an explicit undo-history policy. Do not remove the current save guard until
that complete transfer succeeds.

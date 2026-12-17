# Asset Browser

## Code ownership

`ForgeSim::EditorContracts` provides the read-only filesystem browser through
`<ForgeSim/Editor/AssetBrowser.hpp>`. It owns navigation, listings, search,
and filtering and uses only the C++ standard library. The filesystem browser
test links this target directly without ImGui or OpenGL. The same target exposes
the model drag type and encoder in `<ForgeSim/Editor/ModelAssetPayload.hpp>`.

`ForgeSim::Editor` implements `AssetBrowserPanel` and keeps icons and the
thumbnail cache private. It uses ImGui for presentation and PlatformGLFW
for file manager integration. A worker decodes images through Assets.
The editor thread uploads and releases RendererOpenGL textures. Sandbox
must destroy the panel before releasing the graphics context.

Sandbox supplies the active root and interaction state, routes keyboard
focus and project-folder requests, and can reveal or refresh assets.
It validates drops and owns placement, import, scene edits, and undo.

## Using the browser

Open **View > Asset Browser** to browse the active scene's resolved asset root.
The header shows that root; switching projects resets the browser location.

Select a folder in the left tree or double-click a folder in the file list.
Use **Up**, **Project**, or the breadcrumb buttons to navigate. Model files
(`.glb` and `.gltf`, case-insensitive) use cube icons. Folders use folder icons;
other files remain visible with document icons. Browsing does not modify files
or scene content.

The file area opens as a thumbnail grid. Use **List** / **Thumbnails** to switch
views. PNG, JPEG, BMP, TGA, and first-frame GIF images receive filtered previews,
with checkerboard backgrounds for transparency. Hover to see the full filename,
path, and any preview error. Unsupported files keep generic icons. Previews show
source image values without scene lighting, material factors, or tone mapping.

Only visible entries request previews. One worker decodes at a time; GPU uploads
and resource disposal stay on the editor thread. The cache holds at most 128
96-pixel thumbnails (roughly 6 MiB of RGBA textures including mipmaps). Preview
inputs are limited to 32 MiB encoded and 16 million source pixels; larger or
unreadable images keep placeholders. Refresh clears successful and failed preview
entries. Project switches discard stale worker results and release cached textures.
The decoder temporarily holds source pixels; the thumbnail cache is not a cap on
all decoder working memory.

Directory listings are cached, and large file lists use clipped rows. Click
**Refresh** after changing files outside ForgeSim. Refresh preserves the current
folder when it still exists, otherwise returns to the asset root. Unavailable
roots and directory read failures display an error and can be retried with Refresh.

Links and junctions are resolved before navigation. Targets outside the active
asset root, and broken links, cannot be opened. In-root aliases may be opened
from the file list; they are omitted from the folder tree to avoid recursive
link cycles. Tree expansion is limited to 32 levels; deeper folders remain
accessible through the file list.

Drag a **[Model]** entry into the Scene image to import an independent instance.
The authored model origin is placed where the cursor ray meets the ground plane
(y=0); authored scale and pivot are preserved. This does not snap the model's
lowest point onto the ground. Rays parallel to the ground, pointing away from it,
or intersecting more than 10,000 world units away use a fallback position three
world units ahead of the camera.

Imports preserve the current camera pose, clipping and movement speed, select
the new instance, and mark the scene modified. **Undo** removes the instance and
restores the previous selection; **Redo** restores its identity and placement.
Existing history and resources referenced by it remain available. Repeated drops
of the same model produce independently editable instances sharing immutable
source resources.

Drops are accepted only on the Scene image, while no scene operation or transform
edit is pending. Unsupported files, cancelled drags, unavailable sources and drags
from a different project are ignored. Model loading failures are reported through
the existing scene message/Console and leave authored scene content unchanged.
Imports load synchronously using the existing progress display.

**File > Import Model** remains available and now also supports undo/redo while
preserving the camera view. It retains its existing placement beside current
objects. This browser does not copy assets or modify files.

## Saving to another project

Model paths are relative to the active asset root. **Save As** writes the scene
file; it does not copy models, external glTF buffers/textures, or height images.
A scene with imported objects cannot be saved beneath a different project's
manifest while retaining its old references. The editor reports both roots before
writing anything. Save within the current project, or import/copy the assets into
the destination project first. An untouched empty scene can adopt the destination
project root. Full asset collection/project transfer is tracked separately (#145).

For an existing scene saved with a mismatched root, use **Choose asset folder**
in recovery to select the original root (the folder containing the stored model
reference). Then save a corrected copy within that project. Selecting the model's
immediate folder is insufficient when its stored reference includes parent folders.

## Search

Type in the search field to find file and folder names in the current folder and
its subfolders. ASCII letters match without case sensitivity; other UTF-8 text
matches exactly. Extensions such as `.glb` work too. Results show relative paths
to distinguish identical names in different folders and retain thumbnails, folder
navigation and model drag-and-drop. Clear restores the ordinary folder view.

Use Project to search the entire project, or navigate to a folder to narrow the
scope. The query stays active when navigating and clears when the project root
changes. Searches use cached folder snapshots; Refresh picks up filesystem changes.
The initial search scans folders synchronously and can take longer in large trees.
Directory aliases are not traversed, external links are excluded, and traversal
uses the folder tree's 32-level depth limit. A warning reports unreadable folders
or the depth limit; results may then be incomplete.

## Show in Explorer

On Windows, right-click a file or folder in the main asset panel and choose
**Show in Explorer**. Explorer opens its containing folder and selects the item.
This works in list, thumbnail and search views. It reveals the asset without
opening the file in its associated application. Missing assets or shell failures
are reported in the Asset Browser; Refresh updates stale folder snapshots.

## File-type filter

The funnel icon beside search opens a menu offering All files, Models (.glb/.gltf), GLB, glTF,
Textures, HDR (.hdr), and Scenes (.scene.json). Extensions match without case
sensitivity. With no search text it filters the current folder; entering text
combines the filter with recursive name search. Folders remain visible when their
names match the search, allowing navigation through the filtered view.

Textures includes raster images and HDR/EXR/DDS/KTX files; listing a format does
not imply thumbnail decoding or importing support. Clear removes search text but
keeps the type filter. Choose All files to reset the filter. Both controls reset
when the project root changes, and Refresh updates cached results. The funnel
button is highlighted while a type filter is active, and its tooltip names the
selected type.

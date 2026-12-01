# Asset Browser

Open **View > Asset Browser** to browse the active scene's resolved asset root.
The header shows that root; switching projects resets the browser location.

Select a folder in the left tree or double-click a folder in the file list.
Use **Up**, **Project**, or the breadcrumb buttons to navigate. Model files
(`.glb` and `.gltf`, case-insensitive) are labeled **[Model]**; other files remain
visible with **[File]** labels. Browsing does not modify files or scene content.

Directory listings are cached, and large file lists use clipped rows. Click
**Refresh** after changing files outside ForgeSim. Refresh preserves the current
folder when it still exists, otherwise returns to the asset root. Unavailable
roots and directory read failures display an error and can be retried with Refresh.

Links and junctions are resolved before navigation. Targets outside the active
asset root, and broken links, cannot be opened. In-root aliases may be opened
from the file list; they are omitted from the folder tree to avoid recursive
link cycles. Tree expansion is limited to 32 levels; deeper folders remain
accessible through the file list.

This first increment provides browsing only. Continue using **File > Import
Model** to import assets. Drag-and-drop model importing, cursor placement, and
undoable import creation are the next increments of #125.

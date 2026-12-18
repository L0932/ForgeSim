# ForgeSimPlayer

ForgeSimPlayer opens a ForgeSim scene in a standalone window without the
editor panels. It starts at the saved camera viewpoint when one exists.

## Open a scene from the command line

From the repository root in Git Bash, run the Windows Debug build.

```bash
./out/build/x64-Debug/apps/Player/ForgeSimPlayer.exe apps/Sandbox/assets/scenes/DirectionalShadowTest.forgesim.json
```

Pass a scene file, not the glTF model it references. Quote paths containing
spaces. A relative scene path starts at the shell's working directory.
For the example above, the nearest `ForgeSim.project.json` is in
`apps/Sandbox`. Its `assetRoot` is `.`, so the model reference
`assets/models/ShadowTestCube.gltf` resolves to
`apps/Sandbox/assets/models/ShadowTestCube.gltf`. Without a manifest the
player uses the scene file's directory as the asset root.

## Navigate

| Input | Action |
| --- | --- |
| W / S | Move forward / backward |
| A / D | Strafe left / right |
| Hold the right mouse button and move the mouse | Look around. Release to free the cursor. |
| Scroll up / down | Increase / decrease movement speed |
| Hold left Ctrl while moving | Move at one tenth of the current speed |
| Close the window | Exit the player |

## Smoke-test one frame

Append `--one-frame` after the scene path. This still requires an OpenGL
context. The player keeps the window hidden, renders one frame, swaps
buffers, checks for OpenGL errors, and exits.

```bash
./out/build/x64-Debug/apps/Player/ForgeSimPlayer.exe apps/Sandbox/assets/scenes/DirectionalShadowTest.forgesim.json --one-frame
echo $?
```

Expect `0` on success. A nonzero result indicates a launch, argument, or
rendering failure. Use the visible launch to check materials, lighting,
and framing.

## Double-click a packaged scene

Put `ForgeSimPlayer.json` beside `ForgeSimPlayer.exe` and double-click the
executable. With no scene argument, Player reads this file from the
executable's directory. A scene argument bypasses the package configuration
and uses the project discovery rules above.

### Assemble the shadow demo by hand

Copy the executable from the Windows Release build's `apps/Player` folder.
Copy its entire `assets/shaders` directory and the studio HDR file shown
below. Copy the scene and model from `apps/Sandbox/assets` in the repository.
This model embeds its geometry. For other scenes, include all referenced
textures, buffers, and environments as well.

```text
ShadowDemo/
  ForgeSimPlayer.exe
  ForgeSimPlayer.json
  scenes/DirectionalShadowTest.forgesim.json
  assets/
    models/ShadowTestCube.gltf
    shaders/
    environments/studio_small_01_4k.hdr
```

Save this UTF-8 JSON as `ShadowDemo/ForgeSimPlayer.json`.

```json
{
  "version": 1,
  "startupScene": "scenes/DirectionalShadowTest.forgesim.json",
  "assetRoot": "."
}
```

Both paths start at the folder containing the executable, regardless of the
working directory. The scene references `assets/models/ShadowTestCube.gltf`,
so `assetRoot` is `.` (the package folder). Setting it to `assets` would
look for `assets/assets/models/ShadowTestCube.gltf`. No project manifest
is needed. Use forward slashes and relative paths. Absolute paths, parent
traversal, and links resolving outside the package are rejected for these
fields.

Move or rename the entire folder with its contents intact. For example,
after renaming it to `Moved Demo`, run these commands from its parent in
Git Bash to check startup without opening a visible window.

```bash
"./Moved Demo/ForgeSimPlayer.exe" --one-frame
echo $?
```

If double-clicking closes the window immediately, run the same command from
a terminal to see the error. Check the configuration filename and version,
then the reported field or missing asset path. The package needs a working
OpenGL context even for the hidden check.

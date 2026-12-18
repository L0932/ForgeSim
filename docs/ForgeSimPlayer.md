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

## Double-click launch (planned for #188)

The current build requires a scene argument. Launching it without one
prints usage and exits with code `2`. [Issue #188](https://github.com/L0932/ForgeSim/issues/188)
describes a package that opens its configured scene when you double-click
`ForgeSimPlayer.exe`. The configuration filename and format are still
unspecified. This example illustrates the intended folder structure.

```text
ShadowDemo/
  ForgeSimPlayer.exe
  <package configuration>
  scenes/DirectionalShadowTest.forgesim.json
  assets/
    models/ShadowTestCube.gltf
    shaders/
    environments/
```

The intended startup scene is `scenes/DirectionalShadowTest.forgesim.json`
and the asset root is `.`, both relative to the folder containing the
executable. The scene already includes `assets/` in its model reference.
Keep the shaders, bundled environments, and any model dependencies in
their relative locations. Moving or renaming the whole folder should
then preserve both paths regardless of the launch working directory.

# ForgeSim Architecture

## Purpose and Status

This document describes ForgeSim's implemented architecture, important dependency boundaries, and provisional direction for upcoming runtime, networking, VR, multi-user, and simulation capabilities.

`Roadmap.md` describes capability goals and delivery order. GitHub issues describe individual changes and acceptance criteria.

ForgeSim uses an incremental approach:

- Implement concrete behavior first.
- Encapsulate responsibilities and dependencies as they become clear.
- Extract reusable behavior when a real consumer or testing boundary justifies it.
- Revisit decisions when implementation provides better evidence.
- Avoid creating frameworks, targets, or interfaces solely for hypothetical future use.
- Keep implemented architecture distinguishable from planned architecture.

Future subsystem names and boundaries in this document are provisional unless explicitly identified as implemented. This document does not require creating every described target or abstraction in advance.

---

## Product Direction

ForgeSim is a systems-oriented real-time engine and editor intended to support:

- Mechanically interactive games
- Professional simulation
- Equipment-operation training
- Engineering visualization
- Desktop and immersive applications
- Networked multi-user environments
- Scenario-driven assessment
- Reusable simulation systems

Near-term applications such as networked chess and small multi-user VR environments are intended to validate ForgeSim's runtime, application, networking, voice, and XR foundations.

They do not replace the longer-term emphasis on mechanical systems, functional networks, equipment behavior, training scenarios, deterministic simulation, and inspectable runtime state.

ForgeSim is not intended to reproduce the full feature breadth of a general-purpose commercial engine. New capabilities should support its systems-oriented simulation direction or provide a bounded application that validates reusable engine infrastructure.

---

## Current Application Structure

ForgeSim currently runs through the Sandbox executable, which combines scene rendering, development diagnostics, and an evolving editor workspace.

The Sandbox is the composition layer for implemented systems. It also contains scene and authoring behavior that may become reusable engine functionality as requirements develop.

A separate editor executable, standalone player executable, general runtime coordinator, reusable world/component system, networking system, voice system, and OpenXR integration have not yet been established.

### Main Responsibilities

| Area | Responsibility |
|---|---|
| `main()` | Command-line configuration, application construction, and top-level error handling |
| `SandboxApplication` | Application lifecycle and coordination of input, scene operations, rendering, and editor components |
| Platform | ForgeSim-owned window and input contracts and data |
| PlatformGLFW | GLFW window, OpenGL context, event collection, and native file-dialog implementation |
| Core | Logging, assertions, timing, fixed-step scheduling, and narrow foundational utilities |
| Assets | CPU-side model, image, and material data and asset-loading behavior |
| Renderer | Graphics-facing data, cameras, bounds, picking, and debug geometry |
| RendererOpenGL | OpenGL resources, shaders, textures, render targets, and rendering helpers |
| Sandbox scene and document code | Current object/light representation, serialization, validation, and scene reconstruction |
| EditorContracts | Standard-library Asset Browser filesystem logic and model drag payloads |
| Editor | Asset Browser presentation, workspace docking and reset, themes, font loading, and toolbar visibility |
| Sandbox editor components | Panel orchestration, Console, toolbar contents, presentation mode, selection, transform editing, file operations, and editing history |

Sandbox owns the window, ImGui context, renderer, and scene. After creating the
context it passes the settings directory and bundled Karla font path to
`ForgeSim::Editor::EditorWorkspace::Initialize`. The workspace stays alive
through context shutdown because ImGui retains its settings filename.
`Draw` receives the toolbar callback and presentation flag and returns whether
the default layout was applied. Sandbox then restores panel visibility.

The workspace keeps docking and theme helpers private. It uses ImGui for
`imgui.ini`, nlohmann JSON for `editor-theme.json` and `editor-view.json`,
and Core for logging. Editor has no dependency on Sandbox.

The CMake targets and their declared dependencies are authoritative. This table summarizes current responsibilities rather than prescribing additional targets.

---

## Application Separation

ForgeSim has two application targets and shared engine capabilities.

| Area | Intended responsibility |
|---|---|
| Shared engine capabilities | Assets, authored scene conversion, runtime world state, rendering, input abstractions, timing, simulation, and reusable application services |
| Editor application | Scene authoring, inspection, validation, project configuration, previews, and packaging controls |
| Player application | Running a packaged ForgeSim application without editor-only UI or authoring dependencies |

`ForgeSimPlayer` opens a scene supplied on the command line. It owns the GLFW
window and event loop and destroys `ScenePlayback` before the OpenGL context.
`ForgeSim::SceneRuntime` compiles the non-UI scene, camera, document and
rendering sources shared with Sandbox. Those implementations still live in
`apps/Sandbox`, a private include directory of the library. Player only sees
the playback and package interfaces and draws to the default framebuffer.
Without a scene argument, Player resolves the startup scene and asset root
from [ForgeSimPlayer.json](ForgeSimPlayer.md) beside the executable.
Explicit scenes retain project manifest discovery. Sandbox uses the scene
transfer planner to stage a Windows player folder, checks it through the
package loader, and publishes it by renaming the staging directory.

The editor and player may share application-bootstrap and rendering code. They must not share editor-only widgets, editing history, docking state, or Dear ImGui authoring logic through the runtime dependency graph.

A packaged application should be produced from authored project data and explicitly selected runtime capabilities. It should not be implemented by hiding the editor UI while retaining editor dependencies.

---

## Dependency Principles

### Graphics and Asset Data

CPU-side asset parsing and validation must remain independent of OpenGL.

OpenGL-specific resources and operations belong in the OpenGL renderer implementation or platform context setup. Scene serialization must not store live GPU resources.

Rendering abstractions should express current requirements. A general graphics-backend abstraction remains deferred until a concrete second backend or platform requirement justifies it.

OpenXR support does not by itself require a second graphics backend. Initial OpenXR work may continue to use the existing OpenGL renderer while adapting presentation for stereoscopic rendering.

### UI and Reusable Behavior

Dear ImGui belongs to editor and diagnostic presentation.

Asset loading, validation, scene serialization, transform calculations, runtime world construction, game rules, network state, and other behavior that does not inherently require UI should remain callable and testable without Dear ImGui.

The Sandbox may compose these systems and adapt their results into UI. A panel should not contain the only implementation of a reusable validation, scene, packaging, runtime, or network operation.

### Runtime and Editor Separation

Runtime behavior must not depend on:

- Dear ImGui
- ImGuizmo
- Editor docking or panel state
- Editor selection
- Editing history
- Asset-browser widgets
- Native editor file dialogs
- Other authoring-only facilities

The editor may depend on runtime-facing data and operations. Runtime modules must not depend back on the editor.

Editor commands provide reversible authoring behavior. Runtime actions represent gameplay, interaction, simulation, or network requests. These are separate concepts even when they ultimately modify similar data.

### Platform Isolation

GLFW and native operating-system details remain behind platform implementation boundaries.

Higher-level interfaces should use ForgeSim-owned data instead of exposing GLFW callback types, key constants, callback signatures, or native dialog implementation details.

OpenXR runtime calls, tracked-device details, and platform-specific audio or networking implementations should likewise remain behind appropriate implementation boundaries when introduced.

### Optional Capabilities

Networking, voice communication, XR, mechanical simulation, and specialized training systems should be optional application capabilities.

A project that does not use voice communication should not need to initialize voice services. A desktop application should not require an installed XR runtime. An offline application should not require network initialization.

Optional capabilities must not introduce reverse dependencies into lower-level engine modules.

### Explicit Dependencies

Required services and state should be passed through construction, function arguments, or scoped contexts.

Avoid global mutable service locators and shared ownership introduced merely to bypass lifecycle decisions.

When a subsystem requires access to clocks, transports, audio devices, graphics contexts, or persistent storage, that dependency should be visible and replaceable where testing benefits from it.

---

## Ownership and Lifetime

The executable constructs the application. Application and subsystem owners manage their resources through RAII.

### Window and Graphics Context

`GlfwWindow` owns the native window and OpenGL context.

OpenGL resources must be destroyed before their context is destroyed. When the window and graphics resources are members of the same owner, member declaration order must preserve this destruction order.

Construction must either produce a usable resource or release partially acquired resources before reporting failure.

### Graphics Resources

OpenGL wrapper types manage the lifetime of their underlying GPU objects.

The Sandbox renderer and rendering helpers own the resource instances they use. Resource ownership must remain explicit when resources are replaced, render targets resize, scene loading fails, or an application shuts down.

Future stereoscopic render targets and XR swapchain resources must obey the same explicit context and session-lifetime requirements.

### Scene and Editor State

Scene objects and lights belong to the current scene.

Selection, panels, and editing history refer to scene targets through identifiers or other validated references. Displaying an object does not give a widget ownership of it.

Replacing scene contents must account for selection, pending edits, history, renderer resources, runtime objects, and references held by the application.

### Runtime Sessions

A future runtime application session should own the active runtime world and the services needed to execute it.

Depending on application configuration, these services may include:

- Input
- Rendering
- Audio
- Networking
- Voice communication
- XR presentation
- Simulation systems
- Application-specific rules

The session owner must define initialization and shutdown order. Long-lived services must not retain references to world objects after the world has been replaced or destroyed.

### External Sessions and Devices

Networking transports, voice sessions, audio devices, and XR sessions have failure modes and lifetimes independent of scene objects.

Their owners must handle:

- Partial initialization
- Connection or device loss
- User-requested shutdown
- Application shutdown
- Resource recreation
- Temporary unavailability

A lost connection, audio device, or XR session should produce a controlled application state rather than invalidating unrelated engine ownership.

---

## Application Loop and Time

`SandboxApplication` currently coordinates the interactive loop.

The application distinguishes:

- **Real frame time:** monotonic elapsed time measured using `std::chrono::steady_clock`.
- **Fixed update time:** discrete intervals produced by `FixedStepScheduler`.
- **Presentation updates:** frame-driven input handling, camera movement, editor work, and rendering as currently required.

The scheduler bounds catch-up work and reports dropped simulation time. It exposes interpolation alpha for future presentation use.

The scheduler's presence does not imply that physics or a complete simulation runtime already exists.

### Loop Constraints

- Process window events and close requests reliably.
- Handle non-drawable framebuffers without busy looping.
- Pass required timing information explicitly.
- Keep simulation updates independent of rendering frame rate.
- Keep editor activity from implicitly advancing simulation.
- Preserve valid context lifetime during rendering and shutdown.
- Keep blocking file, network, or voice operations out of the fixed-update path.
- Define which state may change during fixed updates and which changes occur at frame boundaries.

Pause, single-step, time scaling, and rendering interpolation will be added when concrete simulation consumers require them.

Detailed frame ordering should be documented alongside the implementation when it affects correctness.

### Future Runtime Ordering

A future runtime loop may conceptually perform the following work:

1. Collect platform and input events.
2. Receive or queue external network information.
3. Convert input and external data into validated runtime requests.
4. Execute zero or more fixed simulation updates.
5. Produce presentation state.
6. Render and present once per outer frame.
7. Send permitted network state or commands.
8. Update non-simulation services such as voice communication.

This is a provisional ordering model rather than an implemented contract. Networking requirements may require incoming messages to be staged and applied only at defined simulation boundaries.

Voice packet processing must remain separate from deterministic fixed-step simulation.

---

## Asset and Rendering Flow

The current asset pipeline loads externally authored glTF content into CPU-side scene, mesh, material, and image data.

OpenGL resources are then created from that data for rendering.

```mermaid
flowchart TD
    A["glTF files and referenced images"] --> B["CPU asset loading and validation"]
    B --> C["Meshes, materials, images, and node transforms"]
    C --> D["OpenGL resources and render submissions"]
    D --> E["HDR scene rendering"]
    E --> F["Tone mapping to a color target"]
    F --> G["Editor viewport or runtime presentation"]
```

### Asset Responsibilities

The asset layer handles supported source data, useful loading errors, and fallbacks for missing optional information.

Material data describes authored properties and texture references independently of OpenGL object names.

Source files and runtime resources are different representations. Loading a GLB does not establish a general asset database or persistent asset-handle system.

### Rendering Responsibilities

The renderer currently supports the glTF metallic-roughness workflow, direct lighting, image-based lighting, HDR rendering, shadows, and tone mapping.

Rendering calculations use linear values. Color textures and display output require appropriate color-space handling; data textures must not receive color-texture conversion.

Scene rendering currently produces a texture displayed by the editor viewport. A standalone player may present the renderer's output directly to its application window or an XR runtime.

Editor UI remains outside scene tone mapping and scene post-processing.

### Rendering Passes

As additional effects are implemented, each pass must define:

- Its inputs and outputs
- Resource ownership
- Execution order
- Resize behavior
- Required graphics state
- State restored or established for subsequent passes
- Whether it runs once per frame, once per view, or once per light
- Whether it is supported for desktop, XR, or both

A render graph is not required to make these contracts explicit.

### XR Rendering

Initial XR rendering should reuse the existing scene renderer wherever practical.

XR-specific presentation must account for:

- Two eye views
- Per-eye projection data
- Tracked head pose
- XR swapchain images
- Session and frame timing
- Graphics-resource compatibility
- Mirror-window presentation
- Performance at XR refresh rates

Scene and material behavior should not contain OpenXR-specific logic. The XR layer supplies view and presentation information; it does not own the scene's simulation rules.

Advanced techniques such as multiview rendering, foveated rendering, or vendor-specific extensions should be introduced only after measurement demonstrates a need.

---

## Scene Data and Persistence

The current scene model represents Sandbox objects and lights. It is not yet a general reusable entity/component world.

Scene documents provide a versioned authored representation that can be validated, serialized, loaded, and converted into the current scene.

### Data Categories

| Category | Examples |
|---|---|
| Authored scene data | Object transforms, model references, light properties |
| Runtime application data | Components, gameplay configuration, interaction settings, application rules |
| Transient runtime data | GPU resources, active connections, interaction state, temporary rendering data |
| Replicated state | Network identities, shared object state, current game or session state |
| Editor session state | Selection, pending edits, command history |
| Editor preferences | Dock layout, theme, navigation preferences |
| Package configuration | Entry scene, included assets, optional capabilities, runtime settings |

These categories may have different storage, ownership, replication, and lifetime requirements.

A scene document references assets; it does not automatically embed or copy their texture and geometry files.

Current model references follow the project's validated path rules. Stable asset identifiers and relocation support can be introduced when project and packaging requirements justify them.

### Persistence Constraints

- Validate documents before applying their contents.
- Report missing files and invalid properties clearly.
- Preserve the current usable scene when a replacement operation fails.
- Reconstruct live resources from authored data.
- Test serialization and conversion independently of the UI.
- Define compatibility behavior when document schemas change.
- Do not serialize process-local pointers, GPU handles, network handles, or editor widgets.
- Keep editor-only data out of packaged runtime scenes unless explicitly required.
- Treat data received from files or network peers as untrusted input.

Camera and rendering-setting persistence should extend the existing document model deliberately. Ordinary navigation should not continuously dirty an authored scene.

---

## Runtime World and Components

ForgeSim does not yet have a general runtime world or component model.

The first implementation should be driven by the standalone player and networked chess requirements rather than by an attempt to design a universal entity-component system in advance.

A future runtime world should provide:

- Stable identity for runtime objects
- Explicit object creation and destruction
- Transform and hierarchy behavior
- Runtime components or capabilities
- Queries required by application and simulation systems
- Conversion from validated authored scene data
- Clear ownership of mutable state
- Testability without editor UI
- A defined boundary for replicated state

The initial component model does not need archetype storage, code generation, reflection, multithreaded scheduling, or data-oriented optimization unless measured requirements justify them.

### Authored and Runtime Representations

Authored scene objects and runtime objects are related but not necessarily identical.

The expected flow is:

```mermaid
flowchart TD
    A["Authored project and scene data"] --> B["Validation"]
    B --> C["Runtime-world construction"]
    C --> D["Runtime systems and application rules"]
    D --> E["Rendering and presentation"]
```

Editor objects may contain authoring metadata that is not needed at runtime. Runtime objects may contain transient state that should not be written back to the source scene.

The conversion boundary should make that distinction explicit.

### Stable Identity

Identifiers used for serialization, editor references, network replication, or saved state must not depend on memory addresses or container positions.

Not every object necessarily requires a globally persistent identifier. The required identity scope should be selected according to the concrete consumer:

- Editor session
- Scene document
- Packaged application
- Network session
- Saved runtime state

---

## Editor Components and Editing

The Sandbox editor is divided into focused components for workspace layout, viewport display, hierarchy, inspection, scene files, selection, and transform editing.

`SandboxApplication` coordinates these components. It should not accumulate widget implementation details or duplicated target-specific editing behavior.

### Transform Editing

Transform editing adapts supported objects and light types into a shared manipulation workflow.

ImGuizmo integration belongs behind the viewport gizmo boundary. Scene editing code handles target conversion, supported operations, application of changes, and history.

An interaction may span multiple frames. History should retain the original state and final applied state as one logical edit.

### History Scope

Current transform history supports object and light gizmo edits.

This does not imply that all Inspector changes, scene operations, creation, deletion, or hierarchy changes are undoable.

Broader authoring history will be introduced alongside those operations. Reversible editor commands must remain distinct from gameplay, networking, interaction, or mechanical-domain operations.

### Viewport Integration

The Scene viewport connects several coordinate spaces:

- Desktop and window coordinates
- ImGui viewport bounds
- Render-target pixel dimensions
- Camera projection and picking coordinates
- World-space units
- Future XR tracking and reference spaces

Rendering, picking, gizmos, camera navigation, and model-dimension diagnostics must agree on the active viewport bounds, units, and scaling.

Input capture must also respect text entry, active widgets, navigation, and ongoing manipulation.

### Play and Runtime Preview

A future editor runtime-preview mode must define whether it:

- Creates a separate runtime world
- Uses a copy of the authored scene
- Runs inside the editor process
- Launches the standalone player
- Preserves or discards runtime changes

Editor authoring state must not be accidentally mutated by transient runtime behavior. The first standalone player does not require a full in-editor play mode.

---

## Project Packaging and Deployment

Packaging converts a ForgeSim project into a runnable application distribution.

A package may contain:

- A standalone player executable
- Application configuration
- An entry scene
- Referenced runtime assets
- Required shaders and engine assets
- Required third-party runtime libraries
- License and attribution notices
- Optional networking, voice, or XR configuration

Packaging must not silently depend on:

- Source-tree-relative paths
- Build-directory-only files
- User-specific absolute paths
- Editor configuration
- Undocumented generated content
- Tools installed only on the developer's machine

### Packaging Boundaries

The packaging process should:

1. Validate the project.
2. Resolve the entry scene.
3. Discover required runtime assets.
4. Reject or report references outside permitted project roots.
5. Copy or transform required files into a staging directory.
6. Include required runtime binaries and notices.
7. Produce a reproducible package layout.
8. Validate the resulting package from outside the source checkout.

The first packaging implementation may copy assets without cooking or compression. Content cooking, archives, patching, encryption, and downloadable content remain future concerns.

### Runtime Configuration

The packaged player should receive configuration from project or package data rather than editor globals.

Runtime configuration may eventually include:

- Application name and version
- Entry scene
- Window and display settings
- Input bindings
- Enabled capabilities
- Network mode
- Server address or discovery behavior
- Voice settings
- XR support policy

Secrets, private server credentials, and user authentication tokens must not be embedded in project files or public packages.

---

## Input and Actions

Current input collection is associated with GLFW and Sandbox behavior.

Desktop, gamepad, and XR devices should eventually feed ForgeSim-owned action state rather than application rules depending directly on device-specific key or controller constants.

An action-based boundary should distinguish:

- Device input
- Logical actions
- Runtime commands
- Domain behavior

For example, a keyboard key, gamepad button, or XR controller action may all request the same logical interaction without the interaction system depending on the originating device.

Input bindings, rebinding UI, text input, and accessibility options should be added according to concrete application requirements.

---

## Networking Architecture

Networking has not yet been implemented.

The first networking implementation should be bounded by the networked chess application. Chess provides a useful validation case because its rules and state transitions can be tested without rendering, GLFW, or live network connections.

### Authority Model

The initial networking model should use authoritative shared state.

For networked chess:

- The host or server owns the authoritative game state.
- Clients submit requests such as proposed moves.
- The authority validates requests against game and session rules.
- Accepted state changes are distributed to participants.
- Clients do not directly overwrite authoritative board state.

The same general approach can later support shared simulation environments in which an authoritative host or server owns equipment and scenario state.

This does not require a permanent dedicated-server product in the first implementation. A listen-server or host-authoritative session may be sufficient for early validation, provided authority is explicit.

### Layer Separation

Networking should separate at least these concepts:

| Layer | Responsibility |
|---|---|
| Transport | Connections, packets, channels, reliability, and delivery |
| Session | Joining, leaving, participant identity, roles, and session lifecycle |
| Replication | Snapshots, state changes, commands, and object identity |
| Application rules | Chess moves, shared interactions, equipment operations, and scenario rules |
| Presentation | Remote avatars, UI, animation, sounds, and notifications |

Application and simulation rules must remain testable without a live transport. A test transport or supplied message sequence should be able to exercise session and replication behavior.

### Network Data

Network messages must use explicit serializable data. They must not expose:

- Raw pointers
- C++ object layouts
- GPU resources
- Editor objects
- Platform handles
- Unbounded containers or strings without validation

Protocols should define message versions and reject malformed or unsupported input clearly.

### Session Lifecycle

A network session should account for:

- Hosting
- Joining
- Participant identification
- Connection acceptance or rejection
- Initial state transfer
- Late joining
- Disconnection
- Host shutdown
- Reconnection policy
- Session termination

Late joiners should receive a coherent authoritative snapshot rather than relying on the complete historical message stream.

### Scope of Initial Networking

The first implementation does not require:

- Large public matchmaking
- Persistent user accounts
- Competitive anti-cheat
- Massive player counts
- Client-side prediction
- Rollback networking
- Seamless host migration
- Cross-region infrastructure
- Public server hosting

These capabilities should not influence the initial API unless a concrete requirement emerges.

---

## Chess Application Boundaries

The networked chess application is a validation product, not a requirement to build a full-strength chess engine.

Chess functionality should be divided into:

| Area | Responsibility |
|---|---|
| Board state | Piece locations, active side, and game status |
| Rules | Legal movement, captures, turns, check, and game termination |
| Commands | Proposed player moves and session actions |
| Networking | Authority, validation requests, and replicated state |
| Presentation | 3D pieces, board animation, camera, sound, and UI |
| Packaging | Producing a standalone playable application |

Chess rules must not depend on:

- OpenGL
- Dear ImGui
- GLFW
- Network sockets
- Voice communication
- Scene-editor state

A deterministic test should be able to supply moves and inspect the resulting board state.

Computer opponents, advanced evaluation, openings, ranking, public matchmaking, and tournament features are outside the initial application scope.

---

## OpenXR and VR Architecture

OpenXR has not yet been integrated.

OpenXR should be the primary abstraction for XR runtime support. SteamVR may be used as an OpenXR runtime, but ForgeSim application logic should not depend directly on SteamVR-specific APIs unless a concrete unsupported capability requires an isolated extension.

### XR Boundary

The XR integration should own or provide:

- Instance and system discovery
- Session lifecycle
- Reference spaces
- Frame timing
- View and projection data
- Swapchains
- Tracked head and controller poses
- Action bindings
- Haptic requests
- Runtime availability and error reporting

The runtime world and application rules should consume ForgeSim-owned poses, actions, and interaction requests rather than raw OpenXR handles.

### Early XR Scope

The first XR milestone should focus on:

- Detecting an available OpenXR runtime
- Creating and shutting down a session
- Rendering stereoscopic views
- Tracking the headset
- Tracking basic controllers
- Mapping a small set of actions
- Supporting desktop operation when XR is unavailable
- Maintaining acceptable frame timing

The first XR milestone does not require:

- Articulated hand tracking
- Full-body avatars
- Advanced locomotion
- Passthrough
- Eye tracking
- Foveated rendering
- Platform-specific social services
- Vendor-specific SDK integration

Those features can be added after the core XR lifecycle and runtime boundaries are proven.

### Coordinate Systems and Scale

ForgeSim must define and document its world-space unit convention before using authored scenes for VR or physical simulation.

XR tracking-space conversion must explicitly handle:

- Position units
- Axis orientation
- Handedness
- Reference-space origin
- Seated or standing modes
- Re-centering
- Authored model scale

Automatic model-scale diagnostics may assist the user, but import heuristics must not silently reinterpret authored geometry without a visible policy.

---

## Multi-User Simulation

Multi-user support should build on the same session, authority, identity, and replication foundations established by networked chess.

The goal is not limited to a social environment. The architecture should support both informal shared spaces and professional simulation sessions in which multiple operators work with the same environment, equipment, or procedure.

### Participant Roles

Sessions may eventually define roles such as:

- Host
- Instructor
- Operator
- Participant
- Observer

Roles represent domain permissions and session responsibilities. They should not be inferred solely from which UI a participant is using.

Possible role-controlled operations include:

- Starting or stopping a scenario
- Resetting shared state
- Injecting faults
- Operating assigned equipment
- Observing without modifying state
- Muting or removing participants
- Reviewing session results

The first implementation may use a smaller role set. The model should remain explicit enough to grow without treating every connected participant as an equal authority.

### Shared State

Shared simulation state may include:

- Participant presence
- Participant transforms
- Object transforms
- Equipment states
- Interaction ownership
- Scenario progress
- Fault conditions
- Instructor actions
- Session timing

Not every visual property needs replication. Derived presentation state should be reconstructed locally where practical.

The authority must resolve conflicting operations and reject requests that violate ownership, permissions, or simulation rules.

### Presence and Avatars

Initial participant presence may use simple representations.

A remote participant does not initially require:

- A photorealistic avatar
- Full-body inverse kinematics
- Facial animation
- Finger articulation
- Persistent cosmetic customization

Presence identity, head/controller poses, display name, speaking state, and session role may be sufficient for the first multi-user XR demonstration.

---

## Voice Communication

Voice communication has not yet been implemented.

Voice is a real-time communication service, not part of deterministic simulation state.

### Voice Boundaries

A voice system may be responsible for:

- Audio capture
- Encoding and decoding
- Transport or service integration
- Participant voice identity
- Playback
- Input and output device selection
- Mute state
- Volume control
- Speaking indicators
- Positional audio information

The fixed-step simulation must not wait for voice capture, encoding, packet delivery, or playback.

### Voice and Networking

Voice may share participant identity and session membership with the networking system while using a separate media transport or third-party service.

The gameplay transport should not automatically be assumed suitable for continuous voice media.

The exact voice technology remains undecided. A managed voice service, WebRTC-based solution, or another library may be evaluated when implementation begins.

The selection should consider:

- Windows support
- Native C++ integration
- Licensing
- Hosting cost
- NAT traversal
- Echo cancellation
- Noise suppression
- Positional audio
- Privacy
- Maintenance burden

### Privacy and Recording

Voice recording should not be enabled by default.

If recording, transcription, moderation, or session review is later introduced, the application must provide clear user-visible behavior and appropriate consent controls.

Voice content should not become part of deterministic replay data. A replay may record speaking activity or references to separately managed media if required, but simulation and voice retention remain separate concerns.

---

## Security and Trust Boundaries

Packaged applications, project files, imported assets, and network messages may originate outside the trusted development environment.

ForgeSim should therefore:

- Validate document and message versions.
- Validate lengths, counts, identifiers, paths, and numeric ranges.
- Reject paths that escape permitted project or package roots.
- Avoid using network-provided values as direct filesystem paths.
- Bound memory allocation driven by external data.
- Avoid deserializing directly into executable behavior.
- Report rejected operations without terminating unrelated systems where possible.
- Keep secrets and private credentials out of repositories and application packages.

Initial private-session networking is not a claim of production-grade internet security. Public deployment, authentication, encryption, moderation, and denial-of-service resistance require separate review before ForgeSim applications are exposed broadly.

---

## Errors and Diagnostics

Expected failures should produce useful errors or operation results.

Examples include:

- Missing or invalid assets
- Invalid scene documents
- Unsupported material or model data
- Rejected light properties
- Unavailable platform functionality
- Packaging validation failures
- Missing runtime assets
- Unavailable OpenXR runtimes
- XR session loss
- Network rejection or disconnection
- Invalid replicated data
- Unavailable audio devices
- Voice-service failures

Assertions are reserved for programmer invariants. Recoverable failures must remain diagnosable in Release builds.

Diagnostic data belongs near the behavior it describes. Editor panels, logs, runtime overlays, and debug rendering may present that data.

Performance changes should follow measurements. Loading, packaging, network, voice, XR, and rendering costs should be separated into meaningful stages before introducing additional caching, threading, or asynchronous infrastructure.

---

## Testing Boundaries

Behavior that does not require a graphics context, native window, live network, audio device, or tracked hardware should be tested without those dependencies.

Current and evolving test areas include:

- Fixed-step scheduling
- Camera and picking calculations
- Asset parsing and mesh processing
- Material data and fallback behavior
- Transform conversion
- Light validation
- Scene serialization and document conversion
- Editing history
- Scene bounds and camera framing
- Project and package validation
- Runtime-world construction
- Input-action mapping
- Chess rules and commands
- Session transitions
- Network-message validation
- Snapshot and replication behavior
- Role and permission checks
- XR coordinate conversion
- Voice participant state independent of media devices

Rendering correctness, window behavior, docking, packaging launch behavior, audio quality, network behavior under real conditions, and XR comfort also require manual verification.

### Test Substitutions

Subsystems should accept deterministic or controlled substitutes where practical:

| External dependency | Test substitute |
|---|---|
| Real time | Supplied durations or test clock |
| Network transport | In-memory transport or supplied messages |
| Audio device | Synthetic audio source and sink |
| XR poses | Supplied poses and actions |
| Filesystem package | Temporary controlled project tree |
| User input | Supplied action states |

Fixed-step scheduling alone does not guarantee cross-platform bitwise determinism. Any stronger determinism guarantee must define supported platforms, numeric tolerances, ordering rules, and external inputs.

---

## Near-Term Architectural Focus

### Phase 4: Editor and Scene Authoring

- Continue moving reusable scene operations out of widgets.
- Support multiple imported assets without duplicating scene-loading logic.
- Add creation, deletion, hierarchy, and property edits through testable operations.
- Expand undo and redo around meaningful authoring transactions.
- Preserve stable identity and reference validity.
- Keep editor preferences separate from authored scene data.
- Prepare authored data for conversion into a runtime representation.
- Avoid designing the complete runtime world solely inside editor classes.

### Phase 5: Deployable Runtime and Application Foundation

- Establish the smallest runtime-world model required by a standalone application.
- Separate reusable engine behavior from Sandbox editor behavior.
- Add a player composition layer without Dear ImGui authoring dependencies.
- Define entry-scene and runtime-project configuration.
- Package a relocatable application with required assets and notices.
- Validate packages outside the source and build trees.
- Introduce logical input actions.
- Add the first isolated OpenXR lifecycle and presentation support.
- Preserve desktop execution when XR is unavailable.

### Phase 6: Networking and Networked Chess

- Keep chess rules independent from rendering and transport.
- Establish explicit host or server authority.
- Separate transport, sessions, replication, and application rules.
- Use stable network identities.
- Validate all network-originated commands.
- Support coherent initial state and late joining.
- Package and test a two-participant chess application.
- Avoid generalizing networking beyond evidence supplied by the chess application.

### Phase 7: Multi-User Simulation and Voice

- Reuse session, identity, authority, and replication foundations.
- Add participant presence for desktop and VR users.
- Add voice communication without coupling media processing to simulation updates.
- Add explicit participant roles.
- Support shared object or equipment state.
- Support host or instructor control over session lifecycle.
- Test disconnection, late joining, and rejected operations.
- Keep social presentation separate from reusable multi-user simulation infrastructure.

---

## Longer-Term Direction

ForgeSim is intended to support reusable world systems, physics, interaction, mechanical assemblies, functional networks, persistence, and scenario-driven training.

The important boundaries are:

- Physics describes motion, collision, and constraints.
- Interaction converts user intent into validated domain requests.
- Mechanical data records installation, fastening, compatibility, condition, and connectivity.
- Functional networks describe power, fluid, signal, or other propagated system state.
- Game rules describe progression, competition, and rewards.
- Training rules describe procedures, faults, evaluation, and assessment.
- Networking establishes authority and distributes permitted shared state.
- Voice communication transports participant audio independently of simulation.
- Editor commands provide reversible authoring.
- Runtime interaction invokes domain behavior without depending on editor history.
- XR presents and collects immersive input without owning application rules.

These principles guide later implementation. They do not require building these subsystems in advance.

---

## Build and Dependency Rules

ForgeSim-owned targets use C++20 and target-scoped CMake configuration.

- Declare sources, includes, features, definitions, and dependencies per target.
- Use public dependencies only when required by a target's public interface.
- Keep implementation dependencies private where practical.
- Keep third-party warnings separate from ForgeSim warning policy.
- Link tests only to dependencies required by the behavior under test.
- Preserve headless testability where implementation permits it.
- Avoid dependency cycles.
- Keep editor-only dependencies out of runtime targets.
- Keep platform implementations behind ForgeSim-owned interfaces and data.
- Make networking, voice, and XR dependencies optional when their capabilities are disabled.
- Introduce new targets when they establish a useful ownership, dependency, testing, packaging, or reuse boundary.
- Avoid creating targets that merely rename an existing collection of source files without improving a boundary.

Core must remain narrow. It should not become a destination for unrelated utilities merely because multiple systems might eventually use them.

---

## Significant Decisions to Record

Architecture decision records should be considered when ForgeSim chooses:

- The runtime world and component model
- The editor/player executable and target structure
- The packaging format and asset-discovery strategy
- The input-action representation
- The initial networking transport
- The authoritative session model
- The replication protocol and versioning strategy
- The OpenXR integration boundary
- The voice communication technology
- The physics library
- The persistence and stable-identifier model
- The relationship between authored and runtime scenes

An ADR should record the problem, constraints, considered alternatives, selected direction, and consequences. It should not be used merely to duplicate issue implementation details.

---

## Recording Decisions and Maintaining This Document

Update this document when implemented responsibilities, ownership, or dependency boundaries change.

Ordinary feature work does not require an architecture rewrite.

Use a short architecture decision record when a decision has significant alternatives, lasting consequences, or reasoning that would otherwise be difficult to recover. Small local implementation choices do not require one.

Future proposals must remain labeled as provisional. Descriptions of implemented behavior must remain distinguishable from architectural constraints and planned capabilities.

When a planned subsystem becomes implemented:

1. Update the current responsibility table.
2. Replace provisional language with the actual ownership and dependency structure.
3. Record important alternatives in an ADR when appropriate.
4. Confirm that `Roadmap.md`, CMake targets, tests, and this document agree.
5. Remove plans that the implementation has made obsolete.

The architecture should explain the code that exists, constrain dependencies that matter, and preserve the reasoning needed to evolve ForgeSim.

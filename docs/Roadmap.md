# ForgeSim Roadmap

## Project Objective

Develop ForgeSim incrementally into a polished, systems-oriented real-time engine and editor for mechanically interactive games and professional simulation applications.

ForgeSim will emphasize:

- Modern C++ and real-time engine architecture
- Physically based rendering and visually credible environments
- Practical scene and asset authoring
- Standalone desktop and immersive application deployment
- Bounded multiplayer and shared-session capabilities
- Interactive tools, equipment, and machinery
- Physics-supported mechanical interaction
- Data-driven parts, assemblies, and functional systems
- Desktop and OpenXR interaction
- Testable simulation behavior and development tooling
- A reusable foundation shared by games and professional training applications

The first mechanically interactive project will remain a focused mechanic-simulator vertical slice demonstrating inspection, diagnosis, tool use, mechanical disassembly, part replacement, reassembly, and functional testing on a compact authored machine.

Before that mechanical experience is assembled, ForgeSim will establish a deployable runtime and validate it through smaller applications. A networked chess experience will validate application logic and authoritative shared state. Early OpenXR and multi-user support will validate immersive presentation, participant presence, voice communication, shared scene state, and operator/instructor roles.

These applications broaden ForgeSim's evidence and reuse its runtime foundation without changing its simulation-centered direction.

The immediate objective is a portfolio-quality engine with reproducible authoring, packaging, desktop, networking, and immersive foundations. Scope will remain focused on capabilities that support that objective and the later mechanic-simulator vertical slice.

---

## Product Direction

ForgeSim supports two related application categories through a shared engine foundation.

### Games and Interactive Experiences

- Mechanic and repair simulations
- Physics-based mechanical construction
- Machines, vehicles, and assemblies
- Logic, power, fluid, and control systems
- Small networked interactive experiences
- Desktop and immersive shared spaces
- Larger systemic and automation-oriented games over time

### Professional Simulation and Training

- Equipment and maintenance training
- Procedural instruction and assessment
- Fault diagnosis and operational workflows
- VR-based tool and machinery interaction
- Multi-user instruction and collaborative simulation
- Multi-user simulation and instructor-led sessions
- Telemetry, replay, validation, and instructor-facing tools

Mechanical state must remain independent of game-specific progression, networking transport, and training-specific procedure logic. The same machine model should be usable by desktop, VR, game, and training applications where practical.

Networking, OpenXR, voice, and chess behavior must consume reusable runtime capabilities without becoming assumptions inside the core scene, rendering, or mechanical-domain systems.

---

## Development Strategy

- Continue toward one coherent mechanic-simulator vertical slice.
- Complete practical scene authoring before expanding the runtime surface.
- Establish standalone project packaging before building larger application-specific experiences.
- Validate general runtime behavior through bounded applications rather than hypothetical frameworks.
- Use networked chess to validate deterministic application state and authoritative synchronization without building a chess AI.
- Introduce basic OpenXR support alongside the deployable runtime, before advanced hand and tool interaction.
- Validate multi-user simulation through small private sessions with shared scene state, voice communication, and clearly defined participant roles.
- Preserve desktop participation as a development, accessibility, and fallback path for immersive applications.
- Use polished visual showcases to validate the asset and rendering pipeline before building mechanically interactive scenes.
- Keep showcase-specific art direction and asset preparation separate from reusable engine capabilities.
- Introduce abstractions in response to concrete requirements.
- Keep runtime and simulation systems independent of editor and UI dependencies.
- Keep platform-specific behavior isolated.
- Separate authored data, runtime state, network state, and editor preferences.
- Add automated tests and diagnostic tools alongside the systems they validate.
- Measure performance before introducing substantial optimization infrastructure.
- Prefer a smaller number of polished, interoperable systems over many incomplete features.

The phases describe capability goals and sequencing. They are not rigid release trains: focused rendering, reliability, and infrastructure work may continue when required by a later phase.

GitHub issues and milestones track implementation details, acceptance criteria, dependencies, and current priorities.

Completed checkboxes indicate that the stated capability exists within its documented scope. They do not imply support for every related production use case.

---

## Architectural Principles

- `ForgeSim::Core` remains independent of GLFW, OpenGL, Dear ImGui, OpenXR, networking transports, and application-specific logic.
- Editor code invokes reusable runtime or domain operations rather than owning simulation behavior.
- Desktop and OpenXR front ends consume shared world and interaction state.
- Application logic such as chess rules remains independent of rendering, input devices, and networking transport.
- Network clients submit requests or intents; authoritative state changes occur through validated domain operations.
- Mechanical systems remain a central ForgeSim capability even when isolated into dedicated targets for dependency control.
- OpenXR and networking may use separate CMake targets without being treated as separate products or changes in project direction.
- Public packages include only assets and dependencies permitted for redistribution.
- Source assets, imported assets, runtime resources, and user-authored project files remain distinguishable.

---

## Infrastructure, Packaging, and Releases

Infrastructure work accompanies the phases it supports.

Build and test automation may be introduced independently of release automation. Manual packaging must work before automated publishing is added.

Initial automation validates Windows builds and headless tests. Later workflows may package tagged releases, prepare release notes, and validate distributable applications.

Public editor and player packages must run without the source checkout and include only assets and dependencies permitted for redistribution.

ForgeSim remains in `0.x` development while project formats, runtime extension points, network protocols, and packaging behavior may change incompatibly. The first implementation of standalone packaging, networking, or OpenXR does not automatically constitute version 1.0.

Version 1.0 should follow demonstrated stability of the authoring and packaging workflows, a documented compatibility policy, at least one complete distributable experience, and successful use of the mechanical-simulation foundation.

---

# Phase 0 — Project Foundation

## Repository and Build System

- [x] Establish Git repository
- [x] Establish project directory structure
- [x] Configure CMake
- [x] Configure compiler warnings
- [x] Establish Debug and Release configurations
- [x] Establish namespaced ForgeSim targets
- [x] Integrate initial dependencies deliberately
- [x] Create a basic Sandbox executable
- [x] Verify a reproducible clean-checkout build

## Engineering Infrastructure

- [x] Logging
- [x] Assertions
- [x] Automated test foundation
- [x] Basic profiling and timing utilities
- [ ] Coding conventions *(Engineering Hygiene — Low priority, non-blocking)*
- [x] Architecture documentation
- [ ] Architecture decision record structure *(Engineering Hygiene — Low priority, non-blocking)*

## Current Application Baseline

- [x] Create a GLFW window
- [x] Create an OpenGL context
- [x] Clear the framebuffer with a recognizable color
- [x] Handle framebuffer resizing correctly
- [x] Close the application normally

**Milestone:** ForgeSim builds cleanly, launches a minimal application, and has sufficient engineering infrastructure for incremental development.

**Status:** Complete. Remaining Engineering Hygiene items are valid backlog work but do not block this milestone.

---

# Phase 1 — Runtime, Platform, and Timing Foundation

Phase 1 established the interactive application lifecycle, monotonic frame timing, bounded fixed-step scheduling, and safe handling of non-drawable framebuffer states.

## Runtime and Platform

- [x] Define application lifecycle ownership
- [x] Keep GLFW behavior within `ForgeSim::PlatformGLFW`
- [x] Establish `main()` as the composition and fatal-error boundary
- [x] Move interactive-loop ownership into `SandboxApplication`
- [x] Prevent repeated entry into the interactive loop
- [x] Implement clean initialization and deterministic shutdown
- [x] Release partially initialized platform resources safely
- [x] Preserve valid OpenGL-context lifetime for graphics resources
- [x] Process platform events through `GlfwWindow`
- [x] Handle close requests before entering an event wait
- [x] Recognize zero-sized framebuffers as non-drawable
- [x] Skip simulation and rendering while non-drawable
- [x] Avoid a busy loop while minimized
- [x] Resume normal operation after restoring the window

## Timing and Fixed-Step Scheduling

- [x] Implement monotonic real-frame timing
- [x] Use explicit `std::chrono` duration types
- [x] Implement a fixed-timestep accumulator
- [x] Configure an approximately 60 Hz fixed interval
- [x] Permit zero, one, or multiple fixed updates per drawable frame
- [x] Separate fixed updates from normal rendering
- [x] Limit catch-up work to four fixed updates per frame
- [x] Report dropped simulation time
- [x] Preserve fractional accumulated time
- [x] Expose interpolation alpha for future presentation use
- [x] Test fixed-step behavior without GLFW, OpenGL, or real sleeping
- [x] Test drawable-framebuffer policy without creating a window
- [x] Validate Debug and Release builds and tests

## Follow-Up Runtime Work

The following capabilities will be introduced when required by later phases:

- Additional runtime-loop test seams
- A dedicated reusable Runtime target
- Simulation pause, resume, and single-step
- Simulation-speed scaling
- Background-simulation and focus policy
- Rendering interpolation

**Milestone:** ForgeSim has explicit lifecycle ownership, monotonic frame timing, deterministic fixed-step scheduling, bounded catch-up, and safe minimized-window behavior.

**Status:** Complete.

---

# Phase 2 — Rendering and Interactive Sandbox Foundation

Establish a navigable 3D Sandbox with explicit graphics-resource ownership, externally authored geometry, and interactive diagnostics.

## Rendering Foundation

- [x] Establish OpenGL function loading
- [x] Establish graphics-resource ownership and lifetime rules
- [x] Implement shader compilation, linking, and diagnostics
- [x] Implement vertex buffers, index buffers, and vertex arrays
- [x] Implement a basic mesh representation
- [x] Load externally authored static glTF geometry
- [x] Report useful model-loading errors
- [x] Implement perspective camera and projection support
- [x] Submit basic objects for rendering

## Interactive Sandbox

- [x] Add desktop camera navigation
- [x] Add keyboard and pointer input handling
- [x] Integrate Dear ImGui for development controls
- [x] Add object selection and picking
- [x] Establish debug-rendering primitives
- [x] Add reference-grid and bounds visualization
- [x] Add runtime diagnostics
- [x] Add shader hot reloading

## Initial Asset Boundary

The initial loader provides representative authored geometry for renderer development.

Persistent asset identity, a project asset database, animation import, and production content processing remain later responsibilities.

**Milestone:** ForgeSim renders a navigable 3D environment containing externally authored static geometry, with interactive controls and diagnostics suitable for continued renderer development.

**Status:** Complete.

---

# Phase 3 — PBR Rendering and Visual Showcases

Establish a reusable material, texture, and scene-asset pipeline capable of rendering visually credible glTF 2.0 content.

Extend that foundation with lighting, shadows, image-quality features, and reproducible showcase scenes suitable for screenshots and recordings.

## Textured Assets and Materials

- [x] Import multiple meshes, primitives, materials, and node transforms
- [x] Import positions, normals, texture coordinates, tangents, and indices
- [x] Decode images and upload textures through RAII-managed resources
- [x] Represent CPU-side material data independently of OpenGL
- [x] Support the glTF metallic-roughness material workflow
- [x] Support base-color, normal, metallic-roughness, emissive, and occlusion textures
- [x] Provide fallbacks for missing optional material data
- [x] Handle missing normals and tangents
- [x] Support alpha modes and double-sided materials
- [ ] Complete authored transform and imported-model pivot correctness

## Lighting and Color

- [x] Perform lighting calculations in linear space
- [x] Apply appropriate sRGB handling to color textures
- [x] Implement HDR rendering, exposure, and tone mapping
- [x] Implement image-based lighting and environment backgrounds
- [x] Implement directional, point, and spot lights
- [x] Add light inspection, validation, and debug visualization
- [ ] Establish a documented scene-scale and unit convention
- [ ] Calibrate light intensity and manual exposure conventions
- [ ] Load configurable default light settings from a data file

## Shadows and Interior Lighting

- [ ] Implement directional-light shadow mapping
- [ ] Implement screen-space ambient occlusion
- [ ] Support baked indirect lighting for static showcase scenes
- [ ] Implement bounded point-light shadow support
- [ ] Implement spotlight shadow mapping

## Image Quality and Scene Effects

- [ ] Implement anti-aliasing
- [ ] Implement bloom
- [ ] Implement manual-focus depth of field
- [ ] Support thin tinted glass
- [ ] Support RGB light cookies for stained-glass projection
- [ ] Implement shadowed directional volumetric lighting
- [ ] Implement localized smoke effects

## Showcase Authoring and Workflow

- [x] Add a PBR material validation gallery
- [x] Save and load scene documents
- [x] Support runtime scene-file operations and unsaved-change handling
- [x] Establish a minimal docked workspace with a rendered Scene viewport
- [x] Support object and light transform gizmos with undo and redo
- [ ] Improve camera-relative reference-grid behavior
- [ ] Report asset-loading stages, progress, and timings
- [ ] Save and restore authored camera and rendering settings
- [ ] Build a reproducible industrial workshop showcase
- [ ] Build a cathedral showcase demonstrating stained glass and lighting
- [ ] Capture clean screenshots and a short walkthrough
- [ ] Record representative loading and rendering performance

## Build and Distribution Infrastructure

- [ ] Establish one authoritative application version in CMake
- [ ] Display the application version in diagnostics
- [ ] Maintain a release-oriented `CHANGELOG.md`
- [ ] Define CMake installation rules for the editor and runtime files
- [ ] Resolve packaged resources independently of source/build paths
- [ ] Store writable user data outside the installation directory
- [ ] Produce a portable Windows Release package through CPack
- [ ] Include a small redistributable demonstration scene
- [ ] Include required third-party notices
- [ ] Verify the package on a machine without the development environment
- [ ] Publish a versioned preview release with usage instructions

## Architectural Constraints

- Asset parsing and CPU-side asset data remain independent of OpenGL.
- OpenGL resources and reusable rendering behavior remain within the renderer.
- Missing optional material data uses documented fallback values.
- Asset parsing and validation remain headlessly testable where practical.
- Rendering passes have explicit ordering, resource ownership, resize behavior, and graphics-state boundaries.
- Scene documents distinguish authored settings from transient editor state.
- Purchased assets and derived files are distributed only where licensing permits.

## Completion Criteria

- Representative glTF scenes render with correct materials and transforms.
- Shadows and contact shading visibly ground objects in showcase environments.
- Lighting and exposure produce deliberate, repeatable compositions.
- Showcase camera and rendering settings can be restored after reopening.
- Existing navigation, selection, diagnostics, and shader hot reloading remain functional.
- Debug and Release builds and tests pass.
- Screenshots or recordings demonstrate the completed visual result.
- Documentation describes supported features, limitations, and asset preparation.

## Scope Boundary

Phase 3 includes the bounded rendering features needed by its showcase scenes. Rendering work may continue after this phase when later applications expose concrete requirements.

It does not require skeletal animation, physics integration, VR, deferred rendering, a render graph, ray tracing, dynamic global illumination, an internal lightmap baker, virtualized geometry, or production asset streaming.

**Milestone:** ForgeSim can render and reproduce polished textured showcase scenes through a reusable PBR asset and rendering pipeline.

**Status:** In progress.

---

# Phase 4 — Editor Usability and Scene Authoring

Make ForgeSim practical for assembling and editing scenes without changing C++ code.

Build on the docked workspace and scene-document foundation established during Phase 3.

## Installation and Release Workflow

- [ ] Produce a Windows installer using the established package layout
- [ ] Verify installation, launch, upgrade, and uninstallation
- [ ] Preserve user scenes and preferences during supported upgrades
- [ ] Link the website download button to a tested public release
- [ ] Document supported operating systems and hardware requirements

## Scene and Asset Authoring

- [ ] Import additional glTF assets into an existing scene
- [ ] Support multiple independent model assets in one scene
- [ ] Create, rename, duplicate, and delete objects and lights
- [ ] Organize objects through parent/child relationships
- [ ] Define clear local-space and world-space transform behavior
- [ ] Inspect and edit supported object, material, and light properties
- [ ] Report missing assets and invalid edits through useful editor feedback

## Commands and History

- [ ] Establish a UI-independent command interface for durable editor mutations
- [ ] Extend undo and redo beyond transform gizmos
- [ ] Support property-edit commands
- [ ] Support object and light creation, duplication, and deletion commands
- [ ] Support hierarchy modification commands
- [ ] Preserve stable selection and identity across supported editing operations
- [ ] Keep editor history separate from runtime domain operations

## Navigation and Presentation

- [ ] Frame the selected object or light
- [ ] Provide predictable navigation speed across scene scales
- [ ] Add custom editor styling and selectable themes
- [ ] Persist editor preferences independently of scene documents
- [ ] Improve Inspector organization, labels, and property controls
- [ ] Preserve reliable workspace reset and layout persistence
- [ ] Provide a practical asset browser and import workflow
- [ ] Provide a distraction-free presentation mode
- [ ] Support saved scene-camera viewpoints

## Reliability and Validation

- [ ] Validate scene references and authored property changes
- [ ] Preserve the current scene when opening or importing fails
- [ ] Test commands and scene mutations without Dear ImGui
- [ ] Verify save/open behavior after scene-authoring operations
- [ ] Verify relocation using project-relative asset references
- [ ] Validate the complete workflow through an installed build
- [ ] Document the supported authoring workflow and remaining limitations

## Scope Boundary

Phase 4 focuses on practical scene authoring.

Physics authoring, mechanical simulation controls, scenario editing, VR editor operation, and a production asset database remain later responsibilities.

Scene identity, hierarchy, and mutation behavior introduced here must remain testable outside the UI and provide a foundation for reusable runtime systems.

**Milestone:** A user can create a project, import multiple assets, organize and inspect objects, edit lights and properties, undo meaningful changes, save and reopen the result, relocate the project, and reproduce the workflow from an installed build without modifying C++ code.

**Status:** In progress.

---

# Phase 5 — Deployable Runtime and Application Foundation

Transform ForgeSim projects from editor-authored scenes into standalone interactive applications.

This phase establishes general runtime capabilities required by chess, immersive sessions, mechanical simulations, and professional training applications.

## Reusable World and Component Model

- [ ] Extract reusable world behavior from Sandbox-specific ownership where justified
- [ ] Define the initial world/entity/component model
- [ ] Establish stable runtime identity and persistent-reference rules
- [ ] Preserve naming, hierarchy, and local/world transform behavior
- [ ] Define component attachment and lookup
- [ ] Define ownership, lifetime, traversal, and system-update boundaries
- [ ] Separate authored state from transient runtime state
- [ ] Support runtime creation and destruction independently of editor code
- [ ] Reconstruct a runtime world from authored scene data
- [ ] Render runtime world objects through renderer-facing data
- [ ] Test identity, hierarchy, transforms, components, and lifecycle operations

## Standalone Player

- [x] Create an editor-independent `ForgeSimPlayer` target
- [x] Keep Dear ImGui editor systems out of the player dependency graph
- [x] Load a packaged project manifest (`ForgeSimPlayer.json`)
- [x] Load a configured startup scene
- [ ] Reuse the established fixed-step and rendering lifecycle
- [ ] Support clean startup, fatal-error reporting, and deterministic shutdown
- [x] Preserve the existing editor and Sandbox workflows
- [x] Run without access to the source or build checkout

## Runtime Input and Application Logic

- [ ] Define input actions independently of raw devices
- [ ] Distinguish editor input from player input
- [ ] Support runtime pointer, keyboard, and controller actions
- [ ] Establish a bounded application-state interface
- [ ] Define how project-specific logic consumes world state and requests mutations
- [ ] Keep application logic testable without rendering or platform input
- [ ] Provide minimal runtime UI sufficient for application status and connection workflows

## Project Build and Packaging

- [x] Select and persist a startup scene
- [x] Add a **Build → Windows x64** workflow
- [x] Collect transitively referenced project assets
- [ ] Validate missing, external, unsupported, and non-redistributable assets
- [x] Copy the prebuilt player and required runtime dependencies
- [x] Write packaged runtime configuration
- [ ] Generate third-party attribution information
- [ ] Produce a runnable folder and optional ZIP
- [x] Prevent packaged projects from depending on the original project location
- [ ] Validate the output as a standard user on a clean machine

## Initial OpenXR Runtime

- [ ] Integrate an OpenXR loader through an isolated target or dependency boundary
- [ ] Keep OpenXR types out of Core, world, and application-domain interfaces
- [ ] Implement instance, system, session, and swapchain lifecycle
- [ ] Track the headset pose
- [ ] Render stereo views using OpenXR-supplied view and projection data
- [ ] Track controller grip and aim poses
- [ ] Map XR input into platform-neutral runtime actions
- [ ] Handle session visibility, focus, tracking loss, and shutdown
- [ ] Preserve the desktop application path
- [ ] Package and launch a minimal OpenXR scene
- [ ] Record supported hardware, runtime, and performance expectations

## Scope Boundary

This phase does not require arbitrary user C++ compilation, scripting, a plugin marketplace, a general gameplay framework, multiplayer, voice communication, articulated hands, or mechanical simulation.

The first build workflow packages a reusable player with project data. It does not need to generate a unique engine executable or compile source code from the editor.

**Milestone:** A ForgeSim project can be packaged as a standalone Windows application, and the same runtime foundation can launch both a desktop project and a minimal OpenXR scene without the editor or source checkout.

**Status:** Planned.

---

# Phase 6 — Networking and Networked Chess Showcase

Establish bounded authoritative networking and validate it through a complete human-versus-human chess experience.

## Networking Foundation

- [ ] Evaluate and select an appropriate networking approach or dependency
- [ ] Isolate transport details from application and domain state
- [ ] Define stable participant, session, and replicated-object identity
- [ ] Define a versioned protocol and compatibility handshake
- [ ] Support hosting and joining a private session
- [ ] Support LAN and documented direct-connect operation initially
- [ ] Distinguish reliable state messages from continuously updated transient state
- [ ] Handle connection, rejection, timeout, and disconnect states
- [ ] Validate untrusted client input before applying authoritative mutations
- [ ] Add deterministic protocol and state-synchronization tests

## Engine-Independent Chess Rules

- [ ] Represent board state, pieces, sides, turns, and move history independently of rendering
- [ ] Validate legal movement and captures
- [ ] Detect check, checkmate, and stalemate
- [ ] Support castling, en passant, and promotion
- [ ] Define match completion and draw behavior within documented scope
- [ ] Serialize board state and move requests
- [ ] Test rules without ForgeSim rendering, input, or networking
- [ ] Exclude AI search, evaluation, and opening-book behavior

## Chess Scene Integration

- [ ] Associate scene objects with board squares and chess pieces
- [ ] Select pieces through runtime interaction
- [ ] Highlight legal destinations
- [ ] Submit move intents to the chess domain
- [ ] Update piece placement from authoritative chess state
- [ ] Handle captures and promotion visually
- [ ] Display turn, connection, check, and match-result status
- [ ] Complete a local hot-seat match before enabling networking

## Authoritative Networked Match

- [ ] Assign white and black player roles
- [ ] Have clients submit move requests rather than final board state
- [ ] Validate turn order and legality on the authoritative host or server
- [ ] Broadcast accepted moves and authoritative state sequence numbers
- [ ] Reject invalid, stale, duplicate, and out-of-turn requests
- [ ] Restore or terminate the match predictably after disconnection
- [ ] Verify synchronized state between two computers
- [ ] Package the Chess Showcase through the general ForgeSim build workflow
- [ ] Record a complete or representative networked match demonstration

## Scope Boundary

This phase does not require a chess AI, matchmaking, user accounts, rankings, chat, spectators, NAT traversal, relay infrastructure, cloud hosting, anti-cheat services, or large-scale multiplayer.

**Milestone:** Two users can run a packaged ForgeSim Chess application, host and join a private session, and play a rules-valid synchronized match through authoritative state updates.

**Status:** Planned.

---

# Phase 7 — Multi-User Simulation and Voice Communication

Extend the deployable runtime, OpenXR, and networking foundations so multiple desktop and immersive participants can occupy the same simulation, communicate by voice, and interact with shared scene and equipment state.

The initial implementation supports bounded private sessions. It provides reusable infrastructure for collaborative simulation and training without introducing complete procedure authoring or large-scale public multiplayer.

## Participant Presence

- [ ] Host and join a private simulation session
- [ ] Support a documented address, invitation, or session-code workflow
- [ ] Represent each participant with a stable session identity and display name
- [ ] Represent participant roles independently of rendering and transport details
- [ ] Synchronize desktop participant transforms where applicable
- [ ] Synchronize headset and controller poses for immersive participants
- [ ] Display an initial participant representation appropriate to desktop and immersive clients
- [ ] Interpolate remote pose updates within documented latency limits
- [ ] Handle joining, leaving, temporary connection loss, and stale participants
- [ ] Support seated and standing configurations
- [ ] Preserve desktop participation as a supported accessibility and fallback path

## Voice Communication

- [ ] Evaluate and integrate an established real-time voice solution
- [ ] Keep voice-provider details behind a ForgeSim-owned boundary
- [ ] Support microphone selection and input-level indication
- [ ] Support mute and push-to-talk
- [ ] Support spatial voice for normal conversation
- [ ] Provide speaking indicators and per-participant volume controls
- [ ] Handle audio-device loss and reconnection
- [ ] Use appropriate echo cancellation and noise suppression
- [ ] Avoid recording or retaining voice by default
- [ ] Document third-party processing, privacy, and operational requirements

## Session Roles and Controls

- [ ] Define host, instructor, operator, observer, and participant roles
- [ ] Admit participants and lock or unlock a private session
- [ ] Assign and revoke session roles
- [ ] Authorize equipment and scene operations according to role
- [ ] Allow instructors to observe relevant participant and equipment state
- [ ] Support instructor broadcast and configurable voice-channel policies
- [ ] Mute, remove, or locally block participants
- [ ] Prevent unauthorized participants from mutating shared state
- [ ] Make microphone transmission and any recording state unambiguous
- [ ] Keep session administration independent of future training-procedure logic

## Shared Scene and Equipment State

- [ ] Provide an authoritative initial snapshot for late-joining participants
- [ ] Synchronize a bounded set of shared scene objects and equipment controls
- [ ] Define ownership or authority for simultaneous interaction
- [ ] Resolve competing requests predictably
- [ ] Replicate accepted control and equipment-state changes
- [ ] Recover or release interaction authority after disconnects
- [ ] Keep application- and equipment-specific behavior outside networking infrastructure
- [ ] Preserve domain validation instead of trusting client-provided final state

## Validation, Safety, and Accessibility

- [ ] Validate a session with multiple remote desktop and immersive participants
- [ ] Have at least two participants observe and operate the same supported equipment state
- [ ] Verify an instructor can observe the session and communicate with operators
- [ ] Measure pose, audio, and rendering performance
- [ ] Test host departure, participant disconnect, and device failure
- [ ] Provide immediate personal mute and exit controls
- [ ] Establish clear consent before any session recording
- [ ] Define the initial policy for minors before supporting their participation
- [ ] Document supported headsets, desktop fallback, room limits, and known limitations

## Scope Boundary

This phase does not require public matchmaking, persistent social accounts, full-body avatars, generalized inverse kinematics, large public sessions, mobile clients, browser clients, complete physics replication, or production-scale hosted services.

Internet-wide room discovery, NAT traversal, relay services, hosted authoritative servers, and scalable voice infrastructure require separate deployment and operational decisions. A development prototype must not be described as seamless public internet multiplayer until those capabilities are verified.

Complete training procedures, assessment, telemetry, and instructor-authored scenarios remain responsibilities of Phase 16. This phase establishes the shared-session capabilities those systems can later consume.

**Milestone:** Multiple desktop and immersive participants can join the same private ForgeSim simulation, communicate through voice, observe one another, and operate supported shared scene or equipment state under defined host, instructor, and operator permissions.

**Status:** Planned.

---

# Phase 8 — Physics Foundation

## Physics Integration

- [ ] Evaluate and select a physics approach or library
- [ ] Define physics-world ownership and update timing
- [ ] Integrate rigid bodies and collision shapes
- [ ] Implement collision filtering
- [ ] Implement ray casts and shape queries
- [ ] Implement fixed, hinge, and slider constraints
- [ ] Synchronize world transforms and physics state explicitly
- [ ] Define kinematic and dynamic object behavior
- [ ] Add sleeping and activation support
- [ ] Integrate simulation pause, resume, and single-step controls

## Physics Diagnostics and Tests

- [ ] Visualize collision shapes and constraints
- [ ] Inspect rigid-body state
- [ ] Add minimal authoring controls for supported physics properties
- [ ] Test creation, destruction, and constraint lifetime
- [ ] Test repeatable fixed-step behavior within documented limits

**Milestone:** ForgeSim supports inspectable and testable rigid-body interaction and constrained mechanical motion.

**Status:** Planned.

---

# Phase 9 — Interaction and Control Foundation

## Input and Interaction Model

- [ ] Extend platform-neutral input actions for simulation interaction
- [ ] Define interaction sources, intents, targets, and affordances
- [ ] Implement desktop object targeting
- [ ] Implement grabbing and releasing
- [ ] Implement constrained manipulation
- [ ] Identify interaction sources independently so desktop pointers, controllers, and multiple hands can coexist
- [ ] Separate interaction requests from validated world mutations

## Interactive Controls

- [ ] Implement momentary buttons and persistent toggle switches
- [ ] Implement constrained levers and rotary controls
- [ ] Define control limits, activation thresholds, and state transitions
- [ ] Connect control changes to simple visible behavior
- [ ] Support desktop manipulation through device-independent operations
- [ ] Test control behavior independently of input devices and rendering

## Tools and Feedback

- [ ] Define tool capabilities and compatible targets
- [ ] Implement tool pickup and positioning
- [ ] Implement at least two distinct tool actions
- [ ] Identify the current interaction target independently of editor selection
- [ ] Define available, targeted, engaged, and unavailable interaction states
- [ ] Highlight the relevant control or movable part
- [ ] Explain unavailable actions where useful
- [ ] Add interaction-state debugging
- [ ] Test interactions without Dear ImGui dependencies

**Milestone:** A user can inspect, grab, manipulate, and operate tools on compatible objects using a desktop interaction harness shared with later immersive interaction.

**Status:** Planned.

---

# Phase 10 — VR Hands and Interactive Controls Showcase

Build advanced immersive interaction on the OpenXR runtime and shared interaction model established earlier.

## Articulated Hands and Direct Interaction

- [ ] Load a suitable licensed hand mesh and skeleton
- [ ] Implement the joint transforms and mesh deformation required for articulated hands
- [ ] Track controller grip and aim poses
- [ ] Drive bounded finger poses from available controller inputs
- [ ] Define open, pointing, pressing, and gripping poses
- [ ] Map hand interaction into the shared interaction model
- [ ] Support proximity targeting and interactable highlighting
- [ ] Press buttons through fingertip contact
- [ ] Grab and move constrained switches and levers
- [ ] Grip and rotate knobs and valve handwheels
- [ ] Apply authored hand alignment and grasp poses
- [ ] Release controls safely when input or tracking is lost
- [ ] Provide visual and haptic feedback
- [ ] Retain controller-ray interaction as a fallback

## Basic Tool Interaction

- [ ] Grab, carry, release, and place one handheld tool
- [ ] Apply an authored hand grip pose
- [ ] Identify and highlight compatible targets
- [ ] Engage and disengage the tool at a compatible interaction point
- [ ] Use a bounded alignment or snapping guide
- [ ] Perform one tool action that changes validated target state
- [ ] Support the same tool operation through the desktop interaction path

## Industrial Controls Showcase

- [ ] Prepare independently movable control parts and authored pivots
- [ ] Adapt button, toggle, lever, and rotary-control behavior to hand input
- [ ] Connect controls to visible indicators or scene behavior
- [ ] Use the same control state and operations on desktop and in VR
- [ ] Validate dimensions, reachability, tracking-space alignment, and performance
- [ ] Test control behavior independently of XR hardware where practical

## Scope Boundary

Initial hands may use controller-driven finger poses and authored grasp alignment. Full physical finger simulation, generalized grasp solving, advanced two-handed tools, and complete mechanical disassembly remain later work.

Optical hand tracking must be explicitly included and validated if controller-free interaction is required.

**Milestone:** A user can operate industrial controls with articulated hands in VR, pick up a handheld tool, engage it with a compatible target, and perform one meaningful tool action.

**Status:** Planned.

---

# Phase 11 — Mechanical Parts and Assemblies

## Mechanical Data Model

- [ ] Distinguish reusable part definitions from part instances
- [ ] Define assemblies and subassemblies
- [ ] Define attachment points and compatibility rules
- [ ] Define connection and constraint types
- [ ] Represent installed, removed, fastened, and connected states
- [ ] Represent part condition, wear, damage, and faults
- [ ] Separate physical behavior from durable logical mechanical state

## Mechanical Interaction Feedback

- [ ] Expose valid installation and removal targets through interaction affordances
- [ ] Indicate compatible attachment points while positioning a part
- [ ] Explain blocked operations, such as remaining fasteners or incompatible parts
- [ ] Update available interactions after assembly state changes
- [ ] Keep compatibility and operation rules independent of highlight rendering

## Assembly Operations

- [ ] Install and remove parts through validated domain operations
- [ ] Implement fastener interaction
- [ ] Enforce meaningful disassembly and assembly constraints
- [ ] Update assembly function when parts or connections change
- [ ] Validate assembly completeness and compatibility
- [ ] Visualize attachment points, connections, and assembly state
- [ ] Inspect and author supported assembly properties
- [ ] Keep runtime domain operations distinct from editor undo/redo commands
- [ ] Test assembly operations independently of editor and UI code

**Milestone:** ForgeSim supports a small functional machine that can be disassembled, altered, reassembled, and validated.

**Status:** Planned.

---

# Phase 12 — Project Assets and Mechanical Persistence

Extend the versioned project and scene foundation to support reusable asset identity and mechanically meaningful authored data.

## Persistence Model

- [ ] Extend schema versioning and migration rules as formats evolve
- [ ] Serialize stable world and asset references
- [ ] Serialize supported components and authored properties
- [ ] Serialize part definitions, assemblies, and connections
- [ ] Define authored mechanical state separately from saved runtime progress
- [ ] Keep transient renderer, physics, network, and XR resources out of authored documents
- [ ] Extend round-trip serialization and validation tests
- [ ] Report unresolved references and incompatible data clearly

## Projects and Assets

- [ ] Establish durable asset identifiers and handles where path references are insufficient
- [ ] Integrate mesh and texture loading with asset identifiers and handles
- [ ] Implement asset-managed material and part-definition loading
- [ ] Reconstruct runtime rendering resources from persistent asset references
- [ ] Distinguish source assets, imported data, and runtime resources
- [ ] Save and load the mechanic test scene
- [ ] Preserve supported project relocation behavior

**Milestone:** A project containing a mechanical assembly can be saved, closed, reopened, relocated, and reconstructed reliably through persistent asset and mechanical references.

**Status:** Planned.

---

# Phase 13 — Mechanic-Simulator Vertical Slice

Develop a compact authored machine or subsystem that demonstrates the shared engine foundation.

## Required Experience

- [ ] Inspect the machine and its parts
- [ ] Identify a faulty or worn component
- [ ] Select and use appropriate tools
- [ ] Remove fasteners or connections
- [ ] Disassemble parts in a meaningful order
- [ ] Replace or repair the faulty component
- [ ] Reassemble the machine
- [ ] Perform a functional test
- [ ] Provide clear visual, audio, and state feedback

## Engineering Requirements

- [ ] Exercise rendering, world, physics, interaction, and assembly systems
- [ ] Exercise persistence and editor tooling
- [ ] Include automated validation of the completed assembly
- [ ] Include debugging views for mechanical and interaction state
- [ ] Profile the complete vertical slice
- [ ] Package the experience through the standalone build workflow
- [ ] Reuse the visual presentation standards established by Phase 3

**Milestone:** ForgeSim delivers a cohesive desktop mechanic-simulator experience rather than a collection of isolated engine demonstrations.

**Status:** Planned.

---

# Phase 14 — Advanced VR Manipulation and Mechanical Tools

## Advanced Hands and Grasping

- [ ] Extend existing hand poses to the tools and parts required by the repair
- [ ] Support transitions between holding, operating, and releasing tools
- [ ] Support regripping and hand repositioning where required
- [ ] Preserve stable manipulation when hands encounter constrained objects
- [ ] Recover safely from tracking loss and interrupted interactions

## Two-Handed Interaction

- [ ] Stabilize a part or tool with one hand while operating with the other
- [ ] Define primary and supporting hand roles
- [ ] Support deliberate handoff and release behavior
- [ ] Resolve competing manipulation requests predictably
- [ ] Support two-handed tools where required by the vertical slice

## Tools and Mechanical Operations

- [ ] Extend basic tool interaction to the tools required by the selected repair
- [ ] Coordinate tool movement with fastening, removal, and installation rules
- [ ] Remove, carry, position, and install mechanically meaningful parts
- [ ] Complete multi-step tool operations with clear progress and completion feedback
- [ ] Complete the selected repair workflow in VR
- [ ] Validate reachability, comfort, precision, reliability, and performance
- [ ] Preserve desktop interaction as a development and accessibility harness

**Milestone:** The mechanic vertical slice can be completed in VR using articulated hands and physically credible tool interaction.

**Status:** Planned.

---

# Phase 15 — Functional Networks and Player Construction

## Functional Networks

- [ ] Define a general graph model for connected systems
- [ ] Implement one initial network domain, such as electrical connectivity or mechanical power
- [ ] Propagate state changes efficiently through connected components
- [ ] Implement sensors, controls, and instrumentation for the selected domain
- [ ] Visualize network topology and runtime state
- [ ] Serialize network definitions and connections

## In-World Construction

- [ ] Separate player construction from editor authoring
- [ ] Place and remove parts during gameplay
- [ ] Snap compatible attachment points
- [ ] Connect supported functional networks
- [ ] Validate constructed assemblies
- [ ] Save and reload player-built creations
- [ ] Test and operate constructed machines

**Milestone:** A player can construct, connect, save, and operate a small functional machine using runtime systems rather than editor-only functionality.

**Status:** Planned.

---

# Phase 16 — Scenario, Training, and Validation Layer

## Scenario Runtime

- [ ] Define scenario state, events, conditions, and actions
- [ ] Define objectives and outcomes
- [ ] Implement scenario execution independently of editor UI
- [ ] Serialize scenario definitions
- [ ] Implement fault injection through mechanical-domain APIs

## Procedure and Assessment

- [ ] Define procedures without embedding them in mechanical components
- [ ] Observe relevant domain operations and state transitions
- [ ] Evaluate required steps, ordering, and allowed deviations
- [ ] Record performance events and outcomes
- [ ] Provide instructor-facing state inspection where appropriate
- [ ] Reuse multi-user roles where instructor and trainee participation is required

## Headless Validation

- [ ] Run supported world and scenario logic without GLFW, OpenGL, OpenXR, networking, or Dear ImGui
- [ ] Validate scenes, assemblies, and scenarios automatically
- [ ] Produce machine-readable validation results
- [ ] Add regression tests for representative workflows

**Milestone:** The same mechanical foundation supports an authored professional-training workflow with fault injection, assessment, telemetry, multi-user instruction where appropriate, and automated validation.

**Status:** Planned.

---

# Phase 17 — Portfolio Release and 1.0 Readiness

## Product Polish

- [ ] Stabilize the editor and standalone desktop runtime
- [ ] Stabilize supported OpenXR workflows
- [ ] Stabilize the mechanic-simulator vertical slice
- [ ] Complete performance, reliability, and clean-machine validation
- [ ] Define project-format, package-format, and protocol compatibility policies
- [ ] Package reproducible editor and demonstration builds
- [ ] Decide whether the verified state satisfies the documented 1.0 criteria

## Supporting Material

- [ ] Refresh rendering, chess, immersive-session, and mechanical screenshots
- [ ] Publish architecture and dependency diagrams
- [ ] Write a technical overview
- [ ] Record an engine overview video
- [ ] Record the mechanic-simulator demonstration
- [ ] Verify build, authoring, packaging, and demonstration instructions
- [ ] Prepare a portfolio description
- [ ] Document automated tests and validation results
- [ ] Document third-party dependencies and demonstration-asset requirements

**Milestone:** ForgeSim can be presented as a cohesive systems-oriented engine supporting authored scenes, standalone applications, bounded networking, immersive interaction, a polished mechanic experience, and a credible path toward professional simulation deployment.

**Status:** Planned.

---

# Long-Term Expansion

These capabilities are part of ForgeSim's intended direction but are not commitments for the first portfolio or 1.0 release.

## Larger Mechanical and Systemic Games

- More mechanical elements and connection types
- Multiple functional network domains
- Resource processing and production chains
- Automation and programmable control
- Larger vehicles and machines
- Persistent systemic worlds
- Simulation relevance, sleeping, and level-of-detail strategies
- Sharing or importing player-built creations

## Advanced Multiplayer and Immersive Sessions

- Hosted authoritative infrastructure
- NAT traversal and relay services
- Secure identity and invitations
- Reconnection and session migration
- Physics ownership and synchronization
- Cooperative construction and machine operation
- Larger participant counts
- Instructor and trainee roles across distributed sessions
- Session recording and review with explicit consent
- Live captions and expanded accessibility
- Browser or mobile participation where justified

## Rendering and Presentation

- Lighting, shadow, and post-processing capabilities beyond the Phase 3 showcase scope
- Skeletal animation and broader animation tooling
- Expanded audio systems
- GPU profiling
- Instancing and batching
- Broader model and scene import support
- Advanced material models where required by demonstration content
- Specialized VR rendering optimizations
- Alternative rendering backends only when justified

## Simulation and Training

- Deterministic or authoritative replay within documented limits
- Timeline and recording tools
- Additional fault and damage models
- External data sources
- Hardware-in-the-loop integration
- Remote simulation control
- Distributed simulation where justified

## Engine Architecture and Tooling

- Job system and selective multithreading
- Scripting or project-level behavior extension
- Plugin or extension model
- Data-oriented optimizations where profiling justifies them
- Production asset database
- Incremental asset processing and caching
- Visual logic and functional-network editors
- Node-based VFX authoring
- Expanded profiling interface
- Custom editor extensions

---

# Explicit Non-Goals for the Initial Roadmap

- Competing feature-for-feature with Unreal Engine, Unity, Godot, or a mature large-scale multiplayer platform
- Supporting every genre of game or simulation
- Building a general-purpose user-generated-world platform
- Building a complete vehicle-construction sandbox before validating a small assembly
- Simulating every mechanical behavior exclusively through rigid-body physics
- Providing every functional network type in the first release
- Shipping large-scale public multiplayer, matchmaking, or social infrastructure as part of the initial networking work
- Building a chess AI, ranking service, or competitive chess platform
- Requiring advanced articulated-hand interaction before validating basic OpenXR operation
- Designing a backend-independent renderer without a concrete second-backend requirement
- Introducing major dependencies or abstractions solely for hypothetical future needs
- Requiring production-scale asset streaming or rendering infrastructure to complete the visual showcases

---

# Scope Principle

Development should prioritize systems that demonstrate expertise in:

1. Modern C++
2. Real-time engine and simulation architecture
3. Graphics and physics programming
4. Mechanical and systems modeling
5. Desktop, VR, and interaction programming
6. Networked state and multi-user simulation
7. Tools and editor development
8. Testable, data-driven software design
9. Performance-conscious development

Visual quality remains an explicit engineering outcome. Showcase work should produce reusable rendering capabilities, documented asset workflows, and measurable results.

Standalone packaging and networked chess are bounded validation applications. Multi-user and voice capabilities support collaborative simulation and training. These efforts must strengthen reusable runtime systems without displacing the mechanically interactive vertical slice as ForgeSim's central long-term demonstration.

A smaller number of polished, interoperable systems is preferable to a larger number of incomplete features.

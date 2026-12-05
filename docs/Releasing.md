# ForgeSim Release Conventions

## Version Source

Set the full ForgeSim version in the root `VERSION` file, for example
`0.1.0-preview.15`. The editor, package filenames, installer metadata,
and release workflow all use that value. A local build reports the
version from its checkout. When `VERSION` changes, rebuild before
repackaging so the executable and package metadata agree.

## Numbering

During initial development, ForgeSim uses 0.MINOR.PATCH.

- Increment MINOR for a significant feature release or incompatible change.
- Increment PATCH for compatible fixes and small maintenance updates.
- Increment the preview number for another preview of the same planned release.

Version 1.0.0 will identify an explicitly defined supported baseline.
Completing a roadmap phase does not automatically determine a version.

Document breaking changes and compatibility limitations in release notes.

## Changelog

Maintain CHANGELOG.md with an Unreleased section.

Before publishing a release:

1. Review the changes since the previous release.
2. Summarize user-visible additions, changes, fixes, and breaking changes.
3. Move the applicable entries into a dated version section.
4. Leave an Unreleased section for subsequent development.

Do not treat every commit as a changelog entry.

## Tags

Release tags use v followed by the complete application version.

Examples:

- v0.1.0-preview.1
- v0.1.0

Create tags only after completing the release's required validation.
Normal development builds do not require tags.

## Scene Documents

Scene-document schema versions are independent of application versions.

Change a schema version only when required by the document compatibility
contract. Application version changes do not automatically change schemas.

## Distribution

Merging a preview version bump to main authorizes publication after the
release checks pass.

Published packages must include required runtime resources, applicable
third-party notices, and only assets permitted for redistribution.

## Automated Release Preparation

Prepare Release runs when a push to main changes `VERSION`. It reads the
file from that commit and adds the `v` prefix to derive the release tag.
A preview requires matching notes at `docs/releases/<version>.md`.
The manual GitHub Actions trigger can still prepare a draft on main.

The workflow:

1. Validates the candidate tag and application version.
2. Builds the Windows x64 Release configuration.
3. Runs the headless tests through CTest.
4. Creates the portable ZIP and NSIS installer through CPack.
5. Generates and verifies SHA-256 checksum files.
6. Uploads the packages as workflow artifacts.
7. Creates or updates a draft and attaches the verified packages and checksums.
8. Publishes the draft as a prerelease when a push to main triggered the preview build.

A failed build, test, or packaging check prevents publication. Manual runs
and versions other than previews stop at a draft. Only the release job has
repository write permission.

Workflow artifacts expire after 14 days. Files attached to a GitHub
release are separate from those temporary artifacts.

## Preparing a Candidate

1. Review the changes and validate the Windows packages locally.
2. Set `VERSION` and write the matching Markdown file in `docs/releases/`.
3. Open a PR and review the source and release notes together.
4. Merge the PR to main when the preview is ready to publish.
5. Confirm both workflow jobs succeed and review the GitHub prerelease.

The workflow records the exact commit used for the build. Later commits
on main do not change the published preview.

## Preview Downloads and Upgrades

Each preview attaches `ForgeSim-Preview-Windows-x64.zip` and
`ForgeSim-Preview-Windows-x64-Setup.exe`, with a SHA-256 checksum for each.
The release tag identifies the preview, and the application reports the
same version through the `version` command. CI retains the versioned
packages as workflow artifacts.

To upgrade a previous installation, close Sandbox, launch the new setup
program, and accept its prompt to remove the previous installation. The
portable ZIP can be extracted into its own folder. Projects and user
settings should be kept outside the portable application folder.

## Windows Package Validation

Use local packages before merging an automatic preview, or download the
packages attached to a manually prepared draft.

- Verify both package checksums after downloading.
- Extract the portable ZIP into a fresh directory and launch the Sandbox.
- Check the reported application version and bundled material gallery.
- Check rendering, camera navigation, selection, and transform editing.
- Check undo/redo and scene save/reopen behavior.
- Install the application and verify its shortcut and launch behavior.
- Verify replacement installation over the previous preview. Check that Windows lists one ForgeSim installation and an existing project and editor settings remain usable.
- Verify uninstallation.
- Check bundled resources and third-party notices.
- Confirm purchased assets and personal user data are absent.

Headless tests do not replace interactive and visual validation.

For a manually prepared draft, publish after reviewing the packages and
notes. Preview releases retain the prerelease designation.

## Retries and Corrections

Use Re-run all jobs on the original workflow run to retry preparation
from the same source commit.

Retries update the existing draft's matching assets without creating
duplicates. Existing draft notes are preserved.

If source changes are required, use a new candidate version. Do not move
an existing release tag or reuse a published version for different files.

The workflow rejects existing tags pointing to another commit, drafts
targeting another commit, and published releases.

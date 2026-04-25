# MultiBuilder

`MultiBuilder` is a fresh Satisfactory Mod Loader mod scaffold for a first-pass "smart multi build" placement mode.

Current implementation target:
- Add a `Multi Build` mode to factory-building holograms
- Reuse the existing factory hologram zoop volume machinery instead of inventing a separate placement path
- Change scroll behavior while in `Multi Build`
  - Hold `X`: change local width
  - Hold `Z`: change local depth
  - Hold `X+Z`: change local height
- Do not add any auto-connection behavior

## Important Constraints

This repository is not the full SML starter project. It contains the mod plugin content only.

To build and test it:
1. Set up the current SML starter project.
2. Copy or symlink this repo's `Mods/MultiBuilder` folder into the starter project's `Mods/` directory.
3. Regenerate project files.
4. Build the `Development Editor` target.
5. Open the Unreal Editor and package via Alpakit.

## GitHub Actions Build

This repo now includes a GitHub Actions workflow at `.github/workflows/build.yml` that builds and packages the mod on Windows runners.

Why Windows:
- The Satisfactory modding toolchain is not Linux-buildable in a practical way here.
- The build depends on Coffee Stain's custom Unreal Editor and the Wwise integration, both of which are external to this repo.

Runner selection:
- By default, the workflow uses GitHub-hosted `windows-2022`
- To switch to Blacksmith, set the repository variable `CI_RUNNER` to a Blacksmith Windows label such as `blacksmith-8vcpu-windows-2025`
- If you need more headroom, use a larger Blacksmith Windows runner such as `blacksmith-16vcpu-windows-2025`

Runner requirements:
- GitHub-hosted `windows-2022` should work if the custom Unreal Editor fits within the available disk and time budget
- Blacksmith is the more realistic option if standard GitHub-hosted Windows runners are too small
- The workflow assumes `git`, `gh`, and `7z` are available on the selected runner image

Required GitHub secrets:
- `UE_GH_TOKEN`: a token that can read the private `satisfactorymodding/UnrealEngine` releases
- `WWISE_B2_KEY_ID`
- `WWISE_B2_KEY`
- `WWISE_B2_BUCKET`

What the workflow does:
1. Checks out this repo.
2. Clones `satisfactorymodding/SatisfactoryModLoader` at tag `v3.11.3`.
3. Downloads and extracts the Coffee Stain custom Unreal Editor.
4. Downloads and extracts the Wwise plugin into the starter project.
5. Copies `Mods/MultiBuilder` into the starter project's `Mods/` folder.
6. Builds `FactoryEditor` in `Development`.
7. Packages the mod with Alpakit automation and uploads the resulting zip artifact.

You can trigger it with a normal push or manually with `workflow_dispatch`.

If the standard GitHub-hosted runner runs out of disk space or time while extracting the custom editor, set `CI_RUNNER` to a Blacksmith Windows runner before falling all the way back to self-hosted infrastructure.

## Current Scope

This first pass hooks `AFGFactoryBuildingHologram` and relies on its replicated zoop fields:
- `mDesiredZoop`
- `mBuildStep`
- `mMaxZoopAmount`

That gives us a low-risk volume-placement prototype for factory-building holograms without trying to generalize spline, belt, pipe, wire, rail, or other multi-step build flows yet.

## Source Layout

- `Mods/MultiBuilder/MultiBuilder.uplugin`
- `Mods/MultiBuilder/Source/MultiBuilder/`

## Notes

- The mode is added in C++ as a descriptor class. If the build gun UI later needs a friendlier localized label than the class display name provides, add a Blueprint child asset for the descriptor and swap the class reference in the hook code.
- The repo does not include starter-project assets, so there are no `.uasset` files here.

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


# Contributing to the Windows port

The [QianNangong fork](https://github.com/QianNangong/ra2-decomp) aims to keep the original player experience while updating the engine and correcting bugs. Submit changes for this port here. The [original reconstruction](https://github.com/gibbo101/ra2-decomp/tree/0a083716e9b68eeb72e203baa6ed2f28aae4c87f) has a separate goal of reproducing a historical executable. Its [VC6 contribution guide](https://github.com/gibbo101/ra2-decomp/blob/0a083716e9b68eeb72e203baa6ed2f28aae4c87f/CONTRIBUTING.md) and comparison reports describe that work.

## Working on the game

1. Follow [the build and test guide](MODERN.md). Keep the Win32 C++17 build on stable VS 2026 v145 and retain the Windows 7 target. Check the generated executable's imports after changing a dependency.
2. Reproduce the issue and document the expected player-visible result. Add a focused check where possible. For changes inspired by another project, link the relevant revision and preserve authorship and licence notices.
3. Keep identical logic shared. Use `Edition::IsRA2()` for documented differences and test the corresponding YR behaviour. Reserve the original resource IDs for RA2, relocating only differing YR templates. Use C++ for game logic. Keep display pixels 32-bit, and distinguish source formats, palette indices and depth or mask data. Exercise layout with a different game resolution and a scaled window.
4. Serialize persistent fields explicitly and use IDs for references. Update `save::Version` when the on-disk layout changes. Update `lan::Revision` when network encoding or simulation behaviour becomes incompatible.
5. Run the relevant tests from [README](README.md). Include the command, what it checked and anything that still needs hardware or another machine. Run both editions when touching shared code. Preserve the user's installation and use only isolated test saves.

Keep commercial assets, executables, extracted game data, personal settings, saves and local build output out of version control. Game code and tooling have different licences. See [the licence notes](README.md#license-and-acknowledgements) and [acknowledgements](ACKNOWLEDGEMENTS.md).

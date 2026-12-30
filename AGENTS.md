# Partiels Agent Guide

Project-specific notes for AI coding agents (Claude, Mistral, Copilot, Codex, ...). Read them before searching the tree or running ad-hoc commands.

## What It Is
- C++20 JUCE audio-analysis application (GUI and CLI) that hosts Vamp plugins and exports results (SDIF, CSV, JSON, CUE, images...).
- Application code in [Source](Source), split by module: Application, Document, Group, Track, Plugin, Misc.
- Vamp plugins distributed with Partiels in [VampPlugins](VampPlugins); resources, presets, translations and test data in [BinaryData](BinaryData).
- Git submodules: [JUCE](JUCE), [Dependencies/vamp-plugin-sdk](Dependencies/vamp-plugin-sdk), [Dependencies/ircam-vamp-extension](Dependencies/ircam-vamp-extension). These are Partiels forks: do not modify them unless explicitly asked.

## Build and Test
All commands below use `build-agent` as the build directory. Do not reuse or delete the developer's existing `build*` directories.
- Configure (Debug is faster to build and test):
  - macOS/Linux: `cmake -B build-agent -G Ninja -DCMAKE_BUILD_TYPE=Debug`
  - Windows: `cmake -B build-agent -G "Visual Studio 17 2022" -A x64`
  - Linux also needs the JUCE system dependencies (see [JUCE/docs/Linux Dependencies.md](JUCE/docs/Linux%20Dependencies.md)).
- Build: `cmake --build build-agent` (add `--config Debug` with multi-config generators such as Xcode or Visual Studio).
- Test: `ctest -C Debug -VV --test-dir build-agent --output-on-failure`.
  - Tests set `VAMP_PATH` themselves; no environment setup is required.
  - `UnitTests` runs `Partiels --unit-tests`; the other tests run CLI exports and compare their output with the expected files in [BinaryData/Tests](BinaryData/Tests).
  - New tests are declared with `add_test` in [CMakeLists.txt](CMakeLists.txt).
  - To check a user interface change visually, set `PARTIELS_TEST_SNAPSHOT_DIRECTORY` to a directory before running `Partiels --unit-tests`: the unit tests then save PNG snapshots of the components they test in it. Use the helpers of [AnlTestSnapshot.h](Source/Misc/AnlTestSnapshot.h) in the unit tests of new components (see `AboutTest` in [AnlApplicationAbout.cpp](Source/Application/AnlApplicationAbout.cpp)).
- Package: `cmake --build build-agent --target package` creates the packages with CPack (DMG and installer package on macOS, Inno Setup and MSI installers on Windows, archive and Debian package on Linux; the Windows installers require Inno Setup and the WiX Toolset v3).
  - Declare the files distributed with the application with `partiels_add_resources` in [CMakeLists.txt](CMakeLists.txt): they are copied next to the binary after each build (in the bundle resources on macOS), so that the tests use them, and installed by the packages.
  - The components installed by each package are selected in [CPackProjectConfig.cmake](BinaryData/Resource/CPackProjectConfig.cmake); the packages are signed by [CPackPostBuild.cmake](BinaryData/Resource/CPackPostBuild.cmake).

## Running the CLI
- Binary location under `build-agent/Partiels_artefacts/Debug/`:
  - macOS: `Partiels.app/Contents/MacOS/Partiels`
  - Linux: `Partiels`
  - Windows: `Partiels.exe`
- Useful sanity checks: `--version`, `--help`, `--plugin-list --format=json`.
- To find the Vamp plugins built with the project, set `VAMP_PATH` to the directories containing `partiels-vamp-plugins` and `vamp-example-plugins` (`build-agent/VampPlugins/Debug:build-agent/Debug`, also with Ninja; use `;` as separator on Windows).
- The GUI cannot be displayed in headless environments.

## Code Conventions
- Formatting is enforced by [.clang-format](.clang-format) (Allman braces, indented namespaces, no space before parentheses): run `cmake --build build-agent --target PartielsApplyFormat` and check with `PartielsCheckFormat`.
- Files are named `Anl<Module><Class>.h/.cpp` (e.g. `Source/Plugin/AnlPluginListScanner.cpp` declares `PluginList::Scanner`).
- Wrap file contents in `ANALYSE_FILE_BEGIN` / `ANALYSE_FILE_END` (see [Source/Misc/AnlBase.h](Source/Misc/AnlBase.h)) and put classes in their module namespace (`Track`, `Group`, `PluginList`, ...).
- Place `const` after the type (`Type const& value`) and prefix members with `m` (`mProcess`).
- Write enumerators with leading commas and wrap the enum in `// clang-format off` / `// clang-format on`, which clang-format cannot produce (see `AgentBackend` in [AnlApplicationNeuralyzerModel.h](Source/Application/AnlApplicationNeuralyzerModel.h)).
- Document public declarations with Doxygen comments (`//! @brief`, `//! @param`, `//! @return`).
- Match the style of the surrounding code rather than introducing new idioms.
- Keep the code used only once where it is used rather than in a dedicated method or helper function (unless it is really long): count the call sites before adding one, and recount after a refactoring. Likewise, a public function should not call another one that redoes the same work (e.g. reading and parsing the same file again).
- Do not include the headers that are already available: the module headers (e.g. [AnlMisc.h](Source/Misc/AnlMisc.h)) bring `JuceHeader.h`, the standard headers of JUCE and of [MiscBasics.h](Source/Misc/MiscBasics.h), nlohmann::json and magic_enum. Only include what they don't provide, such as `<regex>` or a system header (`<sys/stat.h>`).
- Avoid global variables (including static variables shared at namespace or class scope) as much as possible: pass the state through the models (accessors and their attributes) or the directors instead (e.g. an application setting that affects the tracks is propagated by `Document::Director` to a non-saved attribute of the tracks).
- Code must compile without warnings. Strict warning flags are enabled for `Partiels` and `partiels-vamp-plugins` (`juce::juce_recommended_warning_flags`, plus [XcodeSetupWarnings.cmake](BinaryData/Resource/XcodeSetupWarnings.cmake) with Xcode); do not silence warnings with pragmas or flags.

## Translations
- Wrap every user-visible string in `juce::translate`.
- In translated strings, write replaceable tokens (names, indices, etc.) in uppercase, abbreviated when possible (e.g. `FLNAME` for file name), so they stand out as placeholders to substitute.
- Translation keys are extracted automatically when building `Partiels` (target `PartielsExtractTranslationKeys`).
- Update the translation files with the targets `PartielsUpdateTranslationFrench` and `PartielsUpdateTranslationPortuguese`, then report the new keys in [BinaryData/Translations](BinaryData/Translations).
- Check them with the target `PartielsCheckTranslations` (also run by the CI): it fails on missing, obsolete, duplicated or empty translations.
- Never modify [BinaryData/Translations/English.txt](BinaryData/Translations/English.txt): it must stay empty (English is the source locale).

## Architecture Pointers
- Entry point: [Source/Main.cpp](Source/Main.cpp); application setup, CLI ([AnlApplicationCommandLine.cpp](Source/Application/AnlApplicationCommandLine.cpp)) and main window in [Source/Application](Source/Application).
- Document, Group and Track modules model the analysis document, its groups and its tracks (models, directors, editors, exporters).
- Plugin hosting, scanning and the plugin list (including web download) live in [Source/Plugin](Source/Plugin); shared helpers in [Source/Misc](Source/Misc).
- Partiels' own Vamp plugins are implemented in [VampPlugins/AnlVampPlugins.cpp](VampPlugins/AnlVampPlugins.cpp); keep them in sync with the app-side hosting code.
- CI reference (build, test and packaging on Linux, Windows and macOS): [.github/workflows/ci.yml](.github/workflows/ci.yml).

## Website
- User-facing website in [Website](Website) (Astro Starlight, Node ≥ 22.23.4), deployed to GitHub Pages by [website.yml](.github/workflows/website.yml).
- `npm ci` then `npm run dev` (local server) or `npm run build` (output in `Website/dist`), from the `Website` directory.
- The manual and its images are imported from [Docs](Docs) and [BinaryData/Resource](BinaryData/Resource) by [Website/scripts/sync.mjs](Website/scripts/sync.mjs) at each build: edit the sources, not the generated files.
- The latest version of Partiels is fetched from the GitHub releases at build time; the Vamp plugins (list and download links) come from the release of the Partiels Vamp Plugins defined by `PARTIELS_VAMP_PLUGINS_TAG` in [CMakeLists.txt](CMakeLists.txt).
- Keep development-specific content (compilation, CI, code) out of the website, and user-facing content out of the README.
- Only `main` is deployed (or a branch run manually with the `deploy` input); other runs upload the built website as the `Website` artifact, built at the root (`python3 -m http.server -d <artifact directory>`).

## Guardrails
- Only add dependencies whose license is compatible with AGPL-3.
- Keep audio-thread code allocation-free and non-blocking; heavy work belongs on worker threads.
- Do not move the test resources in [BinaryData/Tests](BinaryData/Tests): tests reference them by path.
- Name the branches with a prefix: `fix/*` for corrections, `imp/*` for improvements or `dev/*` for developments (e.g. `fix/website-dependabot`).
- Do not commit, push or rewrite history unless explicitly asked. If asked to write a commit message, follow the existing convention `Module::Class: description` (e.g. `PluginList::Scanner: fix forceRescan in getPlugins()`).

## Checklist Before Handing Over
- Build completes without warnings in the modified files.
- Code formatted (`PartielsCheckFormat` passes).
- New user-visible strings translated in French and Portuguese (`PartielsCheckTranslations` passes).
- `ctest` passes.

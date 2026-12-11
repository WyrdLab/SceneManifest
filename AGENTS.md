# AGENTS.md — SceneManifest

Instructions for coding agents (and people) working in this repository.

## What this is

An Unreal Engine editor plugin that exports a level's objects to JSON and imports JSON to spawn actors: a light
alternative to USD for placement data (`README.md`). Two editor modules: `SceneManifest` (the export, the import,
the toolbar dialog) and `SceneManifestTests` (its automation tests). `ExternalAssets/` holds two standalone Python
scripts for manifest files.

## Build and test

There is no standalone build. The plugin is compiled by the host UE project that holds it. Its home is the
RealisticSensorsTestbed project, which holds this repo at `Plugins/SceneManifest/`; its `AGENTS.md` and `README.md`
give the build command and the test run.

- The automation tests are the `SceneManifest.*` group (`Source/SceneManifestTests/Private/Tests/`). The testbed's
  C++ suite, `Automation RunTests RealisticSensors+Tempo.ROS+SceneManifest`, runs them.
- The public headers (`Source/SceneManifest/Public`) are in the testbed's C++ docs check
  (`tools/lanes/check_cpp_docs.py`).
- The images under `ExternalAssets/images/` and the icon in `Resources/` are plain git files, marked `binary` in
  `.gitattributes`; this repository uses no Git LFS.

## Conventions

- **Pins, not branches.** A host project pins this repo by commit.
- **Commit by path, never `git add -A`:** agents share these trees.
- **One engine user at a time.** Before a build or a test run, check that no editor, UnrealBuildTool, `cl` or
  `link` process is running.
- **Decisions** about how the pieces fit together are testbed ADRs. Cite ADRs by number at the code they bind.
- **Markers at the code line:** `TODO(scope):` planned work · `FIXME:` known bug · `DEBT:` a deliberate shortcut
  (say what the proper version is) · `HACK:` fragile but necessary (say why) · `Ref:` a citation for a formula or
  constant · `NOTE:` a non-obvious truth. Delete the marker in the commit that pays it off.
- **Docstrings:** C++ uses `/** */` with `@param`/`@return` on public API; Python uses NumPy format on public API.
- **Commits:** small and logical; refactors in their own commits.

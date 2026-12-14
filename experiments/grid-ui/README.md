# Linux 5×5 candidate UI

The compatibility development branch builds one engine/UI package for Fcitx 5.1.7 and later. Published v0.2.36 still uses the earlier 5.1.25 build; these source changes do not update an existing Release or installed input method.

## Implementation

- `MIXED_CHEWING_GRID_UI_EXPERIMENT=ON` (default) enables 25-entry mode only under **mixedgridui**. Ordinary Classic UI/Kimpanel keeps compact lists.
- Shift+Down toggles 5×5; Down opens compact candidates. Arrows move by cells, PageUp/PageDown changes pages, Enter confirms without forcing Chinese composition to commit.
- `renderer-5.1.7.patch` targets official commit `8274ece8224c78d338b5773f8a035b2b8eeb80a3`. It creates **libmixedgridui.so** and its own settings file; it does not replace the original Classic UI.
- `mixedgridgeometry.h` arranges measured Pango text into five columns, including partial pages. It uses no Yoga and no `std::format` dependency. Other input methods keep their layout.
- `renderer.patch` / `mixedgridlayout.h` preserve the previous 5.1.25 implementation for reference; they are not used by the new builder.

## Reproducible isolated build

From the repository root, install the usual Fcitx build dependencies (CMake, C++20 compiler, ECM, gettext, json-c, libchewing **0.13.1**, Pango/Cairo, XCB, Wayland and protocol headers). The helper pins Fcitx 5.1.7 and fmt 9.1.0 in the specified directory; it never installs system libraries or restarts Fcitx.

```bash
bash tools/build_fcitx_baseline.sh "$PWD/fcitx-baseline"
cmake -S . -B build-grid -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
  -DCMAKE_PREFIX_PATH="$PWD/fcitx-baseline/prefix" -DMIXED_REQUIRED_FCITX_VERSION=5.1.7 \
  -DCMAKE_SKIP_RPATH=ON -DMIXED_CHEWING_GRID_UI_EXPERIMENT=ON
cmake --build build-grid -j2
LD_LIBRARY_PATH="$PWD/fcitx-baseline/prefix/lib" ctest --test-dir build-grid --output-on-failure
MIXED_FCITX_BASELINE_SDK="$PWD/fcitx-baseline/prefix" \
  bash experiments/grid-ui/build-renderer.sh "$PWD/grid-renderer-work"
python3 tools/package_linux.py --engine-build build-grid --ui-build grid-renderer-work/build --output complete-bundle
```

`build-renderer.sh` can also build its own isolated SDK if the environment variable is omitted. Additional CMake options can follow its build directory. Revision/patch checks refuse unrelated sources. The package records the renderer revision, patch/layout hashes, and actual engine SDK requirement; changing a version string does not make a newer binary compatible.

## Validation and limits

```bash
cmake -S experiments/grid-ui -B build-grid-layout
cmake --build build-grid-layout
ctest --test-dir build-grid-layout --output-on-failure
python3 experiments/grid-ui/test_installer.py
```

The PNG uses dictionary candidates and the same geometry helper as the renderer. It is a headless layout demonstration, **not a live desktop screenshot**. The engine's headless UI double separately checks 25 selection keys, paging, cursor position and retained editing. The real module can also run the same test without opening a desktop window:

```bash
LD_LIBRARY_PATH="$PWD/grid-renderer-work/build/src/lib/fcitx:$PWD/grid-renderer-work/build/src/lib/fcitx-config:$PWD/grid-renderer-work/build/src/lib/fcitx-utils" \
  MIXED_GRID_REAL_UI="$PWD/grid-renderer-work/build/src/ui/classic/libmixedgridui.so" \
  MIXED_GRID_TEST_SDK="$PWD/fcitx-baseline/prefix" \
  ctest --test-dir build-grid -R '^experimental-grid-navigation$' --output-on-failure
```

The explicit SDK path prevents a `/usr`-configured renderer runtime from discovering the build host's newer TestFrontend. The test asserts that the loaded UI has the real configuration object, rather than silently using the UI double.

Actual compositor anchoring, screen bounds, fractional scaling and mouse interaction still require desktop tests. Building against Fcitx 5.1.7 on a newer host is not a complete Ubuntu 24.04 runtime certification: system C++/graphics libraries and libchewing must also be compatible. See [the compatibility report](../../docs/fcitx-5.1.7-compatibility.zh-TW.md).

Install/update remains one `install.sh`; it preserves settings, dictionaries and original files. [Installation and restore](TRIAL.zh-TW.md). PIME remains independent and does not use this Linux renderer.

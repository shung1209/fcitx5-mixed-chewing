# Linux 5×5 candidate UI experiment

Branch: `experiment/linux-candidate-grid`. No release, merge, system installation, UI change or Fcitx restart is performed by this experiment.

## What is implemented

- `MIXED_CHEWING_GRID_UI_EXPERIMENT=ON` enables engine support only when the active Fcitx UI is **mixedgridui**. An ordinary UI, including stock Classic UI or Kimpanel, retains five-entry lists. The option defaults to OFF.
- Shift+Down opens/toggles 25-entry mode; Down opens compact mode. Grid arrows move by cells/rows; Page Up/Down changes pages. Labels are `1234567890abcdefghijklmno`. Confirmation keeps Chinese composition editable.
- `renderer.patch` is an LGPL-compatible patch against official Fcitx 5 revision `373a3ad4983ac07054d6ce3967a59c356af942ec` (5.1.25). It builds **libmixedgridui.so**, a separate UI addon and separate `conf/mixedgridui.conf`; it does not replace libclassicui.so or rewrite Classic UI settings.
- Grid rendering applies only to Mixed Chewing's explicit horizontal, 25-entry candidate list. Other input methods retain their original layout.
- The real Classic UI Yoga nodes are arranged through `mixedgridlayout.h`, preserving its Wayland/X11 positioning, hit testing and theme rendering. The helper is tested with nested Yoga parents, partial pages and return to linear layout.
- Grid labels are shortened for long text. Candidate payloads, original English and the shared C++ decoder/word lists remain unchanged.

## Build and verify

For the experimental engine (use an isolated build/staging folder):

```bash
cmake -S . -B build-grid -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX=/usr -DMIXED_CHEWING_GRID_UI_EXPERIMENT=ON
cmake --build build-grid -j2
ctest --test-dir build-grid --output-on-failure
DESTDIR="$PWD/stage-grid" cmake --install build-grid
```

For the renderer:

```bash
experiments/grid-ui/build-renderer.sh "$PWD/grid-renderer-work"
```

Requires Fcitx 5 build dependencies, including ECM, nlohmann-json, Yoga, Wayland protocol development data, Pango/Cairo and XCB headers. Extra CMake arguments may follow the build directory. Existing sources are revision-checked; unrelated changes are not overwritten. The helper script only builds and stages; it does not install or activate the addon.

For the offline layout test and PNG preview:

```bash
cmake -S experiments/grid-ui -B build-grid-layout
cmake --build build-grid-layout
ctest --test-dir build-grid-layout --output-on-failure
```

The preview is **a headless layout demonstration**, not a screenshot of a live Wayland candidate window. The C++ test uses dictionary candidates and the same Yoga helper that the renderer patch uses.

## Runtime status

The experimental addon has been compiled with both X11 and Wayland code. Engine tests use a **headless UI double** named mixedgridui to verify activation, paging, 25 selection keys, mixed/Chinese paths and retained editing. This proves event/data handling, not real compositor behavior.

Actual KDE Wayland anchoring, screen bounds, scaling, mouse selection and accessibility still need an isolated desktop test. PIME's five-column UI also needs WinBoat visual verification. Do not treat either automated suite as that verification.

Fcitx supports explicit `--ui=mixedgridui`, but the experiment has deliberately not activated it in the user's session. System addon installation and switching away from Kimpanel/Classic UI are separate manual test steps. The trial installer backs up the existing engine and provides a restore script. See [試裝與還原](TRIAL.zh-TW.md).

PIME remains on `feature/pime-extension`. Only UI handling differs; this experiment does not introduce a second decoding/ranking algorithm.

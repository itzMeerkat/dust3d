# Dust3D, Marmota's edition
> This is a fork of huxingyi/dust3d, adding new features to fit my own needs and might be helpful to others.

Dust3D is a cross-platform 3D modeling software that makes it easy to create 3D models for video games, 3D printing, and more. It features built-in rigging, procedural animation and UV unwrapping, with export to GLB and FBX formats.

For more information, visit [dust3d.org](https://dust3d.org/).

## Getting Started

These instructions will get you a copy of Dust3D up and running on your local machine for development and testing purposes.

### Prerequisites

- Qt 6 (recommended) or Qt 5, with the following modules: qtbase, qtsvg, qtmultimedia
- C++ compiler with C++17 support

#### Windows

1. Download and install the `Qt Online Installer`
2. Run the installer and choose the Qt 6 archives you want to install (required: qtbase, qtsvg, qtmultimedia)
3. Install Visual Studio 2022

#### macOS

1. Install Qt via Homebrew: `brew install qt`
2. Install Xcode Command Line Tools: `xcode-select --install`

#### Linux

1. Install Qt 6 using your distribution's package manager:
   - Ubuntu/Debian: `sudo apt install qt6-base-dev qt6-svg-dev qt6-multimedia-dev libgl-dev`
   - Fedora: `sudo dnf install qt6-qtbase-devel qt6-qtsvg-devel qt6-qtmultimedia-devel`

### Building

1. Clone the repository
```
git clone https://github.com/huxingyi/dust3d.git
```

2. Build using qmake

#### Windows

1. Open the Qt Creator IDE
2. Select "Open Project" from the File menu
3. Navigate to the project directory `dust3d/application` and open the `.pro` file
4. Select the desired build configuration (e.g. Debug or Release) from the dropdown menu at the bottom left of the window
5. Click the "Run" button to build and run the project

#### macOS / Linux

1. Change to the project directory `dust3d/application`
2. Run `qmake` to generate a Makefile
3. Build the project using `make`

### Releasing

1. Make sure all changes are merged to master branch including CHANGELOGS update
2. Run `git tag <version>` (e.g. `git tag 1.1.0`)
3. Run `git push origin <version>`
4. Wait for Actions/release to finish and download all the Artifacts
5. Go to `Tags/<version>` and create release from tag
6. Title the release as `<version>`
7. Copy description from CHANGELOGS
8. Drag the Artifacts to binaries: `Dust3D-win32-x86_64.zip`, `Dust3D-x86_64.AppImage`, `Dust3D.dmg`
9. Publish release

## Marmota's change

This fork extends Dust3D's tube-and-cut-face low-poly workflow with modeling, mesh generation, viewport, and UI improvements:

### Modeling & Mesh Generation
- **Dedicated Cut Face Workspace & Presets**: Isolated 2D Cut Face editing tab (`Cut Faces`) with preset polygon shapes (Triangle, Quad, Hexagon, Octagon), optional X-mirror symmetry with axis guides and snapping, and custom Cut Face thumbnails in Part properties.
- **Per-Node Cross-Section Morphing & Controls**: Per-node `cutFace`, `cutRotation` (editable via 2D rotation handle or `Shift+Wheel`), `deformWidth`, and `deformThickness`, with perimeter-resampled morphing along tubes (`TubeMeshBuilder`).
- **Bishop Frame & Symmetric Bisectors**: Parallel-transport Bishop frames and symmetric angle-bisector tangents in `TubeMeshBuilder` for twist-free sweeping across bends.
- **Post-Boolean Mirror Symmetry**: Symmetric half-to-whole post-boolean mirroring (`MeshGenerator`) with symmetry-axis guides and non-editable mirror previews in the 2D viewports (decoupled from magnetic axis snapping).
- **Opt-In Corner Bevel (`Corner bevel`)**: Part-level option grouped with `Extra rings` that applies an inscribed circular-arc corner bevel with inner-half hinge compression to reduce self-intersection at sharp bends while keeping existing `.ds3` files backward-compatible.
- **Low-Poly Topology Toggles**: Part-level `Extra rings` (`interpolated`) and `Open ends` (`capsOpen`) options.

### Viewport & UI Overhaul
- **Fixed 2×2 Quad-Viewport & Single-Viewport Switcher**: Dedicated `Front (XY)` (red), `Side (ZY)` (green), `Top (XZ)` (blue), and permanent `3D View` quadrants with active-viewport highlighting, cross-viewport selection sync, 2D zoom (`Wheel` / `Alt+Wheel`), pan (`Middle-Drag` / `Alt+Drag`), reset (`Home`), `Tab` to maximize/restore any viewport, and top-bar `Quad` / `Front` / `Side` / `Top` / `3D` layout switcher buttons to focus any single viewport.
- **Simplified 3D Viewport Controls**: Removed 3D orbit presets from the top toolbar and added a single `Reset 3D View` button directly in the 3D viewport header bar.
- **Infinite Reference Grid & Turnaround Background**: Lightened the 2D viewport background (`#303030`), hid the fixed reference-image canvas rectangle when no turnaround image is loaded, and added an infinite, zoom-adaptive orthographic reference grid with color-coded primary axes across Front, Side, Top, and Cut Face views.
- **Blender-Style Grid Snapping (`Snap to Grid`)**: Independent grid snapping toggle (`Shift+Tab`, top toolbar `Snap` button, `View -> Snap to Grid`, and hold `Ctrl` while adding or dragging nodes to temporarily invert), completely decoupled from part mirroring.
- **Blender-Style Left Tool Shelf**: Moved `Add` / `Select` mode switching and axis locks into the left tool shelf, removed `Auto-Rotate`, and updated `ToolbarButton` to render crisp HiDPI aspect-ratio-preserved SVG icons via `QSvgRenderer`.
- **Adaptive Unified Right Sidebar**: Consolidated `Parts` (Grid / Outliner tree view), `Cut Faces`, `Bones`, `Anim`, and the persistent `Properties` inspector (`InspectorWidget`) into a collapsible sidebar (`320px` safe minimum width) with zero horizontal scrollbars, wrapping `FlowLayout` tool rows, scrollable `Bones` tab, and a freely resizable vertical splitter between the upper tabs and `Properties`.

### Mobile & Localization Preparation
- **Android Build Support**: Added `application/android/AndroidManifest.xml` and Android/OpenGL ES adaptations in `application/application.pro` and rendering widgets.
- **Touch-Friendly Ergonomics**: Enlarged buttons, slider handles, checkboxes, and menus (`Theme`), and enabled `QScroller::TouchGesture` kinetic scrolling across sidebar lists, trees, and inspector panels.
- **Localization Support (Simplified Chinese)**: Integrated Qt `QTranslator` localization with embedded Simplified Chinese (`application/translations/dust3d_zh_CN.ts` / `.qm`), system-locale auto-detection, and a `View -> Language` selector persisted in `Preferences`.

## License

Dust3D is licensed under the MIT License - see the [LICENSE](https://github.com/huxingyi/dust3d/blob/master/LICENSE) file for details.

<!-- Sponsors begin -->
## Sponsors  

<a href="https://github.com/aytimothy" title="aytimothy (Timothy)" target=_blank><image src="https://avatars.githubusercontent.com/u/7418834?v=4" alt="@aytimothy" width="35" height="35" style="border-radius: 17px;" /></a>

 _The list shown represent active sponsors on GitHub and a full list can be viewed at [SUPPORTERS](https://github.com/huxingyi/dust3d/blob/master/SUPPORTERS)._
<!-- Sponsors end -->

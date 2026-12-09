# Dust3D Development Guide

## Project Overview
Dust3D is a cross-platform C++17 / Qt 6 3D modeling application built around a tube-and-cut-face modeling paradigm:
`Document` (Qt model/controller) -> `dust3d::Snapshot` (serializable state) -> `dust3d::MeshGenerator` -> `dust3d::TubeMeshBuilder` / `dust3d::MeshCombiner`.

## Directory & Layer Architecture
Keep the pure C++ core strictly decoupled from Qt:
- `dust3d/base/`: Pure C++ core types (`cut_face.*`, `part_target.*`, `snapshot.h`, `snapshot_xml.*`, `ds3_file.*`, `uuid.*`, `vector2.h`, `vector3.*`, `quaternion.h`, `matrix4x4.h`). **Must NOT depend on Qt.**
- `dust3d/mesh/`: Pure C++ geometry and mesh generation (`mesh_generator.*`, `tube_mesh_builder.*`, `mesh_node.h`, `base_normal.*`, `mesh_combiner.*`, `solid_mesh.*`). **Must NOT depend on Qt.**
- `dust3d/uv/`, `dust3d/rig/`, `dust3d/animation/`: Pure C++ UV unwrapping/packing, auto-rigging, and procedural animation. **Must NOT depend on Qt.**
- `application/sources/`: Qt 6 GUI, `Document` model/controller (`document.h`, `document.cc`, `document_node.cc`, `document_part.cc`, `document_component.cc`, `document_edge.cc`), 2D skeleton canvas (`skeleton_graphics_widget.*`), parts/components management (`part_manage_widget.*`, `component_list_model.*`, `component_property_widget.*`), 3D OpenGL preview (`model_widget.*`), and worker/thread wrappers (`mesh_generator.h/.cc`, `rig_generator_worker.h`, etc.).

## Build & File Registration Rules
- **Build system**: qmake (`application/application.pro`).
- **New files**: Every newly added `.h` or `.cc` file **MUST** be registered under `HEADERS +=` / `SOURCES +=` in `application/application.pro`.
- **Local Windows toolchain**: Qt 6.12.1 (`C:\Qt\6.12.1\msvc2022_64\bin`) + Visual Studio 2022 Community MSVC (`vcvars64.bat`) + `jom.exe` (`C:\Qt\Tools\QtCreator\bin\jom\`). Pre-existing Qt Creator build directories live under `application/build/` (ignored via `.gitignore`).

## Coding Style & Conventions
- **Formatting**: C++17 following root `.clang-format` (WebKit-based, 4-space indentation, `PointerAlignment: Left`, `ColumnLimit: 0`, LF line endings).
- **`.ds3` Backward Compatibility**: Any new `Snapshot` XML attributes on nodes, parts, or components must default cleanly when absent so existing `.ds3` files load identically.
- **Undo/Redo & Incremental Rebuild**: User-initiated document mutations must call `Document::saveSnapshot()` for undo/redo history and mark affected parts/components `dirty` so incremental mesh regeneration updates the 3D preview.

## Workspace Skills
Load the relevant skill under `.agents/skills/` before working in these areas:
- `dust3d-build-and-test`: Building with qmake/MSVC on Windows, formatting with `clang-format`, and headless CLI `.glb` export verification.
- `dust3d-modeling-architecture`: Detailed map of the `Document` / `Snapshot` / `CutFace` / `TubeMeshBuilder` / UI architecture.

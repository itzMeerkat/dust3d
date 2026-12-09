---
name: dust3d-modeling-architecture
description: >-
  Use this skill when modifying Dust3D's modeling data structures, Cut Face
  system, Tube mesh builder, canvas editing, or Parts/Component property UI.
---

# Dust3D Modeling Architecture

## 1. Data Model & Serialization
- **Document & Entities**: `application/sources/document.h`, `document.cc`, `document_node.cc`, `document_part.cc`, `document_component.cc`, `document_edge.cc`
  - `Document::Node`: position (`m_x`, `m_y`, `m_z`), `radius`, `cutRotation`, `cutFace`, `cutFaceLinkedId`, `hasCutFaceSettings`, `deformWidth`, `deformThickness`, `edgeIds`.
  - `Document::Part`: `target` (`dust3d::PartTarget`), `xMirrored`, `cutFace`, `cutFaceLinkedId`, `cutRotation`, `deformWidth`, `deformThickness`, `deformUnified`, `rounded`, `chamfered`, `interpolated`, `hard`, `visible`, `locked`, `disabled`, `dirty`.
  - `Document::Component`: hierarchical tree via `childrenIds`, `parentId`, `linkToPartId`, `combineMode`, `previewPixmap`, `previewImage`.
- **Snapshot & `.ds3` Persistence**:
  - `Document::toSnapshot()` / `Document::fromSnapshot()` in `application/sources/document.cc` serialize between `Document` objects and `dust3d::Snapshot` (`dust3d/base/snapshot.h`, `dust3d/base/snapshot_xml.cc`, `dust3d/base/ds3_file.cc`).

## 2. Cut Face System
- **Core Geometry**: `dust3d/base/cut_face.h`, `dust3d/base/cut_face.cc`
  - `CutFace` enum (`Quad`, `Pentagon`, `Hexagon`, `Triangle`, `UserDefined`).
  - `CutFaceToPoints()`, `normalizeCutFacePoints()`, `cutFacePointsFromNodes()`, `correctFlippedNormal()`.
- **Part Role**: `dust3d/base/part_target.h`, `dust3d/base/part_target.cc` (`PartTarget::CutFace`).
- **Mesh Lookup & Dirty Tracking**: `dust3d/mesh/mesh_generator.cc`
  - `MeshGenerator::cutFaceStringToCutTemplate()` builds 2D cross-section polygons from either preset `CutFace` names or linked `PartTarget::CutFace` part nodes/edges.
  - `MeshGenerator::checkIsPartDirty()` marks a model part dirty when its linked `cutFace` part or node-level `cutFace` part is dirty.
- **UI Discovery**: `Document::collectCutFaceList()` in `application/sources/document.cc`.

## 3. Mesh Generation Pipeline
- **Orchestration**: `dust3d/mesh/mesh_generator.h`, `dust3d/mesh/mesh_generator.cc`
  - `preprocessMirror()`: clones parts with `xMirrored = true` into synthetic parts with `__mirrorFromPartId` and mirrored nodes (`__mirrorFromNodeId`).
  - `fetchPartOrderedNodes()`: orders a part's nodes/edges into `std::vector<MeshNode>` (with `isCircle` detection).
  - `collectPartMesh()`: generates meshes by `PartTarget` (`Model` -> `TubeMeshBuilder`, `CutFace` -> `cutFaceTemplate` preview, `ImportedModel` -> `SpineDeformer`, etc.).
- **Tube Builder**:
  - `dust3d/mesh/mesh_node.h`: `MeshNode` (`origin`, `radius`, `sourceId`, `deformWidth`, `deformThickness`).
  - `dust3d/mesh/tube_mesh_builder.h`, `dust3d/mesh/tube_mesh_builder.cc`: `BuildParameters`, `turnSingleNodeToTube()`, `applyInterpolation()`, `applyRoundEnd()`, `buildNodePositionAndDirections()`, `buildCutFaceVertices()`.

## 4. UI & Canvas
- **Main Window & Docks**: `application/sources/document_window.h`, `application/sources/document_window.cc` (owns `PartManageWidget`, `BoneManageWidget`, `AnimationManageWidget` docks, `SkeletonGraphicsWidget`, `ModelWidget`, shortcuts).
- **2D Profile Canvas**: `application/sources/skeleton_graphics_widget.h`, `application/sources/skeleton_graphics_widget.cc` (Main/Side profile view, `SkeletonGraphicsNodeItem`, `SkeletonGraphicsEdgeItem`, selection, right-click `showContextMenu()`).
- **Parts & Hierarchy**: `application/sources/part_manage_widget.h`, `application/sources/part_manage_widget.cc`, `application/sources/component_list_model.h`, `application/sources/component_list_model.cc` (list/grid view, breadcrumb navigation, badge rendering for `PartTarget::CutFace`, etc.).
- **Property Popup**: `application/sources/component_property_widget.h`, `application/sources/component_property_widget.cc` (displays `Part Role`, `Deform`, `Cut Face` selector, `Rotation`, etc.).

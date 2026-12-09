---
name: dust3d-build-and-test
description: >-
  Use this skill when building Dust3D on Windows with Qt 6 and MSVC, adding new
  source files to application.pro, running clang-format, or verifying mesh
  generation via headless CLI export.
---

# Dust3D Build and Test Workflow

## Adding or Removing Source Files
1. Edit `application/application.pro` and add or remove the file under `HEADERS +=` or `SOURCES +=` (paths are relative to `application/`, e.g. `sources/foo.cc` or `../dust3d/mesh/bar.cc`).
2. Keep `dust3d/` free of Qt headers and Qt types; Qt dependencies belong in `application/sources/`.

## Building on Windows (Qt 6.12.1 + MSVC 2022)
Existing Qt Creator build folders are located under `application/build/` (for example `application/build/Desktop_Qt_6_12_1_MSVC2022_64bit_Release` and `..._Debug`).

Note: Accessing `C:\Qt` or `C:\Program Files\Microsoft Visual Studio` may require running commands outside the sandbox (`BypassSandbox: true`).

1. Initialize the MSVC 64-bit environment:
   `"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"`
2. From the target build folder (e.g., `application\build\Desktop_Qt_6_12_1_MSVC2022_64bit_Release`), regenerate Makefiles when `.pro` or headers with `Q_OBJECT` change:
   `C:\Qt\6.12.1\msvc2022_64\bin\qmake.exe ..\..\application.pro`
3. Build with `jom.exe` (or `nmake`):
   `C:\Qt\Tools\QtCreator\bin\jom\jom.exe -f Makefile.Release` (or `Makefile.Debug`).
4. The resulting binary is placed at `release\dust3d.exe` (or `debug\dust3d.exe`).

## Code Formatting
Match `ci/lint.sh` and the root `.clang-format` on modified `.h` and `.cc` files:
```powershell
clang-format -style=file -i <modified-files>
```

## Verification & Headless Testing
- **Headless CLI Export**: Verify mesh generation and export end-to-end without GUI interaction (pattern from `ci/test_models.py`):
  ```powershell
  .\dust3d.exe <input.ds3> -o <output.glb>
  ```
- Confirm exit code `0` and that `<output.glb>` is generated cleanly.
- If testing `.ds3` backward compatibility, test exporting both an existing standard `.ds3` model and a model exercising the new attributes.

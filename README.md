# Paydex LUT Editor

A modding tool for Helldivers 2 that allows you to edit Look-Up Tables (LUTs) to change the appearance of in-game armor and other assets.

---

## Features

* **Semantics-based LUT Editing**: Edit LUT values with both a list of options or a dynamic grid view.
* **File Support**: Load **OpenEXR (.exr)**, common **DDS**, **PNG**, **JPEG**, **BMP**, **TIFF**, and **TGA** textures; save EXR/DDS and export PNG/TGA.
* **Quick Save**: Save supported EXR files and compatible DDS files in place with **Ctrl + S**; decoded images and DDS files with unsupported source encodings require export to a converted copy.
* **Drag and Drop**: Drag and drop a supported texture file into the application to load it.
* **Undo/Redo**: Revert or re-apply changes with the undo/redo system using **Ctrl + Z** and **Ctrl + Shift + Z**.
* **Bulk Conversion**: Convert all `.exr` files in a folder to `.dds` or vice versa.
* **Visual Aid**: The separate Pixel Grid window gives a visual representation of the LUT and allows for rectangular/individual pixel selection with copy/paste functionality.
* **Row Presets**: Save and apply row data across different LUTs.
* **Mappings**: The tool supports the three most common LUT types, including `Material`, `Secondary Cape`, and `Pattern`. (We need more research on these mappings. Got info? Let us know!)
* **Debug LUT**: You can use the debug LUT when externally editing via Blender in order to apply a bunch of rainbow vomit to your model to determine where each LUT row will apply.
* **Scratch Pixel**: Use this to find the exact right color you want, then apply it to the grid however you'd like.
* **Loose Mod Asset Browser**: Scan an extracted mod folder recursively, filter its supported LUT textures, and open them in the editor without navigating each file individually. Keep edits and undo/redo history for multiple mod textures while switching between them, then export a complete edited copy of the extracted mod.
* **Texture-Sized Editing**: Zoom and scroll large images, get a downsampled overview, and edit an individual selected texel without building a LUT control for every pixel.
* **Texture Transforms**: Flip large textures horizontally or vertically, with both operations supported by undo and redo without duplicating the full image in memory.
* **Native Image I/O**: Open PNG, JPEG, BMP, and TIFF textures using Windows Imaging Component; decode common uncompressed and RLE TGA images directly; export edited pixels to PNG or uncompressed 32-bit TGA without installing a separate image editor.

---

## Standalone Modding Scope

The Mod Asset Browser currently works with **extracted folders** and opens `.exr`, `.png`, `.jpg`, `.jpeg`, `.bmp`, `.tif`, `.tiff`, `.tga`, and common `.dds` textures. Edits and undo/redo history for multiple mod textures are retained in memory while switching between assets in the same editor session; export them before closing the app to keep them. Its **Export Current Asset Copy** action writes to a separate folder and keeps the original relative path; JPEG/BMP/TIFF images are exported as PNG. **Export Edited Mod Folder Copy** copies the entire extracted mod into a new `<mod>-edited` folder under a chosen parent folder, then writes all edited textures from that mod session into the copy. The source folder is never overwritten; existing output folders, overlapping source/output paths, symbolic links, and unsupported filesystem entries are rejected. JPEG/BMP/TIFF images are converted to PNG in the exported copy, and a conversion is rejected if its output would collide with an existing PNG asset. TGA input includes uncompressed and RLE true-color (24/32-bit) and grayscale (8-bit) images; color-mapped and interleaved TGA files are not supported. TGA export writes uncompressed 32-bit BGRA and converts channels to 8-bit values. DDS input includes DX10 RGBA/BGRA, BC1–BC5, legacy DXT1/DXT3/DXT5, and masked 16/24/32-bit RGB formats. BC6/BC7, texture arrays, and cubemaps are not supported. Windows Imaging Component reads the first frame of multi-frame images. Images are limited to 16,777,216 pixels. DDS export writes DX10 `R32G32B32A32_FLOAT`; it does not preserve source compression, mipmaps, or other DDS metadata. To avoid silently replacing a compressed DDS with a different encoding, Ctrl+S is disabled for DDS files whose encoding cannot be preserved; use **Export as DDS** to create a converted copy.

This release does **not** yet read or write Helldivers 2 archive data, edit meshes/material packages, or create/export animations and gestures. The [community SDK](https://github.com/Estecsky/HD2SDK-CommunityEdition) reads Stingray TOC data with companion `.gpu_resources` and `.stream` files; this is not a generic ZIP-style `.pak` format. Native parsing/writing of those archives and a verified animation pipeline are future work, not capabilities of this editor today.

---

## Installing

Grab the latest versions from the Releases section and open the .exe file.

---

## Building the Project

This project uses **CMake** for its build system.

### Prerequisites

* A C++17 compliant compiler
* CMake
* OpenEXR library
* SDL2 library
* OpenGL library
* cpr
* nlohmann/json library

### Build Steps (Windows)

1.  Clone the repository and its submodules (if any).
2.  Navigate to the project root in your terminal.
3.  Run CMake to configure the build. You may need to specify the path to your vcpkg toolchain file if you are using it.
    ```
    & cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows-static
    ```
4.  Build the project.
    ```
    & cmake --build . --config Release
    ```
    This will create the executable `paydex-lut-editor` in your `build` directory.

---

## Other Stuff

### Command Line
You can launch the application with a supported `.exr`, `.dds`, `.png`, `.jpg`, `.jpeg`, `.bmp`, `.tif`, `.tiff`, or `.tga` path as a command-line argument to load it at startup. This also supports Blender's "Open in External Editor" workflow for LUTs.

### Mappings
The text that shows up in the editor is controlled by JSON mapping files. These files map, for example, pixel 1 in each row to be a color picker as that column controls color. Each pixel is individually mapped. Please let us know about new information you uncover and we'll officially add it!
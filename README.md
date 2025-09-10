# Paydex LUT Editor

A modding tool for Helldivers 2 that allows you to edit Look-Up Tables (LUTs) to change the appearance of in-game armor and other assets.

---

## Features

* **Semantics-based LUT Editing**: Edit LUT values with both a list of options or a dynamic grid view.
* **File Support**: Load and save files in both **OpenEXR (.exr)** and **DirectDraw Surface (.dds)** formats.
* **Quick Save**: Instantly save your changes to the original file by pressing **Ctrl + S**.
* **Drag and Drop**: Drag and drop an `.exr` or `.dds` file into the application to load it.
* **Undo/Redo**: Revert or re-apply changes with the undo/redo system using **Ctrl + Z** and **Ctrl + Shift + Z**.
* **Bulk Conversion**: Convert all `.exr` files in a folder to `.dds` or vice versa.
* **Visual Aid**: The separate Pixel Grid window gives a visual representation of the LUT and allows for rectangular/individual pixel selection with copy/paste functionality.
* **Row Presets**: Save and apply row data across different LUTs.
* **Mappings**: The tool supports the three most common LUT types, including `Material`, `Secondary Cape`, and `Pattern`. (We need more research on these mappings. Got info? Let us know!)
* **Debug LUT**: You can use the debug LUT when externally editing via Blender in order to apply a bunch of rainbow vomit to your model to determine where each LUT row will apply.

---

## Installing

Grab the latest versions from the Releases section, extract, then open the .exe file.

---

## Building the Project

This project uses **CMake** for its build system.

### Prerequisites

* A C++17 compliant compiler
* CMake
* OpenEXR library
* SDL2 library
* OpenGL library
* nlohmann/json library

### Build Steps

1.  Clone the repository and its submodules (if any).
2.  Navigate to the project root in your terminal.
3.  Run CMake to configure the build. You may need to specify the path to your vcpkg toolchain file if you are using it.
    ```bash
    cmake -S . -B build
    ```
4.  Build the project.
    ```bash
    cmake --build build
    ```
    This will create the executable `paydex-lut-editor` in your `build` directory.
5.  Add the files "debugshine.exr", "debugshine.json", and the three "mappings_YxZ.json" files to the build directory.

---

## Other Usage

### Command Line
You can launch the application by providing an optional path to an `.exr` file as a command-line argument to automatically load it. This means you can use Blender's "Open in External Editor" feature for LUTs.

### Edit Mappings
The text that shows up in the editor is controlled by JSON mapping files. These files map, for example, pixel 1 in each row to be a color picker as that column controls color. Each pixel is individually mapped. You may change the files in your installation of Paydex if you do uncover new information that we didn't know while making this. Please let us know about it and we'll officially add it!
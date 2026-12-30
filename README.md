# Gorgon Library 4.4

Gorgon is a cross-platform framework for games and visual applications. It provides a powerful, flexible, and easy to use set of tools for creating games, GUI, computer graphics and image processing applications. Gorgon abstracts OS, graphics, audio, and input handling natively on Windows and Linux. It has a built-in programming language called GScript which has a similar syntax to Basic/Fortran.

## Modules

* **Core & Application Lifecycle** (Main engine loop, Scene system & scene management, Layer system for drawing/input, Event & ConsumableEvent dispatcher, high-resolution Time, Configuration, Logging)
* **Extensive examples**: Teaching oriented examples in `Examples/Basic` folder. Ready to use templates, UI examples as well as some simple game examples exist in `Examples` folder. All projects in this folder are ready to be copied and compiled separately, you may use `Examples/UI/Application/2-ProjectBootstrapper` to copy and rename examples automatically. Although less documented, manual tests can also be used as examples, they are located in `Testing/Source/Manual` folder.
* **UI & Widgets** (Retained-mode UI framework, layout organizers [Flow, List], template-driven styling with composer, STL-like typed widgets [e.g. `List<T>`, `Inputbox<T>`], core controls [Button, Checkbox, Textbox, MarkdownLabel, Panel, Tab panel, ColorPicker, Scrollbars], ready-to-use standard dialog boxes, custom DialogWindow, and built-in tooltip system)
* **2D Grid System** (Templated `Grid<T>`, non-owning `GridView` slices/rows/columns/transposed views, `GridSelection`/`RowSelection`/`ColumnSelection`. Set operations & cross-grid rebinding, `GridTraits`, 4/8-way square & 6-way hexagonal connectivity, autotiling `NeighborMask`, flood fill, distance circles, 360°/cone FoV `VisibleCells`, Minimal/Dense `RayCast`, weighted A* `FindPath`, Dijkstra `ReachableCells`, sliding/gravity shifts, element-wise & bool operators, `Image`/`Bitmap` interop, Serialization support)
* **Window Management** (Cross-platform native windowing for Windows & Linux/X11, multi-monitor enumeration, clipboard management, native drag-and-drop)
* **Graphics & Rendering** (Vulkan and OpenGL rendering abstractions, 2D layers & transformations, FrameBuffer & shaders, textures, bitmap blending)
* **CGI & Vector Graphics** (Computer generated images, lines, circles, Bézier curves, polylines, polygons & path fills, color models & representations)
* **Image Processing & Formats** (Software image transformations, scaling/interpolation, convolution, image encoding/decoding for PNG, JPEG, LZMA)
* **Input & Shortcuts** (Keyboard & mouse event handling, modifier tracking, KeyRepeater, customizable Shortcut manager with multi-key chords and color bindings)
* **RGB Hardware Lighting Support** (Backend-agnostic RGB integration for keyboards, LED strips, and single LEDs with capability queries and OpenRGB backend; custom effects [fade, pulse, blink, explosion, swipe, reactive], progressbars, shortcut action-key highlighting)
* **Animation System** (Governors, Controllers, Timers, Bitmap and non-bitmap animations and timeline progress tracking)
* **Audio & Sound** (Multi-channel sound playback, 3D spatial audio environment, Governor integration streaming audio controllers, built-in Synthesizer with Gorgon Music Macro [GMM] language & tool, PulseAudio and WASAPI backends, format loaders for WAV, OGG Vorbis, FLAC)
* **Scripting Engine (GScript)** (Embedded language compiler & virtual machine, AST & intermediate bytecode generation, runtime scopes, reflection & C++ binding)
* **Containers & Math** (Geometry primitives [Points, Sizes, Rectangles, Bounds], Transformation matrix, Collection, Hashmap, basic_Image, math utilities)
* **Filesystem & I/O** (Cross-platform file & directory abstraction, memory streams, URI parsing, JSON serialization with automatic resource loading)
* **Network** (Async HTTP client, get/post support, automatic cookie handling, direct resource loading)
* **Resource Management** (Packaged binary resource files, embedded fonts & FreeType text rendering, animation, Grid, image assets, sound, blob and data tables)

## Requirements

### Compiler (C++17 Support Required)
* **Visual Studio 2022** (Windows): Recommended for modern CMake integration and `cl.exe`.
* **GCC 11+** or **Clang 14+** (Linux).

### Common Required Dependencies
Gorgon uses **vcpkg** on Windows to build purely static libraries, ensuring zero-dependency standalone executables. On Linux, it leverages standard system packages.
* **Graphics:** Selected with the `GraphicsLibrary` CMake option.
  * **Vulkan** (default): Vulkan 1.1+, Vulkan Memory Allocator, and glslc. On Windows, vcpkg installs the Vulkan headers, loader, and shaderc (which provides glslc). The default package and library are named `Gorgon`; consumers use `find_package(Gorgon)` and link `Gorgon::Gorgon`.
  * **OpenGL** (optional): OpenGL 2.1+ (Core), GLEW (Static). Its package and library are named `Gorgon_gl`; consumers use `find_package(Gorgon_gl)` and link `Gorgon::Gorgon_gl`.
* **Formats:** libpng, libjpeg-turbo, zlib, liblzma
* **Utils:** cpptrace (Windows-only for stack traces)

### OS-Specific Requirements
* **Windows:** DirectWrite (System-native for hardware-accelerated font discovery).
* **Linux:** libX11, libXinerama, libXrandr, libXext, libpulse (PulseAudio), FontConfig, pkg-config.

---

## Dependency Installation

### Ubuntu 24.04+ LTS / Debian
```bash
sudo apt-get update && sudo apt-get install build-essential cmake ninja-build pkg-config \
libx11-dev libxinerama-dev libxrandr-dev libxext-dev \
libpng-dev libjpeg-dev zlib1g-dev liblzma-dev \
doxygen libfreetype-dev libpulse-dev libfontconfig1-dev \
flac libflac-dev libogg-dev libvorbis-dev libcurl4-openssl-dev \
libvulkan-dev libvulkan-memory-allocator-dev glslc \
libgl1-mesa-dev libglew-dev
```

### Fedora 40+
```bash
sudo dnf install gcc g++ cmake ninja-build pkgconf-pkg-config \
libX11-devel libXinerama-devel libXrandr-devel libXext-devel \
libpng-devel libjpeg-turbo-devel zlib-devel xz-devel \
doxygen freetype-devel pulseaudio-libs-devel fontconfig-devel \
flac flac-devel libogg-devel libvorbis-devel libcurl-devel \
vulkan-loader-devel vulkan-headers VulkanMemoryAllocator-devel glslc glew-devel
```

Install the `flac` package in addition to the development package on Linux. Gorgon's installed CMake package uses `find_dependency(FLAC)`, and on Fedora and Debian-family systems the FLAC command-line tools may be split out of `flac-devel` or `libflac-dev`.

---

## Windows Development Setup

While Gorgon fully supports the complete Visual Studio 2022 IDE, **Visual Studio Code (VS Code) is highly recommended** for the most streamlined, cross-platform development experience. 

You do not need to install the heavy Visual Studio IDE to compile Gorgon on Windows. You only need the raw Microsoft C++ compiler (`cl.exe`) and VS Code.

### 1. Install the Build Tools
1. Download the **Build Tools for Visual Studio 2022** from the official Microsoft website.
2. Run the installer and select the **Desktop development with C++** workload.
3. Ensure the **MSVC v143 - VS 2022 C++ x64/x86 build tools** and **Windows SDK** are checked on the right-hand side.
4. Click Install.

### 2. Configure VS Code
1. Download and install **Visual Studio Code**.
2. Open the Extensions view (`Ctrl+Shift+X`) and install the following extensions:
   * **C/C++** (by Microsoft)
   * **CMake Tools** (by Microsoft)
   * Clangd (Optional)
3. Open the `Gorgon` source folder in VS Code (`File > Open Folder`).

### 3. Build and Install the Engine
1. When prompted by CMake Tools, select the **Visual Studio Community 2022 Release - amd64** kit (or similar Build Tools kit).
2. Click the Configure Preset area in the bottom status bar and select your desired `CMakePresets.json` configuration (e.g., `Windows Default Build`).
3. **System Installation:** Gorgon includes a built-in target to automatically compile and install both Debug and Release variants simultaneously. In the VS Code terminal, run:
   ```cmd
   cmake --build build/WindowsDefault --target install_sdk
   ```
   *(Note: This command will trigger a Windows UAC prompt. If elevation is cancelled or an install fails, the target reports a non-zero exit status.)*

---

## Linux Setup
On Linux, installation doesn't require an IDE. You can configure, build, and install directly through the terminal. Simply open a terminal in the Gorgon directory and type the following:

1. Configure using the default preset:
   ```bash
   cmake --preset Default
   ```
2. In VS Code, use the regular build presets such as `Default-Debug` or `Default-Release` for day-to-day builds. Do not use the `Linux-Install-SDK` build preset from the VS Code Build command, because its elevated install step may not surface a password prompt reliably inside VS Code.
3. Build and install Gorgon system-wide from a standalone terminal instead (this automatically builds and installs both Release and Debug variants):
   ```bash
   cmake --build build/Default --target install_sdk
   ```
   *(Note: This target automatically handles privilege elevation. Run it from a normal terminal so the password prompt can be displayed correctly while files are copied to `/usr/local`.)*

### Building the OpenGL Variant (`Gorgon_gl`)
Vulkan is the default graphics backend (`Gorgon`). To build and install the OpenGL variant (`Gorgon_gl`) alongside it, pass `-DGraphicsLibrary=OpenGL` when configuring:
```bash
cmake --preset Default -DGraphicsLibrary=OpenGL
cmake --build build/Default --target install_sdk
```

### Documentation
Generating documentation requires Doxygen. Upon installation, a shortcut is automatically generated:
* **Windows:** Look for the "Gorgon Documentation" shortcut on your Desktop.
* **Linux:** Found in your Application Menu under **Development > Gorgon Documentation**.

---

## Getting Started

### CMake Project Setup & Switching Backends
In your application's `CMakeLists.txt`, choose the backend via the package and target name:
```cmake
# Vulkan (default)
find_package(Gorgon REQUIRED)
target_link_libraries(${PROJECT_NAME} Gorgon::Gorgon)

# OpenGL
# find_package(Gorgon_gl REQUIRED)
# target_link_libraries(${PROJECT_NAME} Gorgon::Gorgon_gl)
```
If you want to link against a local, uninstalled Gorgon build tree (for example `build/Maintainer` configured with `EXPORT_BUILD_TREE=ON`) instead of the system-wide installation, pass its build directory when configuring your application:
```bash
cmake -B build -DGorgon_gl_DIR=/path/to/Gorgon/build/Maintainer
```

Gorgon completely abstracts platform-specific entry points (like `WinMain` vs `main`). Simply include the entry point header and implement your logic using standard C++ vectors:

```cpp
#include <Gorgon/EntryPoint.h>
#include <Gorgon/Window.h>

int Main(const std::vector<std::string>& args) {
    // Initialize the engine
    Gorgon::Initialize("YourProgramName");

    // Choose your window type Gorgon::Window, Gorgon::UI::Window, and Gorgon::Scene
    Gorgon::Window window({400, 300}, "Your program title");

    // Your program logic here...

    // Terminate the application when the window is closed
    window.DestroyedEvent.Register([&]() {
        window.Quit();
    });

    // This will keep your application running until you call quit
    window.Run();

    return 0;
}
```

Check the `Examples` folder for sample programs. Copy them to your development directories and load them up using VS Code, compile them in the terminal, or use `cmake-gui` to create project files.

---

## File Association (GMM Tool)

The `gmm` tool supports `.gmm` file associations so that double-clicking a `.gmm` file opens it in the GMM player. To register the file association after building:

### Linux
```bash
cmake --build build/Default --target gmm-register-file-association:Debug
```

### Windows
```cmd
cmake --build build/WindowsDefault --target gmm-register-file-association:Debug
```

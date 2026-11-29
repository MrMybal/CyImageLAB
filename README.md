<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">Manual</a><br>
      <a href="https://github.com/MrMybal/CyImageLAB">Repository</a><br><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"><strong>Image forensics</strong></td>
    <td width="300" align="right" valign="top">
      <p><sub>Application and library license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Source version</sub><br><a href="VERSION.md"><strong>0.2.1</strong></a><br>Desktop update</p>
      <p><sub>Desktop targets</sub><br>Windows x64 · Linux x64</p>
    </td>
  </tr>
</table>

# CyImageLab

CyImageLab provides a C++20 image forensics engine and a Windows/Linux workbench. Inspect original bytes and decoded pixels, run individual measurements, and export structured reports. Use the engine in another application or add the optional CyUI viewer and report panels.

[![CyImageLab inspecting an original PNG text block](.CyDocBuild/assets/png-structure.png)](.CyDocBuild/assets/png-structure.png)

*Original PNG bytes in a demonstration file, shown in an earlier workbench layout.*

## What it does

- Explore PNG, JPEG, WebP and GIF blocks and export byte ranges from the original file. Decoder adapters extend the set of readable image formats.
- Inspect JPEG recompression, noise, repeated blocks, frequency spectra, pixel differences and bit planes. View analysis maps alongside the image or as an adjustable overlay.
- Read provenance, metadata, OCR and barcodes with the corresponding optional components. Detector scores and pixel maps support investigation, and the report preserves individual findings and diagnostics.
- Describe a frame and locate visible objects through local models or the **AI vision** dialogue. The desktop app uses CyToolsCore for provider requests and its local MCP server.

The [version notes](VERSION.md) describe this snapshot’s limits. Open `Documentation/Documentation.html` from the checkout for the [English offline manual](Documentation/Documentation.html#/en/overview). Use **Help → User manual** or **F1** from the desktop build.

- [First analysis, with expected results](Documentation/Documentation.html#/en/overview/first-analysis)
- [Compare images and examine details](Documentation/Documentation.html#/en/investigation/compare-reference)
- [Keep a case and choose an export](Documentation/Documentation.html#/en/case-reports/exports)
- [Troubleshooting](Documentation/Documentation.html#/en/troubleshooting)

The complete English and French manual uses CyDoc 0.2.0 and opens directly from local files. Distribute the entire `Documentation` folder with the application.

---

## Installation and build

The installer keeps the product name `CyImageLab`. Windows defaults to `%LOCALAPPDATA%/Programs/CyImageLab`; Linux RUN defaults to `~/.local/opt/CyImageLab`. Setup allows another dedicated writable location. Existing installations retain their recorded path. See [installation locations](Documentation/Documentation.html#/en/troubleshooting/install-location); the DEB uses its fixed package location.

Download the [0.2.1 release](https://github.com/MrMybal/CyImageLAB/releases/tag/v0.2.1). Linux also provides a `.deb`, installed with `sudo apt install ./CyImageLab-0.2.1-linux-x64.deb`. CyInstaller uses GitHub HTTPS/SHA-256 mode without a publisher signature. Online updating requires anonymously readable release assets. For a private repository, use authenticated manual downloads of the offline installer or full portable archive. Existing 0.1.0 Ed25519 installations must follow the [offline migration](Documentation/Documentation.html#/en/troubleshooting/update-migration).

Windows x64: run `CyImageLab-0.2.1-win-x64-setup.exe`, or extract `CyImageLab-0.2.1-win-x64-portable.zip` and open `bin/CyImageLab.exe`.

Linux x64: make `CyImageLab-0.2.1-linux-x64-setup.run` executable and run it, or extract `CyImageLab-0.2.1-linux-x64-portable.zip` and open `bin/CyImageLab`. The Linux build targets Ubuntu 24.04 or a compatible system with glibc 2.39+, SDL2, OpenGL, the Vulkan loader, Zenity and libcurl. A private Python runtime is included; the package's README lists its system dependencies. Portable copies keep settings and cache under `UserData`; their bundled `CyInstallerUpdate` manages updates for that copy.

Build the library with a C++20 compiler and CMake 3.21 or newer. On Windows, run these commands from a Visual Studio developer terminal with Ninja.

```sh
cmake -S . -B out/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/build
ctest --test-dir out/build --output-on-failure
cmake --install out/build --prefix out/install
```

Point the consuming project’s `CMAKE_PREFIX_PATH` at the install directory. Use `CyImageLab::CyImageLab` with `find_package` or `add_subdirectory`.

```cmake
find_package(CyImageLab CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CyImageLab::CyImageLab)
```

- [Build the Windows workbench and configure MCP](app/README.md)
- [Build the Linux workbench](app/README.md#compiler-sous-linux)
- [Install or package the Windows workbench with CyInstaller](app/README.md#installation-windows-avec-cyinstaller)
- [Embed the CyUI panels](ui/README.md)
- [Detailed library reference in French](LIBRARY.fr.md)

---

## License

CyImageLab is distributed under the [MIT License](LICENSE). Model weights are downloaded separately under their own terms. See the [complete component and model notices](THIRD_PARTY_NOTICES.md).

| Component | License | Use |
| --- | --- | --- |
| stb and PicoSHA2 | [MIT](third_party/stb/LICENSE) · [MIT](third_party/picosha2/LICENSE) | Built-in decoding and hashing |
| JSON for Modern C++ | [MIT](third_party/json/LICENSE.MIT) | Structured reports and configuration |
| Meta PDQ | [BSD 3-Clause](third_party/threatexchange/LICENSE) | Perceptual image hashing |
| CyUI and CyToolsCore | [Dependency notices](THIRD_PARTY_NOTICES.md) | Optional desktop interface, providers and MCP |
| CyDoc | [MIT](Documentation/DocData/CyDoc-LICENSE.txt) | Offline manual reader |

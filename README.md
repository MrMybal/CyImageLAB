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
      <p><sub>Source version</sub><br><a href="VERSION.md"><strong>0.1.0</strong></a><br>First release</p>
      <p><sub>Desktop target</sub><br>Windows x64</p>
    </td>
  </tr>
</table>

# CyImageLab

CyImageLab provides a C++20 image forensics engine and a Windows workbench. Inspect original bytes and decoded pixels, run individual measurements, and export structured reports. Use the engine in another application or add the optional CyUI viewer and report panels.

[![CyImageLab inspecting an original PNG text block](.CyDocBuild/assets/png-structure.png)](.CyDocBuild/assets/png-structure.png)

## What it does

- Explore PNG, JPEG, WebP and GIF blocks and export byte ranges from the original file. Decoder adapters extend the set of readable image formats.
- Inspect JPEG recompression, noise, repeated blocks, frequency spectra, pixel differences and bit planes. View analysis maps alongside the image or as an adjustable overlay.
- Read provenance, metadata, OCR and barcodes with the corresponding optional components. Detector scores and pixel maps support investigation, and the report preserves individual findings and diagnostics.
- Describe a frame and locate visible objects through local models or the **AI vision** dialogue. The desktop app uses CyToolsCore for provider requests and its local MCP server.

The [version notes](VERSION.md) describe this snapshot’s limits. Open `Documentation/Documentation.html` from the checkout for the [English offline manual](Documentation/Documentation.html#/en/overview). Use **Help → User manual** or **F1** from the desktop build.

---

## Installation and build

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

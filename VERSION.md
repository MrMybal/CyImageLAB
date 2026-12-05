# CyImageLab 0.2.2

Desktop update for Windows x64 and Linux x64, with the C++20 engine and embeddable CyUI panels. See the [changelog](CHANGELOG.md) for this release and earlier versions.

## Included

- CyMCPSDK 0.8.0 with embedded Code Mode and lazy documentation discovery enabled by default; native paginated result grep.
- File structure and byte-range inspection, manual forensic tools, map overlays and JSON reports.
- A model catalogue with separate verified downloads for local vision, synthetic-image analysis and region or watermark analysis.
- Vision providers through CyToolsCore `0.14.1+vision.2`, annotations in CyUI, and local analysis jobs through MCP.
- An offline CyDoc manual in English and French, accessible from the workbench.
- Native Linux workbench using SDL2/OpenGL, with local tools, image exports, vision providers and MCP.
- CyUI 1.3.0 file inspection and shared local models through CyModelHub.
- Offline installers and autonomous portable copies for Windows/Linux; portable settings and cache stay under `UserData`.
- CyDoc 0.2.0 navigation, tutorials, accessible diagrams and troubleshooting in both languages.

## Limits

Optional formats, GPU measurements, model profiles and external tools depend on the build and deployment. Forensic signals require interpretation. Linux packages target Ubuntu 24.04 / glibc 2.39+ on x64 and require SDL2, OpenGL, the Vulkan loader, Zenity and libcurl; the bundled private Python runtime also uses system libraries listed in the package README. Windows keeps its native codec adapters. Model weights and CyModelHub are installed separately. Report reproducible problems in the [issue tracker](https://github.com/MrMybal/CyImageLAB/issues) with the version, steps and a shareable sample when possible.

CyInstaller 0.1.1 is pinned by `.cyinstaller/engine.lock.json`. Releases use explicit GitHub HTTPS/SHA-256 mode without a publisher signature, with Windows EXE, Linux RUN/DEB and both portable archives. The private repository limits online updates to anonymously accessible assets. Migrate existing Ed25519 installations through a standard uninstall preserving data, followed by the new offline installer.

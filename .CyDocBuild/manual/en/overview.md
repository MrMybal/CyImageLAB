---
id: overview
title: Get started with CyImageLab
description: Understand the workbench, run a first analysis and choose your next investigation.
section: Workspace
order: 0
previous:
next: forensics#file-structure
revision: 4
---

CyImageLab examines an image's original bytes, decoded pixels and provenance. The Windows/Linux workbench brings together automated analyses, individual measurements and a viewer for maps and annotations. The C++20 engine can also be embedded in another application or used through [MCP](doc:integration#mcp).

Start with a file you can examine and a place to save your report. Optional tools and models are needed only for the analyses that use them. At first launch, the configuration assistant shows what is ready; reopen it from **Help**. Keep the complete `Documentation` folder beside the executables to open this manual with **Help → User manual** or **F1**.

Linux packages target Ubuntu 24.04 / glibc 2.39+ on x64. Install the system dependencies listed in the package's `README.md`: SDL2, OpenGL, the Vulkan loader, Zenity, libcurl and the libraries used by the included private Python runtime. The Vulkan loader is required at startup; GPU tools also need a Vulkan driver. Portable copies keep their settings and cache under `UserData` beside the bundled updater.

## Open and analyze an image {#first-analysis}

Goal: inspect one image and save findings you can review later. Use a PNG or JPEG demonstration file; no model download is required for the built-in measurements.

```steps
{"items":[{"title":"Open the original","body":"Start `CyImageLab.exe` on Windows or `CyImageLab` on Linux, choose **Open an image** (Ctrl+O), or drop a file onto the window. For a multi-frame file, choose **View → Frame** before analysis.","result":"**Overview** shows the file, dimensions and SHA-256. If pixels cannot be decoded, the file structure may still be inspected.","troubleshooting":"See [an image has no preview](doc:troubleshooting#image-preview)."},{"title":"Run the selected analyses","body":"Choose the tasks in **Analyses**, then select **Analyze (F5)**. Open **Settings** (Ctrl+,) to check availability when a task needs an optional component.","result":"Overview shows the analysis state, origin information and points of attention grouped by analyzer.","troubleshooting":"See [an analysis is unavailable](doc:troubleshooting#unavailable-analysis)."},{"title":"Examine a finding in context","body":"Click a point of attention or open **Investigation** (Ctrl+2). Select a result, read its interpretation and diagnostics, then use **Image**, **Map** or **Overlay**. Adjust overlay opacity and inspect the value under the pointer.","result":"The selected map and any located findings appear over the decoded frame. The inspector provides findings and fields."},{"title":"Save the result","body":"Export JSON with Ctrl+E, or an illustrated **HTML report** with Ctrl+Shift+E. Save an investigation as `.cycase` with Ctrl+S to keep notes and its journal.","result":"You have a report to share and, if saved, an investigation to continue. See [cases and exports](doc:case-reports#exports) to choose the right format."}]}
```

```diagram
{"type":"flow","title":"From source image to a documented observation","description":"Keep the source file identifiable, examine the measurements in their image context, then save observations and reports.","nodes":[{"id":"open","label":"Open original","x":10,"y":10},{"id":"analyze","label":"Run analyses","x":270,"y":10},{"id":"inspect","label":"Inspect findings","x":270,"y":150},{"id":"save","label":"Save notes and report","x":10,"y":150}],"edges":[{"from":"open","to":"analyze"},{"from":"analyze","to":"inspect"},{"from":"inspect","to":"save"}]}
```

## Find your way around {#workspace}

| Page | Use it to |
| --- | --- |
| **Overview** · Ctrl+1 | Identify the file and read origin information and points of attention. |
| **Investigation** · Ctrl+2 | Select a result, compare its maps and read the inspector. |
| **File structure** · Ctrl+3 | Inspect blocks, checksums and original byte ranges. |
| **Manual tools** · Ctrl+4 | Run a measurement with your own parameters or apply examination filters. |
| **Investigation case** · Ctrl+5 | Keep evidence items, notes and a timestamped journal. |

The viewer supports fit, 1:1 and zoom; the middle mouse button pans. **Compare** offers side by side, a draggable curtain and blinking. Follow the [reference comparison tutorial](doc:investigation#compare-reference) for a repeatable comparison.

## Read the summary {#read-the-summary}

Review provenance and file structure before interpreting pixel-based signals. A valid C2PA manifest can establish what the signer declared. Trust in the signer is a separate field. A missing manifest leaves provenance undetermined. Detector scores, JPEG errors and repeated blocks can help choose areas to inspect. Codec settings, resizing and image content can all affect those measurements.

Compare scores within the same analyzer. DDA and UnivFD values are raw detector scores; they are not calibrated probabilities or a verdict. An unavailable or failed analysis supplies no conclusion about the image. Record the analyzer, settings, observed region and alternative explanations with your notes.

- [Inspect the file and pixels](doc:forensics#file-structure)
- [Describe images and locate objects](doc:vision#send-a-preview)
- [Compare versions and apply examination filters](doc:investigation#compare-reference)
- [Keep an investigation and export reports](doc:case-reports#case-file)
- [Resolve a problem](doc:troubleshooting)
- [Integrate the library or automate with MCP](doc:integration#library)

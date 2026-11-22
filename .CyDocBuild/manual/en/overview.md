---
id: overview
title: Get started with CyImageLab
description: Open an image, run a forensic analysis and export its report.
section: Workspace
order: 0
revision: 1
---

CyImageLab examines image files and pixels. Its Windows workspace combines a summary, individual tools and a viewer for evidence maps and annotations.

## Open and analyze an image {#first-analysis}

1. Open `CyImageLab.exe` and choose **Open an image**, or drop a file in the window.
2. In **Overview and report**, select the analyses to run and choose **Analyze**.
3. Select a result to read the findings, diagnostics and available maps. Use **Image**, **Map** or **Overlay** to inspect the areas in context. The overlay opacity is adjustable.
4. Choose **Export report** to save JSON. Enable **Export map samples** in Settings if you need the numeric values as well as the map dimensions.

**Settings** lists available components and what each unavailable analyzer needs. For a file with multiple frames, select the frame in **View** before analyzing it.

## Read the summary {#read-the-summary}

Review provenance and file structure before interpreting pixel-based signals. A valid C2PA manifest can establish what the signer declared. Trust in the signer is a separate field. A missing manifest leaves provenance undetermined. Detector scores, JPEG errors and repeated blocks can help choose areas to inspect. Codec settings, resizing and image content can all affect those measurements.

- [Inspect the file and pixels](doc:forensics#file-structure)
- [Describe images and locate objects](doc:vision#send-a-preview)
- [Integrate the library or automate with MCP](doc:integration#library)

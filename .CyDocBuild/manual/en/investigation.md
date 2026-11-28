---
id: investigation
title: Compare images and examine details
description: Follow two tutorials to compare a reference and reveal details with examination filters.
section: Workspace
parent: forensics
order: 2
previous: forensics#maps
next: case-reports#case-file
revision: 1
---

## Compare with a reference {#compare-reference}

Goal: locate differences between two versions of an image. Prepare the image to examine and a reference with the same dimensions and alignment. A crop, resize or shift can create differences across the whole frame.

```steps
{"items":[{"title":"Open both versions","body":"Open the image (Ctrl+O), then add its reference (Ctrl+R). Check their dimensions and the selected frame.","result":"The workbench identifies both the source and reference."},{"title":"Compare visually","body":"Open **Investigation** and choose **Compare**. Inspect side by side with synchronized zoom, then try the curtain or blinking view. Use 1:1 to inspect individual pixels.","result":"You can locate an area that differs and describe it in image coordinates.","troubleshooting":"If the images do not line up, prepare aligned inputs before drawing conclusions from a pixel difference."},{"title":"Measure the difference","body":"Choose the pixel difference tool under **Manual tools**, check its parameters and run it. Compare its map with the original in **Overlay**.","result":"The map shows pixel differences. Differences may come from compression, color conversion, resizing or editing; record those alternatives."},{"title":"Keep the observation","body":"Add a note to the evidence item with the reference used, area examined and measurement settings. Export the report when ready.","result":"The [investigation case](doc:case-reports#case-file) preserves your note and journal; the report preserves the exported results."}]}
```

## Reveal detail with examination filters {#examination-filters}

Goal: inspect a faint pattern while retaining the source file for comparison. Open a demonstration image, then choose **Examination filters** in the image processing family of **Manual tools**.

1. Start with a preset or add a filter. For a faint intensity difference, try levels or brightness/contrast; for a color-specific pattern, isolate a channel. The preview and histogram update in the background.
2. Add or adjust one filter at a time. Filters run from top to bottom, so record their order. Compare the result with the original using side by side, curtain or blinking.
3. Keep only the filters that help explain the observation. The interactive preview is limited to 4096 pixels per side; a feature near this scale should be checked at full resolution.
4. Choose **Export processed image (PNG)**. The application recalculates at full resolution and records the chain in the case journal. Keep the processed export separate from the source.

Expected result: an examination image with a documented filter chain. A filter can amplify ordinary texture or compression artifacts; verify the observation against the original and other measurements.

## Use a custom shader {#custom-shader}

**Custom shader** runs a GLSL or HLSL compute shader on the GPU. It requires a Vulkan-enabled build and `glslang` configured in Settings. Start from a supplied template, edit `process(p)` to return the pixel's RGBA color, then compile and run. The helpers `load(p)`, `luma(c)`, `image_width()` and `image_height()` are provided.

A line such as `// @param gain 0 10 1` creates a slider; changing it reruns the shader without recompiling. Compiler errors refer to lines in the entered code. A shader can also follow the filter chain. The HTML report includes the processed image, its description and shader code. See [GPU troubleshooting](doc:troubleshooting#gpu) if it cannot run.

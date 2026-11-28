---
id: forensics
title: File structure and manual tools
description: Inspect original bytes and configure a forensic measurement.
section: Workspace
parent: overview
order: 1
previous: overview#read-the-summary
next: investigation#compare-reference
kind: guide
revision: 2
---

## Inspect the file structure {#file-structure}

Open **File structure** (Ctrl+3) and select a block to read its role, file offset, size and decoded fields. The byte viewer highlights that block in the original file and displays hexadecimal and printable text with absolute offsets. Enter a decimal address or one prefixed with `0x`, then choose **Go**. Export a selected block, the displayed byte range or a byte selection as `.bin`.

For example, open a PNG and select a text block. Compare its decoded fields with the original bytes, then inspect its CRC result. A matching CRC checks consistency with the stored checksum; it does not establish authorship. The byte viewer remains available for formats beyond the structured PNG, JPEG, WebP and GIF inspection.

```image
{"id":"png-structure","src":"assets/png-structure.png","title":"Inspect a PNG text block","alt":"CyImageLab displays the offset, checksum and original bytes of a PNG text block in a demonstration file.","controls":"minimal"}
```

The demonstration capture uses an earlier workbench layout. The block fields and original bytes illustrate the same inspection; use **File structure** (Ctrl+3) in the current layout.

## Use a manual tool {#manual-tools}

Choose a tool in the left sidebar, set its parameters and run it. Use **Settings** to check optional requirements.

| Tool | What to inspect |
| --- | --- |
| JPEG error levels and quality sweep | Look for differences between areas at one or several recompression qualities. Fine detail and texture can also produce strong differences. |
| Difference | Open a reference of the same dimensions to compare pixels. Align both images before interpreting a broad difference. |
| Noise, repeated blocks and frequency spectrum | Inspect spatial variation, exact repeated blocks on the analysis grid, or periodic patterns. The spectrum uses frequency coordinates. |
| Bit plane and bit extraction | Choose the channels, bit positions and scan order. An apparent pattern is a lead. File conversions can change the extracted bytes. |
| GPU tile statistics and installed analyzers | Run the selected analysis with its configured resources. Available GPU tools depend on the build, driver and shader compiler. |

Use the selected tool’s interpretation panel when comparing maps. Image-space maps can be overlaid on the decoded frame. Compare a frequency spectrum as a visualization rather than as a pixel-local measurement.

## Choose your next check {#choose-check}

Follow the question you are trying to answer. Select a graph node to read its purpose and open its documentation. The text view lists the same nodes and connections. **Explore graph** enables dragging and zooming; Escape returns to reading.

```graph
{"id":"investigation-routes","title":"Choose an investigation route","nodes":[{"id":"question","title":"What needs checking?","description":"Choose the next measurement from a concrete question about the file or its pixels.","x":0,"y":160,"outputs":[{"id":"next","label":"Check","type":"exec"}]},{"id":"bytes","title":"Original bytes","description":"Read blocks, offsets, checksums and appended data in the source file.","x":340,"y":0,"inputs":[{"id":"in","label":"File","type":"exec"}],"link":"doc:forensics#file-structure"},{"id":"pixels","title":"Pixel patterns","description":"Run a manual measurement and interpret its map with the image content.","x":340,"y":120,"inputs":[{"id":"in","label":"Pixels","type":"exec"}],"link":"doc:forensics#manual-tools"},{"id":"reference","title":"Another version","description":"Compare a reference of the same dimensions before interpreting a difference map.","x":340,"y":240,"inputs":[{"id":"in","label":"Reference","type":"exec"}],"link":"doc:investigation#compare-reference"},{"id":"models","title":"Model-based signals","description":"Configure an available model and read its purpose and limitations.","x":340,"y":360,"inputs":[{"id":"in","label":"Model","type":"exec"}],"link":"doc:vision#local-models"}],"links":[{"from":["question","next"],"to":["bytes","in"]},{"from":["question","next"],"to":["pixels","in"]},{"from":["question","next"],"to":["reference","in"]},{"from":["question","next"],"to":["models","in"]}]}
```

## Read maps and locations {#maps}

In **Investigation**, select the result and its map before switching to **Overlay**. The strip below the image reports the hovered pixel, map cell and original value. Spatial maps follow the analyzer's pixel or tile grid; border tiles are clipped to the image. A frequency spectrum represents frequencies, so its overlay is a visual comparison.

Selecting a finding highlights its region when one exists; repeated-block pairs are connected by a line. A byte range refers to the original file, while a box or mask refers to the decoded frame. For two versions, use the [comparison tutorial](doc:investigation#compare-reference). For a missing or unexpected map, see [troubleshooting](doc:troubleshooting#maps).

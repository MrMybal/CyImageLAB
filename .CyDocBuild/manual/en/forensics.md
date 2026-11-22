---
id: forensics
title: File structure and manual tools
description: Inspect original bytes and configure a forensic measurement.
section: Workspace
parent: overview
order: 1
revision: 1
---

## Inspect the file structure {#file-structure}

Open **File structure** and select a block to read its role, file offset, size and decoded fields. The byte viewer displays hexadecimal and printable text. Jump to a decimal or hexadecimal offset, or export a selected block or the displayed byte range. PNG CRC results compare a block with its stored checksum. The byte viewer is available for formats beyond the structured PNG, JPEG, WebP and GIF inspection.

```image
{"id":"png-structure","src":"assets/png-structure.png","title":"Inspect a PNG text block","alt":"CyImageLab displays the offset, checksum and original bytes of a PNG text block in a demonstration file.","controls":"minimal"}
```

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

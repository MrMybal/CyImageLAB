---
id: case-reports
title: Keep a case and export reports
description: Save evidence notes, understand the journal and choose between case, HTML and JSON exports.
section: Workspace
parent: overview
order: 3
previous: investigation#examination-filters
next: vision#send-a-preview
revision: 1
---

## Save an investigation {#case-file}

Open **Investigation case** (Ctrl+5). Each opened image becomes an evidence item identified by its SHA-256. Add notes for the selected item and for the whole case. The timestamped journal records openings, analyses, tools and exports.

Save with Ctrl+S to create a `.cycase` file. After that first save, changes rewrite the case file automatically. If an already recorded file is opened with different bytes, CyImageLab signals and logs the mismatch. Keep the original image files alongside your working records; a case file does not replace them.

A useful note identifies the file, frame, reference, analyzer and settings, the observed region and the reasons for your interpretation. Keep observations separate from hypotheses so someone else can review the reasoning.

## Choose an export {#exports}

| Format | What it is for | How to create it |
| --- | --- | --- |
| `.cycase` | Continue an investigation with evidence notes and its journal. | Ctrl+S; keep the referenced originals. |
| HTML report | Share a readable, self-contained report with the evidence summary, preview, maps, findings, fields, notes and journal. | Ctrl+Shift+E; open it in a browser and print or save as PDF there. |
| JSON report | Process structured analysis results in another tool. It includes the summary, results and map dimensions. | Ctrl+E; enable **File → Include map values in exports** when numeric map values are needed. |
| Processed PNG | Keep the result of an examination filter chain at full resolution. | **Export processed image (PNG)** in the [filter tool](doc:investigation#examination-filters). |
| Binary range | Examine the original bytes of a block or selection elsewhere. | Export `.bin` from [File structure](doc:forensics#file-structure). |

Open the exported file and check the image identity and relevant results before sharing it. The HTML report can contain source previews and personal notes; choose the material you intend to share. A JSON export without map samples retains dimensions, but cannot reproduce numeric cell values from those dimensions alone.

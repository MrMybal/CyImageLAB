---
id: integration
title: C++ integration and MCP
description: Embed the C++20 engine or run local reports through CyToolsCore.
section: Integration
order: 10
previous:
next:
revision: 2
---

## Embed the library {#library}

Build and install the engine with CMake, then point `CMAKE_PREFIX_PATH` at the installation directory in the consuming project.

```cmake
find_package(CyImageLab CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CyImageLab::CyImageLab)
```

With a C++20 compiler, include `<cyimagelab/cyimagelab.hpp>`, open an image with `Image::open`, then call `Engine::analyze`. `report_json(report, false)` includes map dimensions and omits numeric samples. Regions use decoded pixel coordinates and byte offsets refer to the original file.

`CyImageLab::UI` supplies embeddable CyUI panels. Enable `CYIMAGELAB_BUILD_APP` to build the Windows workbench and its MCP launcher. Optional analyzers and codecs are configured separately.

## Run a report through MCP {#mcp}

Configure your MCP client to start `CyImageLabMCP.exe` with the `mcp` argument. Call `op_analyze_image` with `parameters.image`, optionally `parameters.reference`, and choose `parameters.tasks` and `parameters.frame`. The path must be accessible to the host running the tool.

```json
{"parameters":{"image":"C:/Images/demo.png","tasks":["metadata","manipulation","forensic"],"frame":0}}
```

Poll `cy_get_job` with the returned job ID. Use `cy_export_job` to retain the JSON file when the analysis completes, then call `cy_finish_task` to release the task files.

```diagram
{"type":"sequence","title":"Keep the report before releasing a task","description":"The client waits for the analysis to complete, exports its report, then releases the task files.","actors":[{"id":"client","label":"MCP client"},{"id":"worker","label":"CyImageLab MCP"}],"messages":[{"from":"client","to":"worker","label":"op_analyze_image"},{"from":"worker","to":"client","label":"Job ID","reply":true},{"from":"client","to":"worker","label":"cy_get_job (until complete)"},{"from":"client","to":"worker","label":"cy_export_job"},{"from":"worker","to":"client","label":"JSON report","reply":true},{"from":"client","to":"worker","label":"cy_finish_task"}]}
```

`--stdio IMAGE [REFERENCE]` fixes the input paths at startup; the caller supplies only tasks and frame. Manual tools and binary-range exports are available in the workbench and C++ engine. The MCP analysis operation covers its declared tasks. If a call fails, check [MCP diagnostics](doc:troubleshooting#mcp).

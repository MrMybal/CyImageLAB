---
id: integration
title: C++ integration and MCP
description: Embed the C++20 engine or run local reports through CyToolsCore.
section: Integration
order: 10
previous:
next:
revision: 4
---

## Embed the library {#library}

Build and install the engine with CMake, then point `CMAKE_PREFIX_PATH` at the installation directory in the consuming project.

```cmake
find_package(CyImageLab CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CyImageLab::CyImageLab)
```

With a C++20 compiler, include `<cyimagelab/cyimagelab.hpp>`, open an image with `Image::open`, then call `Engine::analyze`. `report_json(report, false)` includes map dimensions and omits numeric samples. Regions use decoded pixel coordinates and byte offsets refer to the original file.

`CyImageLab::UI` supplies embeddable CyUI panels. Enable `CYIMAGELAB_BUILD_APP` to build the Windows or Linux workbench and its MCP launcher. Optional analyzers and codecs are configured separately.

## Run a report through MCP {#mcp}

Configure your MCP client to start `CyImageLabMCP.exe` on Windows or `CyImageLabMCP` on Linux with the `mcp` argument. Search with `cy_tools_search`, load the selected schema with `cy_tools_describe`, then invoke it through `cy_tools_call`. The `categories` view lists API groups and function counts; the `category` filter narrows the search. No analysis runs during discovery.

Call `image.analyze_image` with `parameters.image`, optionally `parameters.reference`, and choose `parameters.tasks` and `parameters.frame`. The path must be accessible to the host running the tool.

```json
{"parameters":{"image":"C:/Images/demo.png","tasks":["metadata","manipulation","forensic"],"frame":0}}
```

Poll `jobs.get_job` with the returned job ID. Use `artifacts.export_job` to retain the JSON file when the analysis completes, then call `tasks.finish_task` to release the task files. Each native function result has a `result` envelope. Existing clients can select `--mcp-catalog direct` to retain the names `op_analyze_image`, `cy_get_job`, `cy_export_job` and `cy_finish_task`.

```diagram
{"type":"sequence","title":"Keep the report before releasing a task","description":"The client waits for the analysis to complete, exports its report, then releases the task files.","actors":[{"id":"client","label":"MCP client"},{"id":"worker","label":"CyImageLab MCP"}],"messages":[{"from":"client","to":"worker","label":"image.analyze_image"},{"from":"worker","to":"client","label":"Job ID","reply":true},{"from":"client","to":"worker","label":"jobs.get_job (until complete)"},{"from":"client","to":"worker","label":"artifacts.export_job"},{"from":"worker","to":"client","label":"JSON report","reply":true},{"from":"client","to":"worker","label":"tasks.finish_task"}]}
```

`--stdio IMAGE [REFERENCE]` fixes the input paths at startup; the caller supplies only tasks and frame. Manual tools and binary-range exports are available in the workbench and C++ engine. The MCP analysis operation covers its declared tasks. If a call fails, check [MCP diagnostics](doc:troubleshooting#mcp).

## Filter and chain calls {#gateway}

To receive only useful lines from a command, add `grep` to `cy_tools_call` with `text`, optional `ignore_case`, `limit` and `context_lines`. Continue with `cy_resources_grep` using the returned `resource.uri`, `nextCursor` and identical search options. The command runs once and its full result remains private and temporary. Do not execute it again to fetch another page.

Code Mode is enabled by default when the installation includes its native engine, exposing `cy_tools_execute`. Use `--no-code-mode` to disable it. Its JavaScript body can call several registered functions with `await tools.call(name, arguments)` and return a small selected result. Execution takes place inside the application; access permissions, schemas and cancellation still apply. Builds without the engine retain the discovery and single-call tools.

## Discover documentation {#documentation}

MCP exposes an index by default for the AI guide, a readable MCP reference and the full English/French CyDoc manual. Find links with `cy_tools_search` and `view:"documentation"`. Read entries marked `readable:true` using `cy_resources_read`. Other links open with the client's reader. Discovery loads metadata only; it does not open or download the documents.

Use `--no-documentation` to disable the index. Operators can select `--mcp-config FILE` to configure the index and explicitly authorize local text resources. The packaged `mcp.example.json` shows the fields. CyDoc, Markdown, HTML, PDF, OpenAPI and custom format labels are supported as links. These options preserve the installation's access profile and ownership of task files.

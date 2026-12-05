# CyImageLab MCP integration

CyImageLab embeds CyMCPSDK 0.8.0 through a reproducible CyToolsCore vision wheel.
Launch `CyImageLabMCP mcp` for native MCP over stdio, or `serve` for the native
loopback HTTP endpoint `/mcp`. Configure the desired access profile before starting
the host. CLI clients use their native MCP connection. Codex app-server may use
dynamic tools when its adapter supports them; do not assume direct attachment is
supported by codex-exec, Claude Code or ACP adapters.

## Discovery and calls

```json
{"name":"cy_tools_search","arguments":{"view":"categories"}}
{"name":"cy_tools_search","arguments":{"category":"image","query":"forensic"}}
{"name":"cy_tools_describe","arguments":{"name":"image.analyze_image"}}
{"name":"cy_tools_call","arguments":{"name":"image.analyze_image","arguments":{"parameters":{"image":"/images/example.png","tasks":["metadata"]}}}}
```

All registered functions remain accessible. Categories are `image`,
`communication`, `tool`, `runtime`, `models`, `jobs`, `tasks` and `artifacts`.
`--mcp-catalog direct` retains legacy `op_*` and `cy_*` names for existing clients.
The deferred catalogue uses qualified names without duplicating function counts.

## Native result grep

```json
{"name":"cy_tools_call","arguments":{"name":"jobs.get_job","arguments":{"jobId":"RETURNED_JOB_ID"},"grep":{"text":"status","ignore_case":true,"limit":2,"context_lines":1}}}
{"name":"cy_resources_grep","arguments":{"uri":"RETURNED_RESOURCE_URI","text":"status","ignore_case":true,"limit":2,"context_lines":1,"cursor":"RETURNED_NEXT_CURSOR"}}
```

Filtering happens in the SDK without an external executable. Follow the retained
resource rather than executing the command again. Results are private, bounded to
64 MiB/128 results per host by default, with a five-minute TTL; cursors expire
after one minute. JSON is searched in its indented representation. Limits are
1–100 matches and 0–5 context lines. `ResultFilterFailed` means the command already
completed; it must not be replayed automatically.

## Optional Code Mode

Build the wheel normally to compile `CYMCP_BUILD_CODE_MODE=ON` and statically link
`CyMCP::CodeMode`. Pass `--without-code-mode` to omit the VM. Execution is enabled by default when the module is compiled. Disable it with
`--no-code-mode` or `codeMode:false` in `--mcp-config FILE`. Builds without the
module automatically retain the ordinary ToolGateway.

```js
const schema = tools.describe('image.analyze_image');
const groups = tools.search({view: 'categories'});
const task = (await tools.call('tasks.begin_task', {})).result;
const job = (await tools.call('image.analyze_image', {
  sessionId: task.sessionId, parameters: input
})).result;
return {sessionId: task.sessionId, jobId: job.jobId, state: job.state};
```

Poll the returned job, export results, and finish that session. Intermediate API
results remain inside the VM. Execution returns `{result, calls}`. SDK defaults:
64 MiB VM memory, 256 KiB stack, five seconds active JavaScript time, 1 MiB source,
16 MiB per JSON transfer and 64 pending native calls. Waiting for native calls
does not consume active JavaScript time. Native handlers run sequentially.
Enabling execution on a binary built without the module fails explicitly.

## Optional documentation

MCP registers this reference and the agent guide by default as lazy,
readable text resources, and indexes both offline CyDoc language links. It can be
combined with `--code-mode`. Alternatively use `--mcp-config FILE` and the supplied
`mcp.example.json`: replace the example manual URI and set local resource paths
relative to that JSON file. The configuration accepts `mode`, `codeMode`,
`documentation` and `documentationResources`; unknown gateway options are rejected.
Use `--no-documentation` to disable the built-in index. Explicit gateway configuration replaces the defaults. Local resource paths are explicitly selected by
the operator; no arbitrary filesystem root is exposed. They must be UTF-8 text,
at most 4 MiB each and 64 MiB total. Bodies are snapshotted on first read.

Index entries accept the SDK fields `id`, `title`, `uri`, `kind`, `format`,
`mimeType`, `description`, `language`, `version`. Formats include `cydoc`,
`markdown`, `html`, `pdf`, `openapi` and custom labels. Links alone are not readable
MCP resources and are never downloaded by the host. Discover with
`cy_tools_search({view:"documentation"})`, then read only `readable:true` entries.

## Optional CyInsight

Build with `--insight` (SDK `CYMCP_ENABLE_INSIGHT=ON`). The SDK pins CyInsightLib
0.1.1 at `bc844721f2c1be0d037cc506be4f7d0d921329a4`. `--insight-source` selects
an offline checkout; all instrumented modules share one runtime. Set
`CYTOOLS_TRACE_FILE` to opt into one application-owned session. The CLI closes
communication hosts and workers before stopping it. Traces contain static scope
names and numeric metadata, never arguments, scripts, document links or results.
Tracing is off by default; a capture startup failure only reports a fixed message
on stderr. QuickJS and CyInsight MIT notices travel with the wheel.

## Platforms and verification

Windows and Linux desktop hosts keep the existing private Python Tool runtime and
image workers. JavaScript and result grep execute in the native application host;
they do not start a helper. Android is limited to the portable C++ gateway and
engine integration: this project does not ship an Android desktop/Python host.
The portable gateway has no dependency on the desktop, HTTP or provider modules.

`build_vision_core.py --test` runs the gateway checks with CTest in parallel.
Build and run twice, once normally and once with `--without-code-mode`, using
separate output/build directories. Full application tests additionally exercise
image jobs, private imports, report export, task cleanup and fixed-input schemas.

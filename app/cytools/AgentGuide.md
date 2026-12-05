# CyImageLab agent guide

Use the native MCP endpoint (`CyImageLabMCP mcp`). The default catalogue has six
gateway tools when Code Mode is built, five otherwise. Search first, describe the selected function, then call it.
`cy_tools_search({view:"categories"})` returns function counts. Search within a
group using `category` and optional `query`; follow `nextCursor` with identical filters.

`image.analyze_image` starts an asynchronous forensic analysis of a local image.
Its `parameters` schema accepts `image`, optional `reference`, `tasks` and `frame`.
Load the actual schema before calling: an operator using `--stdio IMAGE` fixes
the input and removes the path fields. Absolute input paths are imported into
private task storage; the original images remain owned by the user.

Create a task with `tasks.begin_task`, pass its `sessionId` when submitting work,
and poll `jobs.get_job` until `Completed`, `Failed` or `Cancelled`. The native
operation result has a `result` envelope. Export wanted files with
`artifacts.export_job` before `tasks.finish_task`. Finishing a task removes its
temporary imports and outputs after its workers stop. Do not retry a submission
or export merely because its response is large or a retained handle expires.

For large command results, pass `grep:{text,ignore_case,limit,context_lines}` to
`cy_tools_call`. The command runs once. Continue with `cy_resources_grep` using
the returned `resource.uri`, `nextCursor`, and all the same search options.
Matching is literal; case folding is ASCII. `cy_resources_read` follows resource
manifests and chunks. Handles are private to the authenticated principal and expire.

Code Mode is enabled by default when built. `cy_tools_execute` runs an async JavaScript function body inside
the application's native QuickJS VM. Use `await tools.call(name,args)`, process
intermediate data locally, and return a small useful value. It has no Node.js,
shell, `require`, ambient filesystem, network or environment. Native tools retain
their policies, schemas and cancellation. An error never rolls back or replays
earlier calls. Code Mode is optional: use `cy_tools_call` when unavailable.

The documentation index is enabled by default; search `view:"documentation"` and optionally
`kind:"ai"` or `kind:"app"`. Only entries with `readable:true` are registered MCP
resources. The CyDoc links open the full offline manual through the client's own
reader capability; the index does not download or interpret them. The MCP reference
is also available as readable Markdown. No documents are loaded during discovery.

The public MCP host exposes local forensic jobs and communication controls.
External vision remains an explicit desktop action with its own `vision.send`
permission. Do not infer image authenticity solely from detector scores.

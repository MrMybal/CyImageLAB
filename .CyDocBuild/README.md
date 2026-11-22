# Build the CyImageLab manual

The manual uses CyDoc 0.1.0. From the CyImageLab root, with Node.js 22 or newer and a writable [CyDoc checkout](https://github.com/MrMybal/CyDoc) with its dependencies installed, run:

```powershell
node "$env:CYDOC_SOURCE_DIR/tools/cli.mjs" check .CyDocBuild/cydoc.config.json
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Copy-Item "$env:CYDOC_SOURCE_DIR/LICENSE" Documentation/DocData/CyDoc-LICENSE.txt
```

Set `CYDOC_SOURCE_DIR` to the CyDoc checkout. Author English pages in `manual/en` and maintain their French translations in `manual/fr` with matching IDs, anchors and source revisions. Add demonstration media to `assets`. The command writes the complete reader to `Documentation`. Keep that directory together when distributing the desktop application.

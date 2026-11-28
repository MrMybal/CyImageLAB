# Build the CyImageLab manual

[Français](README.fr.md)

This is the authoring workspace. Readers open [Documentation.html](../Documentation/Documentation.html#/en/overview); assistant guidance is generated separately as `Documentation/DocAI.md`.

The toolchain is **CyDoc 0.2.0**, main commit [`9837f815cdaa67e3206f68e15d04f4700f040dbf`](https://github.com/MrMybal/CyDoc/commit/9837f815cdaa67e3206f68e15d04f4700f040dbf), pinned in [cydoc.lock.json](cydoc.lock.json). The application/manual version is 0.2.0. CyDoc is not published on npm: use a built checkout with its dependencies installed and Node.js 22 or newer. Prepare that checkout with `npm ci` and `npm run build` according to its `ai/INTEGRATION.md`.

From the CyImageLab root, set `CYDOC_SOURCE_DIR` to that checkout, then run:

```powershell
node .CyDocBuild/tools/build.mjs build
node .CyDocBuild/tools/build.mjs check
```

Both commands validate and write `Documentation`; `check` is not read-only. The wrapper checks the exact toolchain revision, invokes the real CyDoc CLI, copies its license, sets application-specific HTML metadata and records the reader version in `DocData/cydoc-version.json`. It then verifies the exported contracts. It does not modify the CyDoc checkout, use GitHub Actions or publish anything.

For an already generated export:

```powershell
node .CyDocBuild/tools/verify.mjs
node .CyDocBuild/tools/browser-check.mjs
```

The second command uses a headless Chromium browser through its debugging pipe, opening the actual `file://` reader without a server or desktop control. Set `CYDOC_BROWSER` to a Chrome/Edge executable when it is not found at a standard Windows path. Screenshots and results go to ignored `internal/qa/` files. Native application launch/F1 and other target devices require separate verification; the headless test does not establish those behaviors.

Edit English sources in `manual/en` and their complete French translations in `manual/fr`. Preserve matching IDs, explicit anchors, media/node/port IDs, parents and learning-path destinations. Increment English `revision` when meaning changes, then update French `sourceRevision` after translation. [compatibility.json](compatibility.json) retains the routes and media identity from the previous export, including generated code-line anchors.

Keep media in `assets` with logical `assets/...` references. Only `image` and `graph` are enabled; static diagrams compile to SVG. Do not add raw source listings, build instructions, assistant guidance or QA logs to user pages. Keep working records under `internal`, outside the content roots. The [migration comparison](internal/UPDATE-0.2.0.md) records the integration decisions.

Ship the complete `Documentation` directory; the existing copy/install rules already do so. Keep it beside the executables. Do not ship `.CyDocBuild`. For a fresh distribution, generate into a new checkout/output tree so old copied assets cannot remain. Edit sources and regenerate instead of hand-editing bundles or manifests.

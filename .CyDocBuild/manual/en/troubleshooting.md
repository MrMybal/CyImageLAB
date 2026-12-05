---
id: troubleshooting
title: Troubleshooting
description: Start from a symptom, check the cause and confirm that the problem is resolved.
section: Workspace
parent: overview
order: 5
previous: vision#local-models
next:
revision: 4
---

## An image has no preview {#image-preview}

Check the selected frame and the decoder diagnostic. PNG, JPEG, GIF and BMP have built-in decoding; formats such as WebP and TIFF depend on available decoder adapters, Windows codecs or configured tools such as ImageMagick. Install the appropriate optional component or use a supported copy for pixel inspection, keeping the original for byte analysis. A successful decoder shows dimensions and a preview. **File structure** can remain useful even if pixels cannot be decoded.

## An analysis is unavailable or fails {#unavailable-analysis}

Open **Settings → Availability** and read the requirement for that analyzer. Configure the missing executable or library under **Local tools**, or enable the required model under **Models**. Save settings and rerun the analysis. Success means a completed result with its own findings or fields; an empty list of findings alone is not proof that a failed analysis succeeded.

## A local model cannot run {#models}

| Symptom | Check and remedy | Confirmation |
| --- | --- | --- |
| CyModelHub unavailable | Install the service or set its executable path, then refresh the catalogue. | The service responds; compatible profiles show their current state. |
| Files missing or installation in progress | Choose **Download and enable**, or let the existing installation complete, then refresh. | **Shared files ready** or **Files present** appears. |
| Unverified, incompatible or ambiguous model | Read the diagnostic. Use the exact profile artifacts and revision with matching sizes and SHA-256; a similarly named model is insufficient. | The compatible profile becomes ready. |
| Weights ready but inference fails | Check the selected Python executable and model dependencies. Try `cpu` if the selected CUDA device is unavailable. | The analysis completes after saving settings and rerunning it. |

Existing local-cache weights remain supported. Changing the service path or downloading weights does not install the Python packages needed by the chosen profile. See [model setup](doc:vision#local-models).

## AI vision returns no description {#vision-request}

Check the exact multimodal model ID, provider and endpoint. For a hosted provider, set its API-key environment variable before starting CyImageLab; for a custom address, also configure the variable's name in the dialogue. Remote hosts require HTTPS; HTTP is accepted on loopback. Read the returned request diagnostic before retrying. Success produces a vision result with a description; annotations depend on the model response.

## A map is missing or looks displaced {#maps}

Select a result that actually contains a map, then select that map and **Map** or **Overlay**. Check the frame and the reference dimensions. Spatial maps follow image pixels or tiles; a spectrum uses frequency coordinates and cannot be interpreted as a location on the original. In a JSON export, enable **Include map values in exports** if numeric cells are required. Success means the chosen map, its legend and hover values agree with the selected result.

## A GPU tool or shader cannot run {#gpu}

Check that the build includes Vulkan support, the GPU driver is available and `glslang` points to the shader compiler. For custom shader errors, use the reported line to correct the entered GLSL or HLSL. Try a supplied template to distinguish a setup problem from an error in your code. Success produces a processed preview or measurement map.

## The manual opens without content or images {#manual-files}

Keep `Documentation.html`, `DocAI.md` and the entire `DocData` directory together under `Documentation`, beside the executables. Extract a portable ZIP completely before running it. Open `Documentation.html` directly in a browser, or press F1 in the workbench. The reader needs no server. Success shows the page tree, English/French selector and PNG illustration. Search with Ctrl+K; clear its filters if a page seems absent. Browser storage policies may affect saved bookmarks and notes.

## A case or export cannot be saved {#save-report}

Check the destination folder and write access, choose a new filename, then retry. Open the saved `.cycase`, HTML or JSON file to confirm its contents. Retain original image files when moving a case. The [export comparison](doc:case-reports#exports) explains what each format preserves.

## An MCP job fails or its report disappears {#mcp}

Check the `CyImageLabMCP.exe` path and `mcp` argument, then verify that the image path is accessible on the tool's host. With `--stdio`, input paths are fixed at startup. Poll `jobs.get_job` until completion and retain the output with `artifacts.export_job` before `tasks.finish_task` releases its files. Success gives an exported JSON report with results for the requested tasks.

If the problem persists, report the application version, steps, analyzer diagnostic and a shareable sample in the [issue tracker](https://github.com/MrMybal/CyImageLAB/issues). Remove private content and credentials from the report.

## Installation and updates {#updates}

Version 0.2.2 uses CyInstaller in explicit GitHub mode: HTTPS and SHA-256 integrity checks, without a publisher cryptographic signature. Use **Help → Check for updates** in an installed copy, or the updater bundled with a portable copy. Save work when asked to close; the updater preserves the copy's data and relaunches the application. A portable update belongs to that copy, even after moving its entire folder.

Download the offline installer or full portable ZIP from the release. Online checks and downloads require anonymously accessible release assets. If the repository is private, download manually while signed in to GitHub. No GitHub token is stored in the application. The portable payload ZIP is for the updater; extract the full `-portable.zip` for normal use.

On Ubuntu 24.04 x64, choose the `.run` user installer or the `.deb` system package. Install the downloaded Debian file with `sudo apt install ./CyImageLab-0.2.2-linux-x64.deb`; its dependencies are handled by APT. No publisher APT repository is added. Both formats use normal XDG user settings. Save `.cycase` files and original images in your own document folders.

### Choose the installation folder {#install-location}

The Windows user installer proposes `%LOCALAPPDATA%/Programs/CyImageLab`; the Linux `.run` proposes `~/.local/opt/CyImageLab`. Keep the final folder named `CyImageLab`, or choose another dedicated writable location in setup. Program Files is not required. The `.deb` uses its fixed package-managed `/opt/mrmybal.cyimagelab` location; choose `.run` when you need a custom Linux location.

Changing the default for new installations does not relocate an existing installation. Its updater keeps the recorded destination. Do not rename the program folder or edit receipts or registry paths. If you need to change an installed location, back up settings, cases and source images, close the application, uninstall normally while retaining data, wait for the uninstaller to finish, then install into the chosen available folder and verify your data. A nonempty destination is not a reason to add an installer suffix. Portable copies can be moved as a whole, together with `_cyinstall` and `UserData`.

### Migrate from 0.1.0 {#update-migration}

Version 0.1.0 adopted Ed25519 trust. Its updater must reject a switch to unsigned GitHub mode; replacing its trusted manifest or forcing an ordinary update is unsupported. Save the case, close the application and back up `%LOCALAPPDATA%/CyImageLab` plus your cases and original images. Uninstall 0.1.0 using the standard uninstall, keeping user data, then run the new offline installer. The application ID and configuration path remain the same. Confirm that the new version opens your settings and case. Keep the backup until this is verified.

For an old portable copy, extract the new full portable ZIP into a separate folder and copy your `UserData` into it while both copies are closed. Keep the old copy until settings and cases have been checked. Do not copy its old `_cyinstall` folder or overwrite trust metadata.

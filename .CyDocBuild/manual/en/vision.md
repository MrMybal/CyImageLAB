---
id: vision
title: Vision and model settings
description: Choose a vision provider, display annotations and configure optional local models.
section: Workspace
parent: overview
order: 4
previous: case-reports#exports
next: troubleshooting
revision: 3
---

## Send an image preview {#send-a-preview}

1. Open an image and choose **AI vision** (Ctrl+I) from the **Analysis** menu.
2. Select a provider. Enter the exact model ID and check the endpoint. For a custom address, set the API-key environment variable name explicitly when required. Set the value in the environment before launching the application.
3. Enter an optional question and choose **Send preview**. The selected service receives a PNG preview of the decoded frame and the prompt. Local HTTP is supported on loopback. Remote endpoints use HTTPS.
4. Read the returned description in the vision result and select an annotation to locate it on the frame. The model estimates the boxes. Use the forensic report for provenance and modification evidence.

CyToolsCore provides the provider catalogue and runs the request. The dialogue supports Chat Completions compatible services, Ollama, OpenAI, Anthropic, OpenRouter, LM Studio and llama.cpp.

## Configure local analysis models {#local-models}

1. Open **Settings → Models** (Ctrl+,). Choose the Python executable and a device such as `cpu` or `cuda:0`. The selected Python environment needs the dependencies for that model profile.
2. Choose **Refresh CyModelHub catalogue**. If the service is unavailable, install it using **Download CyModelHub** or set the service path in Settings (`CyModelHubService.exe` on Windows, `CyModelHubService` on Linux). A catalogue with zero compatible models can still mean the service is responding.
3. Enable a compatible profile. **Shared files ready** means CyImageLab can read the verified files directly from CyModelHub. **Download and enable** delegates the download to that service or joins an installation already in progress. Existing files in the legacy local cache remain usable.
4. Save settings and run the corresponding analysis again. Inspect its status and diagnostics in the result. Downloaded weights alone do not install Python dependencies.

CyImageLab checks file size, SHA-256 and the repository revision when known before accepting shared model files. The service remains active when CyImageLab closes. If a model is missing, unverified, incompatible or ambiguous, follow the [model troubleshooting checks](doc:troubleshooting#models).

Florence-2 and Qwen2.5-VL describe images. DDA and UnivFD contribute synthetic-image scores. CAT-Net and SAFIRE produce localization signals. Watermark Anything can look for its associated watermark patterns. The available profiles and weights depend on the configured catalogue.

The external **AI vision** request and local forensic models are separate paths. The selected vision provider receives the preview only when you send it. A local model processes the image on this computer with the configured runtime. Read the model's own license before downloading its weights.

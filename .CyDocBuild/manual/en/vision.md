---
id: vision
title: Vision and model settings
description: Choose a vision provider, display annotations and configure optional local models.
section: Workspace
parent: overview
order: 2
revision: 1
---

## Send an image preview {#send-a-preview}

1. Open an image and choose **AI vision** in the menu bar.
2. Select a provider. Enter the exact model ID and check the endpoint. For a custom address, set the API-key environment variable name explicitly when required. Set the value in the environment before launching the application.
3. Enter an optional question and choose **Send preview**. The selected service receives a PNG preview of the decoded frame and the prompt. Local HTTP is supported on loopback. Remote endpoints use HTTPS.
4. Read the returned description in the vision result and select an annotation to locate it on the frame. The model estimates the boxes. Use the forensic report for provenance and modification evidence.

CyToolsCore provides the provider catalogue and runs the request. The dialogue supports Chat Completions compatible services, Ollama, OpenAI, Anthropic, OpenRouter, LM Studio and llama.cpp.

## Configure local analysis models {#local-models}

Open **Settings → Models** to download and enable a profile, then run the relevant analysis again. Local inference needs a Python environment with the dependencies for the selected profile. Choose the Python executable and CPU or CUDA device, and check the model cache path in Settings. The catalogue describes the model artifacts, their licenses and the hashes used on download.

Florence-2 and Qwen2.5-VL describe images. DDA and UnivFD contribute synthetic-image scores. CAT-Net and SAFIRE produce localization signals. Watermark Anything can look for its associated watermark patterns. The available profiles and weights depend on the configured catalogue.

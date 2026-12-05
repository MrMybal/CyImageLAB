# Third-party notices

| Component | Pinned revision | License |
| --- | --- | --- |
| [stb](https://github.com/nothings/stb/tree/6b5799bae8a1fe3792691ef4b72ae26434c3e799) | 6b5799bae8a1fe3792691ef4b72ae26434c3e799 | [MIT alternative selected](third_party/stb/LICENSE) |
| [PicoSHA2](https://github.com/okdshin/PicoSHA2/tree/161cb3fc4170fa7a3eca9e582cebd27cc4d1fe29) | 161cb3fc4170fa7a3eca9e582cebd27cc4d1fe29 | [MIT](third_party/picosha2/LICENSE) |
| [JSON for Modern C++](https://github.com/nlohmann/json/tree/v3.12.0) | v3.12.0 | [MIT](third_party/json/LICENSE.MIT) |
| [CAT-Net architecture and inference configuration](https://github.com/mjkwon2021/CAT-Net/tree/5eb85900b0e72423c95a8d41bc835b86c8671f8a) | 5eb85900b0e72423c95a8d41bc835b86c8671f8a | [Apache 2.0](workers/catnet/LICENSE-Apache). The architecture retains the original [Microsoft HRNet MIT notice](workers/catnet/LICENSE-HRNet). |
| [Meta PDQ](https://github.com/meta/ThreatExchange/tree/9f627fb1d6d2a4a26c9b5ee1d6ca5e5ccc8e06a2/pdq) | 9f627fb1d6d2a4a26c9b5ee1d6ca5e5ccc8e06a2 | [BSD 3-Clause](third_party/threatexchange/LICENSE) |
| [Watermark Anything detection architecture](https://github.com/facebookresearch/watermark-anything/tree/2c08af04d037d5667c02f6ddebbda9ff04581c3e) | 2c08af04d037d5667c02f6ddebbda9ff04581c3e | [MIT](workers/region_models/wam/LICENSE) |
| [SAFIRE architecture](https://github.com/mjkwon2021/SAFIRE/tree/ec2af6af8c789fb6359493a3e352f89c6fd8107f) | ec2af6af8c789fb6359493a3e352f89c6fd8107f | [Apache 2.0](workers/region_models/safire/LICENSE), including the adapted Meta Segment Anything components |
| [CyDoc offline reader](https://github.com/MrMybal/CyDoc) | 0.2.0 (`9837f81`) | MIT. The reader is shipped in `Documentation`. |

Optional integrations are provided by the application or installed separately.

| Integration | License |
| --- | --- |
| CyUI | MIT. The desktop package includes CyUI and Dear ImGui license notices. |
| [Dear ImGui SDL2/OpenGL3 backends](third_party/imgui-linux/README.md) | MIT. Linux desktop backend sources match the CyUI-bundled ImGui revision; the notice is supplied with the application. |
| [SDL2](https://github.com/libsdl-org/SDL/tree/release-2.30.0) | zlib. System runtime dependency of the Linux desktop build. |
| [CyToolsCore](https://github.com/MrMybal/CyToolsCore) | MIT. The desktop package includes the Core, native SDK and model-hub client notices in `LICENCES`. |
| [CyMCPSDK 0.8.0](https://github.com/MrMybal/CyMCPSDK/tree/721df76c33e49d7d7b05bb55dc388e2b2207184b) | MIT. Embedded by the pinned CyToolsCore vision integration. |
| [QuickJS-NG 0.18.0](https://github.com/quickjs-ng/quickjs/tree/d7215b0ad3fc2c562e8317fd9bca058fd4863804) | MIT. Statically embedded when Code Mode is built; its notice is included in `LICENCES`. |
| [CyInsightLib 0.1.1](https://github.com/MrMybal/CyInsightLib/tree/bc844721f2c1be0d037cc506be4f7d0d921329a4) | MIT. Optional shared tracing runtime; one application-owned session. |
| [CyModelHub C++ client](https://github.com/MrMybal/CyModelHub) | MIT. CyImageLab links the client library and distributes its notice in `LICENCES`. |
| [ZXing-C++](https://github.com/zxing-cpp/zxing-cpp/blob/master/LICENSE) | Apache 2.0 |
| [ImageMagick](https://imagemagick.org/license/) | ImageMagick License |
| [ExifTool](https://github.com/ExifTool/exiftool#copyright-and-license) | Perl Artistic License or GPL |
| [c2patool](https://github.com/contentauth/c2patool) | MIT or Apache 2.0 |
| [Tesseract](https://github.com/tesseract-ocr/tesseract/blob/main/LICENSE) | Apache 2.0 |
| [ONNX Runtime](https://github.com/microsoft/onnxruntime) | MIT |
| [libcurl](https://curl.se/docs/copyright.html) | curl license |
| [OpenCV](https://opencv.org/license/) | Apache 2.0 for the supported versions |
| [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo/blob/main/LICENSE.md) | IJG, BSD 3-Clause and zlib |
| [libheif](https://github.com/strukturag/libheif) | LGPL 3.0. Codecs have their own licenses. |
| [LibRaw](https://www.libraw.org/about#licensing) | LGPL 2.1 or CDDL 1.0 |
| [Vulkan Headers and Loader](https://github.com/KhronosGroup/Vulkan-Headers) | Apache 2.0 licenses and notices as distributed by Khronos |
| [glslang](https://github.com/KhronosGroup/glslang/blob/main/LICENSE.txt) | BSD-style and other licenses listed in the compiler distribution |
| [Transformers](https://github.com/huggingface/transformers/blob/main/LICENSE) | Apache 2.0 |
| [PyTorch](https://github.com/pytorch/pytorch/blob/main/LICENSE) | BSD 3-Clause |
| [Florence-2 Base](https://huggingface.co/florence-community/Florence-2-base) | MIT |
| [Qwen2.5-VL 7B](https://huggingface.co/Qwen/Qwen2.5-VL-7B-Instruct), [32B](https://huggingface.co/Qwen/Qwen2.5-VL-32B-Instruct) | Apache 2.0 |
| [SAM 2.1 Hiera Tiny](https://huggingface.co/facebook/sam2.1-hiera-tiny) | Apache 2.0 |
| [Dual Data Alignment](https://huggingface.co/Junwei-Xi/Dual-Data-Alignment) | Apache 2.0 |
| [UniversalFakeDetect](https://github.com/WisconsinAIVision/UniversalFakeDetect), [OpenAI CLIP](https://github.com/openai/CLIP) | MIT |
| [CAT-Net v2 checkpoint](https://github.com/mjkwon2021/CAT-Net#-license) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| [Watermark Anything MIT checkpoint](https://github.com/facebookresearch/watermark-anything#weights) | MIT |
| [SAFIRE checkpoint](https://github.com/mjkwon2021/SAFIRE#-license) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |

CAT-Net v2 by Myung-Joon Kwon, Seung-Hun Nam, In-Jae Yu, Heung-Kyu Lee and Changick Kim. The unmodified checkpoint is retrieved from the [versioned download mirror](https://huggingface.co/jtz18/CAT-NET/tree/2ced5df408b6e74ee83aa7f95c0792045fae4efc). The CAT-Net source file is unmodified. CyImageLab supplies its own inference runner and a JSON conversion of the relevant upstream configuration.

SAFIRE by Myung-Joon Kwon, Wonjun Lee, Seung-Hun Nam, Minji Son and Changick Kim. The catalog uses the unmodified checkpoint published by the authors. In the included architecture, the Fourier mask is allocated on the input tensor's device so the encoder also runs on CPU. The WAM subset replaces an einops repeat with equivalent PyTorch tensor repetition. CyImageLab supplies its own inference and clustering routines around these architectures.

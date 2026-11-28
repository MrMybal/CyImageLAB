"""Local inference worker for CyImageLab's versioned stdin/JSON protocol."""

import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
from types import SimpleNamespace
import zipfile

os.environ["HF_HUB_OFFLINE"] = "1"
os.environ["TRANSFORMERS_OFFLINE"] = "1"
os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"


@contextlib.contextmanager
def snapshot(artifacts, scratch):
    sources = [Path(item["path"]) for item in artifacts]
    if not sources:
        raise ValueError("Missing model files")
    for item, source in zip(artifacts, sources, strict=True):
        name = item["file"]
        if name != source.name or name in (".", "..") or "/" in name or "\\" in name:
            raise ValueError("Invalid model file name")
    if all(source.parent == sources[0].parent for source in sources):
        yield sources[0].parent
        return
    # The legacy cache stores each file in its own directory. The C++ caller owns
    # the request scratch space and removes it even if it terminates this worker.
    with tempfile.TemporaryDirectory(prefix="cyimagelab-model-", dir=scratch) as temporary:
        local = Path(temporary)
        for item, source in zip(artifacts, sources, strict=True):
            name = item["file"]
            destination = local / name
            try:
                os.link(source, destination)
            except OSError:
                shutil.copyfile(source, destination)
        yield local


def florence(image, path, request, device):
    from transformers import AutoProcessor, Florence2ForConditionalGeneration

    processor = AutoProcessor.from_pretrained(path, local_files_only=True, trust_remote_code=False, backend="pil")
    model = Florence2ForConditionalGeneration.from_pretrained(path, local_files_only=True).eval().to(device)
    tasks = []
    if request["describe"]:
        tasks.append(("<DETAILED_CAPTION>", ""))
    if request["detect_objects"]:
        tasks.append(("<OD>", ""))
    if request["read_text"]:
        tasks.append(("<OCR_WITH_REGION>", ""))
    if request["query"]:
        tag = "<REFERRING_EXPRESSION_SEGMENTATION>" if request["segment_phrase"] else "<CAPTION_TO_PHRASE_GROUNDING>"
        tasks.append((tag, request["query"]))

    out = {"caption": "", "annotations": []}
    for task, phrase in tasks:
        inputs = processor(text=task + phrase, images=image, return_tensors="pt").to(device)
        generated = model.generate(**inputs, max_new_tokens=256, num_beams=3, do_sample=False)
        decoded = processor.batch_decode(generated, skip_special_tokens=False)[0]
        result = processor.post_process_generation(decoded, task=task, image_size=image.size)[task]
        if task == "<DETAILED_CAPTION>":
            out["caption"] = result.strip()
        elif task == "<OCR_WITH_REGION>":
            for quad, label in zip(result["quad_boxes"], result["labels"], strict=True):
                vertices = list(zip(quad[::2], quad[1::2], strict=True))
                out["annotations"].append({"label": label, "polygons": [vertices]})
        elif task == "<REFERRING_EXPRESSION_SEGMENTATION>":
            for polygons, label in zip(result["polygons"], result["labels"], strict=True):
                vertices = [list(zip(poly[::2], poly[1::2], strict=True)) for poly in polygons]
                out["annotations"].append({"label": label or phrase, "polygons": vertices})
        else:
            for bbox, label in zip(result["bboxes"], result["labels"], strict=True):
                out["annotations"].append({"label": label, "bbox": bbox})
    out["annotations"] = out["annotations"][:512]
    return out


def qwen_json(text):
    text = text.strip()
    fence = chr(96) * 3
    if text.startswith(fence) and text.endswith(fence):
        text = text.partition("\n")[2][:-3].strip()
    parsed = json.loads(text)
    if not isinstance(parsed, dict) or not isinstance(parsed.get("annotations"), list):
        raise ValueError("Qwen did not return the requested object with an annotation list")
    return parsed


def qwen_image_inputs(image, path, instructions):
    import torch
    from transformers import AutoTokenizer
    from transformers.models.qwen2_vl.image_processing_pil_qwen2_vl import Qwen2VLImageProcessorPil

    tokenizer = AutoTokenizer.from_pretrained(path, local_files_only=True, trust_remote_code=False)
    image_processor = Qwen2VLImageProcessorPil.from_pretrained(path, local_files_only=True)
    template = json.loads((path / "chat_template.json").read_text(encoding="utf-8"))["chat_template"]
    messages = [{"role": "user", "content": [{"type": "image"}, {"type": "text", "text": "\n".join(instructions)}]}]
    prompt = tokenizer.apply_chat_template(messages, chat_template=template, tokenize=False, add_generation_prompt=True)
    visual = image_processor(images=[image], return_tensors="pt")
    _, height, width = visual.image_grid_thw[0].tolist()
    tokens = int(visual.image_grid_thw[0].prod()) // image_processor.merge_size ** 2
    image_token = "<|image_pad|>"
    text = tokenizer(prompt.replace(image_token, image_token * tokens, 1), return_tensors="pt")
    text["mm_token_type_ids"] = torch.eq(text.input_ids, tokenizer.convert_tokens_to_ids(image_token)).long()
    return tokenizer, {**text, **visual}, (width * image_processor.patch_size, height * image_processor.patch_size)


def qwen(image, path, request, device):
    from transformers import Qwen2_5_VLForConditionalGeneration

    model = Qwen2_5_VLForConditionalGeneration.from_pretrained(path, local_files_only=True, dtype="auto").eval().to(device)
    instructions = ["Return one JSON object with keys caption (string) and annotations (array).",
                    "Coordinates are in pixels of the resized visual input. Each annotation has label and either "
                    "bbox_2d=[x1,y1,x2,y2] or point_2d=[x,y]. Omit elements you cannot see."]
    if request["describe"]:
        instructions.append("Write a precise visual description. Use the query's language when evident.")
    else:
        instructions.append("Leave caption empty.")
    if request["detect_objects"]:
        instructions.append("Locate the main visible objects with boxes.")
    if request["read_text"]:
        instructions.append("Transcribe visible text in its original language and localize it with boxes.")
    if request["query"]:
        instructions.append("Locate the elements requested by this query: " + request["query"])
    tokenizer, inputs, resized = qwen_image_inputs(image, path, instructions)
    inputs = {key: value.to(device) for key, value in inputs.items()}
    generated = model.generate(**inputs, max_new_tokens=768, do_sample=False)
    result = qwen_json(tokenizer.batch_decode(generated[:, inputs["input_ids"].shape[1]:], skip_special_tokens=True)[0])
    sx, sy = image.width / resized[0], image.height / resized[1]
    out = {"caption": result.get("caption", "") if request["describe"] else "", "annotations": []}
    for item in result["annotations"][:512]:
        if not isinstance(item, dict) or not isinstance(item.get("label"), str):
            continue
        annotation = {"label": item["label"]}
        for source, target, size in [("bbox_2d", "bbox", 4), ("point_2d", "point", 2)]:
            coords = item.get(source)
            if isinstance(coords, list) and len(coords) == size and all(type(v) in (int, float) for v in coords):
                annotation[target] = [value * (sy if i % 2 else sx) for i, value in enumerate(coords)]
        if len(annotation) > 1:
            out["annotations"].append(annotation)
    return out


def encode_mask(mask):
    import numpy as np

    flat = mask.detach().cpu().numpy().astype(np.bool_, copy=False).ravel()
    switches = np.flatnonzero(flat[1:] != flat[:-1]) + 1
    runs = np.diff(np.concatenate(([0], switches, [flat.size]))).tolist()
    return ([0] + runs) if flat[0] else runs


def sam2(image, path, request, device):
    import numpy as np
    import torch
    from PIL import Image
    from transformers import Sam2Model

    config = json.loads((path / "preprocessor_config.json").read_text(encoding="utf-8"))
    model = Sam2Model.from_pretrained(path, local_files_only=True).eval().to(device)
    prompts = request["boxes"]
    width, height = config["size"]["width"], config["size"]["height"]
    resized = image.resize((width, height), Image.Resampling(config["resample"]))
    rgb = torch.from_numpy(np.array(resized, dtype=np.float32)).permute(2, 0, 1) * config["rescale_factor"]
    mean = torch.tensor(config["image_mean"])[:, None, None]
    std = torch.tensor(config["image_std"])[:, None, None]
    boxes = torch.tensor([[item["bbox"] for item in prompts]], dtype=torch.float32)
    boxes *= torch.tensor([width / image.width, height / image.height] * 2)
    output = model(pixel_values=((rgb - mean) / std)[None].to(device), input_boxes=boxes.to(device),
                   multimask_output=False)
    annotations = []
    for i, item in enumerate(prompts):
        logits = output.pred_masks[:, i]
        mask = torch.nn.functional.interpolate(logits, size=(image.height, image.width), mode="bilinear",
                                               align_corners=False)[0, 0] > 0
        annotations.append({"label": item["label"], "bbox": item["bbox"], "mask_rle": encode_mask(mask),
                            "score": float(output.iou_scores[0, i, 0])})
    return {"annotations": annotations}


def univfd(image, path, request, device):
    import numpy as np
    import torch
    from PIL import Image
    from transformers import CLIPVisionModelWithProjection

    config = json.loads((path / "preprocessor_config.json").read_text(encoding="utf-8"))
    model = CLIPVisionModelWithProjection.from_pretrained(path, local_files_only=True).eval().to(device)
    head = next(item for item in request["artifacts"] if item["file"] == "fc_weights.pth")
    weights = torch.load(Path(head["path"]), map_location=device, weights_only=True)
    # The UnivFD evaluation pipeline resizes the short edge to 256, then center-crops to 224.
    short = min(image.size)
    resized = image.resize((256 * image.width // short, 256 * image.height // short), Image.Resampling.BILINEAR)
    x, y = round((resized.width - 224) / 2), round((resized.height - 224) / 2)
    rgb = torch.from_numpy(np.array(resized.crop((x, y, x + 224, y + 224)), dtype=np.float32)).permute(2, 0, 1) / 255
    mean = torch.tensor(config["image_mean"])[:, None, None]
    std = torch.tensor(config["image_std"])[:, None, None]
    features = model(pixel_values=((rgb - mean) / std)[None].to(device)).image_embeds
    return detector_score(torch.nn.functional.linear(features, weights["weight"], weights["bias"]))


def convert_dda(state, torch):
    """Translate the official ViT-L/14 checkpoint to Transformers tensors."""
    prefix = "base_model.model."
    base = {key.removeprefix(prefix): value for key, value in state.items() if key.startswith(prefix)}
    out = {}
    patch_map = {
        "cls_token": "embeddings.cls_token",
        "mask_token": "embeddings.mask_token",
        "position_embeddings": "embeddings.position_embeddings",
        "patch_embed.proj.weight": "embeddings.patch_embeddings.projection.weight",
        "patch_embed.proj.bias": "embeddings.patch_embeddings.projection.bias",
        "norm.weight": "layernorm.weight",
        "norm.bias": "layernorm.bias",
    }
    position = base.pop("pos_embed")
    grid = position[:, 1:].reshape(1, 37, 37, 1024).permute(0, 3, 1, 2)
    grid = torch.nn.functional.interpolate(grid, scale_factor=(24.1 / 37, 24.1 / 37),
                                            mode="bicubic", align_corners=False)
    base["position_embeddings"] = torch.cat((position[:, :1], grid.flatten(2).transpose(1, 2)), dim=1)
    for source, target in patch_map.items():
        out[target] = base[source]

    def linear(layer):
        weight = base[layer + ".original_layer.weight"]
        a = base[layer + ".lora.lora_A"]
        b = base[layer + ".lora.lora_B"]
        return weight + (b @ a) / 8, base[layer + ".original_layer.bias"]

    for index in range(24):
        source = f"blocks.{index}."
        target = f"encoder.layer.{index}."
        for name, key in [("norm1.weight", "norm1.weight"), ("norm1.bias", "norm1.bias"),
                          ("norm2.weight", "norm2.weight"), ("norm2.bias", "norm2.bias"),
                          ("ls1.gamma", "layer_scale1.lambda1"), ("ls2.gamma", "layer_scale2.lambda1")]:
            out[target + key] = base[source + name]
        weight, bias = linear(source + "attn.qkv")
        for label, w, b in zip(("query", "key", "value"), weight.chunk(3), bias.chunk(3), strict=True):
            out[target + f"attention.attention.{label}.weight"] = w
            out[target + f"attention.attention.{label}.bias"] = b
        for name, key in [("attn.proj", "attention.output.dense"), ("mlp.fc1", "mlp.fc1"), ("mlp.fc2", "mlp.fc2")]:
            out[target + key + ".weight"], out[target + key + ".bias"] = linear(source + name)
    return out, state["base_model.fc.weight"], state["base_model.fc.bias"]


def dda(image, path, request, device):
    import numpy as np
    import torch
    from PIL import ImageOps
    from transformers import Dinov2Config, Dinov2Model

    checkpoint = torch.load(path / "DDA_ckpt.pth", map_location="cpu", weights_only=True, mmap=True)
    state, head, bias = convert_dda(checkpoint["model"], torch)
    config = Dinov2Config(hidden_size=1024, num_hidden_layers=24, num_attention_heads=16, image_size=336,
                         patch_size=14, mlp_ratio=4, layer_norm_eps=1e-6)
    with torch.device("meta"):
        model = Dinov2Model(config)
    model.load_state_dict(state, strict=True, assign=True)
    model = model.eval().to(device)
    width, height = image.size
    image = ImageOps.expand(image, (max(0, (336 - width) // 2), max(0, (336 - height) // 2),
                                   max(0, (337 - width) // 2), max(0, (337 - height) // 2)))
    x, y = round((image.width - 336) / 2), round((image.height - 336) / 2)
    image = image.crop((x, y, x + 336, y + 336))
    rgb = torch.from_numpy(np.array(image, dtype=np.float32)).permute(2, 0, 1) / 255
    mean = torch.tensor([0.48145466, 0.4578275, 0.40821073])[:, None, None]
    std = torch.tensor([0.26862954, 0.26130258, 0.27577711])[:, None, None]
    features = model(pixel_values=((rgb - mean) / std)[None].to(device)).last_hidden_state[:, 0]
    return detector_score(torch.nn.functional.linear(features, head.to(device), bias.to(device)))


def detector_score(logit):
    return {"logit": logit.item(), "synthetic_score": logit.sigmoid().item()}


def catnet(image, path, request, device):
    import numpy as np
    import torch
    from torch.nn import functional as F

    assets = Path(__file__).with_name("catnet")
    spec = importlib.util.spec_from_file_location("cyimagelab_catnet_architecture", assets / "architecture.py")
    architecture = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(architecture)
    config = json.loads((assets / "config.json").read_text(encoding="utf-8"))
    # Upstream uses both attribute and mapping access on its YACS configuration.
    class Extra(dict):
        __getattr__ = dict.__getitem__

    cfg = SimpleNamespace(MODEL=SimpleNamespace(EXTRA=Extra(config["extra"])),
                          DATASET=SimpleNamespace(NUM_CLASSES=config["num_classes"]))
    file = path / "CAT_full_v2.pth.tar"
    numpy_core = np._core if hasattr(np, "_core") else np.core
    metadata_types = [(numpy_core.multiarray.scalar, "numpy.core.multiarray.scalar"), np.dtype,
                      type(np.dtype("float64")), type(np.dtype("float32")), type(np.dtype("int64"))]
    with torch.serialization.safe_globals(metadata_types):
        checkpoint = torch.load(file, map_location="cpu", mmap=zipfile.is_zipfile(file), weights_only=True)
    with torch.device("meta"):
        model = architecture.CAT_Net(cfg)
    model.load_state_dict(checkpoint["state_dict"], strict=True, assign=True)
    del checkpoint
    model.eval().to(device)

    width, height = image.size
    bh, bw = (height + 7) // 8, (width + 7) // 8
    dct = np.frombuffer(request["_coefficients"], dtype="<i2").reshape(bh, bw, 8, 8)
    dct = dct.transpose(0, 2, 1, 3).reshape(bh * 8, bw * 8)
    padded_h, padded_w = (height + 31) // 32 * 32, (width + 31) // 32 * 32
    rgb = np.zeros((3, padded_h, padded_w), dtype=np.float32)
    rgb[:, :height, :width] = (np.asarray(image, dtype=np.float32).transpose(2, 0, 1) - 127.5) / 127.5
    coefficients = np.zeros((padded_h, padded_w), dtype=np.uint8)
    coefficients[:bh * 8, :bw * 8] = np.minimum(np.abs(dct.astype(np.int32)), 20)
    qtable = torch.tensor(request["quantization"], dtype=torch.float32, device=device).reshape(1, 1, 8, 8)
    tile_h, tile_w = min(request["tile_side"], padded_h), min(request["tile_side"], padded_w)
    stride = request["tile_side"] - request["overlap"]

    def starts(extent, tile):
        last = extent - tile
        return sorted(set(range(0, last + 1, stride)) | {last})

    summed = np.zeros((padded_h, padded_w), dtype=np.float32)
    count = np.zeros((padded_h, padded_w), dtype=np.uint8)
    for y in starts(padded_h, tile_h):
        for x in starts(padded_w, tile_w):
            region = (slice(y, y + tile_h), slice(x, x + tile_w))
            rgb_tile = torch.from_numpy(rgb[(slice(None), *region)].copy()).to(device)
            dct_tile = torch.from_numpy(coefficients[region].copy()).to(device).long()
            volume = F.one_hot(dct_tile, num_classes=21).permute(2, 0, 1).float()
            logits = model(torch.cat((rgb_tile, volume), dim=0)[None], qtable)
            logits = F.interpolate(logits, (tile_h, tile_w), mode="bilinear", align_corners=False)
            scores = logits.softmax(dim=1)[0, 1].cpu().numpy()
            if not np.isfinite(scores).all():
                raise ValueError("CAT-Net returned non-finite scores")
            summed[region] += scores
            count[region] += 1
    return np.rint(np.clip(summed[:height, :width] / count[:height, :width], 0, 1) * 65535).astype("<u2").tobytes()


BACKENDS = {"florence2": florence, "qwen25vl": qwen, "sam2": sam2, "dda": dda, "univfd": univfd, "catnet2": catnet}

def run_region_model(image, path, request, device):
    directory = Path(__file__).with_name("region_models")
    name = "cyimagelab_region_models"
    spec = importlib.util.spec_from_file_location(name, directory / "__init__.py",
                                                  submodule_search_locations=[str(directory)])
    package = importlib.util.module_from_spec(spec)
    sys.modules[name] = package
    spec.loader.exec_module(package)
    backend = {"wam": package.wam, "safire": package.safire}[request["backend"]]
    return backend(image, path, request, device)


def main():
    import torch
    from PIL import Image

    request_file = Path(sys.argv[1])
    request = json.loads(request_file.read_text(encoding="utf-8"))
    if request["schema_version"] != 1:
        raise ValueError("Unknown model request schema")
    device = torch.device(request["device"])
    if device.type == "cuda" and not torch.cuda.is_available():
        raise ModuleNotFoundError("CUDA is unavailable in the configured PyTorch installation")
    if device.type == "cpu":
        torch.set_num_threads(min(os.cpu_count() or 1, 8))
    regional = request["backend"] in ("wam", "safire")
    if request["backend"] not in ("catnet2", "wam", "safire"):
        import transformers
        transformers.utils.logging.disable_progress_bar()
    raw = sys.stdin.buffer.read()
    if request["backend"] == "catnet2":
        split = request["raster_bytes"]
        request["_coefficients"], raw = raw[split:], raw[:split]
    with Image.open(io.BytesIO(raw)) as loaded:
        image = loaded.convert("RGB")
    if image.size != (request["width"], request["height"]):
        raise ValueError("Input raster dimensions do not match the request")
    artifacts = request["artifacts"]
    if request["backend"] == "univfd":
        artifacts = [item for item in artifacts if item["file"] != "fc_weights.pth"]
    with snapshot(artifacts, request_file.parent) as path, torch.inference_mode():
        backend = run_region_model if regional else BACKENDS[request["backend"]]
        result = backend(image, path, request, device)
    if isinstance(result, dict):
        result["schema_version"] = 1
    return result


if __name__ == "__main__":
    try:
        with contextlib.redirect_stdout(sys.stderr):
            result = main()
        if isinstance(result, bytes):
            sys.stdout.buffer.write(result)
        else:
            print(json.dumps(result, ensure_ascii=True, allow_nan=False))
    except (ImportError, ModuleNotFoundError) as error:
        print(f"Model dependency unavailable: {error}", file=sys.stderr)
        sys.exit(3)

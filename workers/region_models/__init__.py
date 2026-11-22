"""Offline WAM and SAFIRE inference using the accompanying pinned architectures."""

import json
import struct
import zipfile

import numpy as np
import torch
from torch import nn
from torch.nn import functional as F


def state_dict(path):
    return torch.load(path, map_location="cpu", weights_only=True, mmap=zipfile.is_zipfile(path))


def rgb_tensor(image, device):
    return torch.from_numpy(np.asarray(image).copy()).permute(2, 0, 1)[None].to(device=device, dtype=torch.float32)


def maps_response(scores, labels, size, metadata):
    if not torch.isfinite(scores).all():
        raise ValueError("Non-finite region scores")
    scores = F.interpolate(scores[None, None], size, mode="bilinear", align_corners=False)[0, 0]
    labels = F.interpolate(labels[None, None].float(), size, mode="nearest-exact")[0, 0].to(torch.uint8)
    score_bytes = np.rint(scores.clamp(0, 1).cpu().numpy() * 65535).astype("<u2").tobytes()
    header = json.dumps({"schema_version": 1, **metadata}, allow_nan=False, separators=(",", ":")).encode("utf-8")
    return struct.pack("<I", len(header)) + header + score_bytes + labels.cpu().numpy().tobytes()


def cluster_watermarks(score, logits, request):
    active = np.flatnonzero(score.reshape(-1) >= request["threshold"])
    messages = logits.reshape(32, -1)[:, active].T
    codes = np.packbits(messages > 0, axis=1, bitorder="big").copy().view(">u4").reshape(-1).astype(np.uint32)
    unique, inverse, counts = np.unique(codes, return_inverse=True, return_counts=True)
    inverse = inverse.reshape(-1)
    order = np.argsort(-counts, kind="stable")
    labels = np.zeros(score.size, dtype=np.uint8)
    assignments = np.zeros(unique.size, dtype=np.uint8)
    processed = np.zeros(unique.size, dtype=bool)
    popcount = np.array([i.bit_count() for i in range(256)], dtype=np.uint8)
    found = []
    for seed in order[:512]:
        if processed[seed]:
            continue
        xor = np.ascontiguousarray(unique ^ unique[seed]).view(np.uint8).reshape(-1, 4)
        group = (popcount[xor].sum(1) <= request["hamming_tolerance"]) & (assignments == 0)
        processed[seed] = True
        if counts[group].sum() < request["min_detection_pixels"]:
            continue
        selected = group[inverse]
        found.append("".join("1" if v > 0 else "0" for v in messages[selected].mean(0)))
        assignments[group] = len(found)
        processed[group] = True
        if len(found) == request["max_messages"]:
            break
    labels[active] = assignments[inverse]
    return labels.reshape(score.shape), found


def wam(image, path, request, device):
    from .wam.vit import ImageEncoderViT
    from .wam.pixel_decoder import PixelDecoder

    with torch.device("meta"):
        detector = nn.Module()
        detector.image_encoder = ImageEncoderViT(img_size=256, embed_dim=768, out_chans=768, depth=12,
            num_heads=12, patch_size=16, global_attn_indexes=[2, 5, 8, 11], window_size=8,
            mlp_ratio=4, qkv_bias=True, use_rel_pos=True)
        detector.pixel_decoder = PixelDecoder(upscale_stages=[4, 2, 2], embed_dim=768, nbits=32,
                                              sigmoid_output=False, upscale_type="bilinear")
    checkpoint = state_dict(path / "wam_mit.pth")
    detector.load_state_dict({name.removeprefix("detector."): tensor for name, tensor in checkpoint.items()
                              if name.startswith("detector.")}, strict=True, assign=True)
    del checkpoint
    detector.eval().to(device)
    pixels = rgb_tensor(image, device) / 255
    mean = pixels.new_tensor([0.485, 0.456, 0.406])[None, :, None, None]
    std = pixels.new_tensor([0.229, 0.224, 0.225])[None, :, None, None]
    pixels = F.interpolate((pixels - mean) / std, (256, 256), mode="bilinear", align_corners=False, antialias=True)
    logits = detector.pixel_decoder(detector.image_encoder(pixels))[0]
    if logits.shape != (33, 256, 256) or not torch.isfinite(logits).all():
        raise ValueError("Invalid WAM logits")
    score = logits[0].sigmoid()
    labels, messages = cluster_watermarks(score.cpu().numpy(), logits[1:].cpu().numpy(), request)
    return maps_response(score, torch.from_numpy(labels).to(device), (image.height, image.width), {"messages": messages})


def safire_model(path, device):
    from functools import partial
    from .safire.image_encoder_with_adaptor import ImageEncoderViTAdaptor
    from .safire.prompt_encoder import PromptEncoder
    from .safire.mask_decoder import MaskDecoder
    from .safire.transformer import TwoWayTransformer

    with torch.device("meta"):
        model = nn.Module()
        model.image_encoder = ImageEncoderViTAdaptor(img_size=1024, patch_size=16, embed_dim=768,
            depth=12, num_heads=12, mlp_ratio=4, out_chans=256, qkv_bias=True, use_rel_pos=True,
            norm_layer=partial(nn.LayerNorm, eps=1e-6), global_attn_indexes=[2, 5, 8, 11],
            window_size=14, adaptor_scale_factor=4)
        model.prompt_encoder = PromptEncoder(embed_dim=256, image_embedding_size=(64, 64),
                                             input_image_size=(1024, 1024), mask_in_chans=16)
        model.mask_decoder = MaskDecoder(transformer_dim=256,
            transformer=TwoWayTransformer(depth=2, embedding_dim=256, mlp_dim=2048, num_heads=8),
            num_multimask_outputs=3, iou_head_depth=3, iou_head_hidden_dim=256)
    checkpoint = state_dict(path / "safire.pth")
    model.load_state_dict({name.removeprefix("module."): tensor for name, tensor in checkpoint["model"].items()},
                          strict=True, assign=True)
    return model.eval().to(device)


def cosine_clusters(features, confidences, count):
    features = F.normalize(features.float(), dim=1)
    seeds = [int(confidences.argmax())]
    for _ in range(1, count):
        distance = (features @ features[seeds].T).amax(1)
        distance[seeds] = torch.inf
        seeds.append(int(distance.argmin()))
    centers = features[seeds]
    previous = None
    for _ in range(32):
        groups = (features @ centers.T).argmax(1)
        if previous is not None and torch.equal(previous, groups):
            break
        previous = groups
        means = torch.zeros_like(centers).index_add_(0, groups, features)
        centers = torch.where(means.norm(dim=1, keepdim=True) > 0, F.normalize(means, dim=1), centers)
    return groups


def safire(image, path, request, device):
    from PIL import Image

    model = safire_model(path, device)
    pixels = rgb_tensor(image.resize((1024, 1024), Image.Resampling.BILINEAR), device)
    mean = pixels.new_tensor([123.675, 116.28, 103.53])[None, :, None, None]
    std = pixels.new_tensor([58.395, 57.12, 57.375])[None, :, None, None]
    features = model.image_encoder((pixels - mean) / std)
    if not torch.isfinite(features).all():
        raise ValueError("Non-finite SAFIRE encoder features")
    side = request["points_per_side"]
    axis = (torch.arange(side, device=device) + 0.5) * (1024.0 / side)
    y, x = torch.meshgrid(axis, axis, indexing="ij")
    points = torch.stack((x, y), dim=-1).reshape(-1, 1, 2)
    masks, qualities, vectors = [], [], []
    position = model.prompt_encoder.get_dense_pe()
    for batch in points.split(request["points_per_batch"]):
        prompt_labels = torch.ones(batch.shape[:2], dtype=torch.int32, device=device)
        sparse, dense = model.prompt_encoder(points=(batch, prompt_labels), boxes=None, masks=None)
        logits, iou = model.mask_decoder(image_embeddings=features, image_pe=position, sparse_prompt_embeddings=sparse,
                                         dense_prompt_embeddings=dense, multimask_output=False)
        mask = F.interpolate(logits, (64, 64), mode="bilinear", align_corners=False)[:, 0] > 0
        weights = mask.flatten(1).float()
        mass = weights.sum(1)
        valid = (mass > 0) & torch.isfinite(iou[:, 0]) & torch.isfinite(logits.flatten(1)).all(1)
        masks.append(logits[valid, 0])
        qualities.append(iou[valid, 0])
        vectors.append((weights[valid] @ features[0].flatten(1).T) / mass[valid, None])
    masks, qualities, vectors = torch.cat(masks), torch.cat(qualities), torch.cat(vectors)
    if not qualities.numel():
        empty = features.new_zeros((256, 256))
        return maps_response(empty, empty, (image.height, image.width), {"sources": 0})
    groups = cosine_clusters(vectors, qualities, min(request["max_sources"], vectors.shape[0]))
    selected = []
    for group in groups.unique(sorted=True):
        selected.append(int(qualities.masked_fill(groups != group, -torch.inf).argmax()))
    combined = masks[selected].softmax(0)
    score, labels = combined.max(0)
    return maps_response(score, labels + 1, (image.height, image.width), {"sources": len(selected)})

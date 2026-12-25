#!/usr/bin/env python3
"""Verify 1:1 millimeter registration of rendered orthographic matte-black ENIG PCB images
against EasyEDA Pro `pcb/spec/routed_layout.json` pad coordinates.

Checks:
  1. Exact dimensions 1620 x 1680 px (30 px/mm for 54.0 x 56.0 mm board).
  2. Binary-segmented ENIG gold pad centroids on BOTH top and bottom ortho renders
     align within <= 1.5 px (0.05 mm) of `routed_layout.json` pad centers.
"""

from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
LAYOUT_PATH = ROOT / "pcb" / "spec" / "routed_layout.json"
TEX_DIR = ROOT / "out" / "textures"

BOARD_W = 54.0
BOARD_H = 56.0
PX_PER_MM = 30.0
EXPECTED_SIZE = (int(round(BOARD_W * PX_PER_MM)), int(round(BOARD_H * PX_PER_MM)))
MAX_ERR_PX = 1.5


def verify_side(side: str, img_path: Path, layout: dict) -> tuple[bool, dict]:
    if not img_path.exists():
        raise FileNotFoundError(f"Missing ortho render: {img_path}")

    im = Image.open(img_path).convert("RGB")
    if im.size != EXPECTED_SIZE:
        raise AssertionError(f"{img_path.name}: expected size {EXPECTED_SIZE}, got {im.size}")

    arr = np.asarray(im, dtype=np.int16)
    H, W, _ = arr.shape
    target_layer = 1 if side == "top" else 2
    flip_x = side == "bot"

    pads = [p for p in layout.get("pads", []) if int(p["layer"]) in (target_layer, 11, 12)]

    # Precompute expected pixel coords for neighbor-safe crop sizing
    pad_meta = []
    for p in pads:
        ux = (BOARD_W - float(p["x"])) if flip_x else float(p["x"])
        u_exp = ux * PX_PER_MM
        v_exp = (BOARD_H - float(p["y"])) * PX_PER_MM
        pw = float(p["w"])
        ph = float(p["h"])
        rot = float(p.get("rot", 0.0)) % 180.0
        if abs(rot - 90.0) < 15.0:
            pw, ph = ph, pw
        pad_meta.append((p, u_exp, v_exp, pw * PX_PER_MM, ph * PX_PER_MM))

    errors: list[tuple[float, float, float, str, int]] = []
    skipped = 0

    for idx, (p, u_exp, v_exp, pw_px, ph_px) in enumerate(pad_meta):
        # Compute safe crop margin so adjacent pads (e.g. U2 SOIC-8) never enter the window
        min_dx_gap = 6.0
        min_dy_gap = 6.0
        for j, (_, u2, v2, pw2, ph2) in enumerate(pad_meta):
            if j == idx:
                continue
            du = abs(u2 - u_exp)
            dv = abs(v2 - v_exp)
            if dv < 0.5 * (ph_px + ph2) + 4.0:
                gap_x = du - 0.5 * (pw_px + pw2)
                if gap_x > 0:
                    min_dx_gap = min(min_dx_gap, gap_x * 0.45)
            if du < 0.5 * (pw_px + pw2) + 4.0:
                gap_y = dv - 0.5 * (ph_px + ph2)
                if gap_y > 0:
                    min_dy_gap = min(min_dy_gap, gap_y * 0.45)

        mx = max(2.0, min(5.0, min_dx_gap))
        my = max(2.0, min(5.0, min_dy_gap))
        x0 = max(0, int(math.floor(u_exp - 0.5 * pw_px - mx)))
        x1 = min(W, int(math.ceil(u_exp + 0.5 * pw_px + mx)))
        y0 = max(0, int(math.floor(v_exp - 0.5 * ph_px - my)))
        y1 = min(H, int(math.ceil(v_exp + 0.5 * ph_px + my)))

        crop = arr[y0:y1, x0:x1]
        r, g, b = crop[..., 0], crop[..., 1], crop[..., 2]
        # Warm metallic ENIG gold mask (excludes white silkscreen where r-b is small and dark matte-black mask)
        gold_mask = (r >= 105) & (g >= 78) & ((r - b) >= 32) & ((g - b) >= 16)
        count = int(gold_mask.sum())
        if count < 15:
            skipped += 1
            continue

        ys, xs = np.nonzero(gold_mask)
        # Pixel center convention: pixel index k covers [k, k+1], center at k + 0.5
        u_det = float(x0 + xs.mean() + 0.5)
        v_det = float(y0 + ys.mean() + 0.5)
        du = u_det - u_exp
        dv = v_det - v_exp
        err = math.hypot(du, dv)
        label = f"{p['ref']}.{p.get('num', '?')}"
        errors.append((err, du, dv, label, count))

    errors.sort(key=lambda t: t[0], reverse=True)
    errs = np.array([e[0] for e in errors], dtype=np.float64)
    dus = np.array([e[1] for e in errors], dtype=np.float64)
    dvs = np.array([e[2] for e in errors], dtype=np.float64)

    stats = {
        "side": side,
        "checked": len(errors),
        "skipped": skipped,
        "mean_px": float(errs.mean()),
        "median_px": float(np.median(errs)),
        "p95_px": float(np.percentile(errs, 95)),
        "max_px": float(errs.max()),
        "mean_dx_px": float(dus.mean()),
        "mean_dy_px": float(dvs.mean()),
        "worst": errors[:5],
    }

    ok = stats["max_px"] <= MAX_ERR_PX and stats["skipped"] == 0
    print(
        f"[VERIFY {side.upper()}] checked={stats['checked']} skipped={stats['skipped']} "
        f"mean={stats['mean_px']:.3f}px ({stats['mean_px']/PX_PER_MM:.4f}mm) "
        f"median={stats['median_px']:.3f}px p95={stats['p95_px']:.3f}px "
        f"max={stats['max_px']:.3f}px bias=({stats['mean_dx_px']:+.3f}, {stats['mean_dy_px']:+.3f})px "
        f"-> {'PASS' if ok else 'FAIL'}"
    )
    for err, du, dv, lbl, cnt in stats["worst"]:
        print(f"    worst: {lbl:18s} err={err:.3f}px (dx={du:+.2f}, dy={dv:+.2f}, gold_px={cnt})")
    return ok, stats


def main() -> int:
    layout = json.loads(LAYOUT_PATH.read_text(encoding="utf-8"))
    ok_top, _ = verify_side("top", TEX_DIR / "pcb_black_top_ortho.png", layout)
    ok_bot, _ = verify_side("bot", TEX_DIR / "pcb_black_bot_ortho.png", layout)
    return 0 if (ok_top and ok_bot) else 1


if __name__ == "__main__":
    raise SystemExit(main())

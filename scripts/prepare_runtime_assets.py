#!/usr/bin/env python3
"""Stage and verify runtime-only assets for spire-project.

Follows GEMINI.md Section 6 & Section 7:
- Stages clean runtime assets into assets/runtime/ without modifying source assets.
- Generates assets/runtime/vfx/v2_lookup.json with stable ASCII keys.
- Verifies all staged files, PNG dimensions, timeline durations, icon atlas bounds,
  WAV headers, and duplicate keys.
- Writes traceable inventory to docs/asset_manifest.json.
"""

from __future__ import annotations

import argparse
import json
import math
import shutil
import struct
import sys
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parent.parent
RUNTIME_ROOT = REPO_ROOT / "assets" / "runtime"
DOCS_MANIFEST_PATH = REPO_ROOT / "docs" / "asset_manifest.json"
EXTERNAL_ICONS_ROOT = REPO_ROOT.parent / "素材库" / "05-战斗UI图标"

# Scene ID, display name, track title, bundled MP3, fallback ambience (AudioManager::kBgmSpecs).
BGM_TRACKS = (
    ("bgm.main_menu", "主菜单", "Into the Unknown", "into_the_unknown.mp3", "abyss.wav"),
    ("bgm.char_select", "角色选择", "Engi (Explore)", "engi_explore.mp3", "water.wav"),
    ("bgm.map", "服务器地图", "Deepspace (Explore)", "deepspace_explore.mp3", "room.wav"),
    ("bgm.battle_normal", "普通战", "Debris (Battle)", "debris_battle.mp3", "room.wav"),
    ("bgm.elite_monopolist", "算力垄断者", "Advance Australia", "advance_australia.mp3", "core.wav"),
    ("bgm.elite_paranoid", "安全偏执狂", "The Ambush", "the_ambush.mp3", "core.wav"),
    ("bgm.elite_twins", "双子训练师", "The Swindle", "the_swindle.mp3", "core.wav"),
    ("bgm.campfire_doubao", "豆包营火", "Civil (Explore)", "civil_explore.mp3", "coolant.wav"),
    ("bgm.campfire_white_dragon", "白龙娘营火", "Shallows", "shallows.mp3", "coolant.wav"),
    ("bgm.campfire_cat_girl", "猫娘营火", "Good Riddance", "good_riddance.mp3", "water.wav"),
    ("bgm.boss_dario_p1", "达里奥一阶段", "Something Big Is Coming", "something_big_is_coming.mp3", "core.wav"),
    ("bgm.boss_dario_p2", "达里奥二阶段", "Battlefield Classic Theme – Mayhem View", "bf_mayhem_view.mp3", "core.wav"),
    ("bgm.victory", "第一章通关", "Battle Victorious", "battle_victorious.mp3", "water.wav"),
)

ACTORS: dict[str, str] = {
    "cache_hermit_crab": "assets/素材参考/第一章深海机房/小怪/缓存寄居蟹",
    "retry_jellyfish": "assets/素材参考/第一章深海机房/小怪/重试水母",
    "patch_octopus": "assets/素材参考/第一章深海机房/小怪/补丁章鱼",
    "concurrent_operator": "assets/素材参考/第一章深海机房/小怪/并发接线员",
    "archive_destroyer": "assets/素材参考/第一章深海机房/小怪/古籍毁灭者",
    "compute_monopolist": "assets/素材参考/第一章深海机房/精英/E01与E03/算力垄断者",
    "security_paranoid": "assets/素材参考/第一章深海机房/精英/E02/安全偏执狂",
    "twins_combined": "assets/素材参考/第一章深海机房/精英/E01与E03/双子训练师",
    "twins_discriminator": "assets/素材参考/第一章深海机房/精英/E01与E03/判别器",
    "twins_generator": "assets/素材参考/第一章深海机房/精英/E01与E03/生成器",
    "boss_dario": "assets/素材参考/第一章深海机房/首领与营火商人/达里奥",
    "merchant_white_dragon": "assets/素材参考/第一章深海机房/首领与营火商人/GPT白龙娘",
    "merchant_cat_girl": "assets/素材参考/第一章深海机房/首领与营火商人/Gemini猫娘",
    "merchant_doubao": "assets/素材参考/第一章深海机房/首领与营火商人/红围巾豆包",
}

STATIC_ENEMIES: dict[str, str] = {
    "compliance_sentinel": "assets/enemies/compliance_sentinel/sprites",
    "ban_enforcer": "assets/enemies/ban_enforcer/sprites",
}

STATIC_POSES = ("idle.png", "attack.png", "hurt.png", "defeat.png")

PLAYER_CHARACTERS: dict[str, str] = {
    "big_fat_fish": "assets/characters/big_fat_fish",
    "small_fat_fish": "assets/characters/small_fat_fish",
}

PLAYER_POSES = ("idle.png", "attack.png", "guard.png", "skill.png", "hurt.png", "defeat.png")

# Card title (from V2 manifest.json) -> base cardDefId (from OfficialCards.cpp)
CARD_TITLE_TO_ID: dict[str, str] = {
    "提示词越狱": "prompt_jailbreak",
    "MoE 稀疏激活": "moe_sparse_activation",
    "零元蒸馏": "zero_cost_distillation",
    "算力反冲": "compute_recoil",
    "深度思考": "deep_thinking",
    "思维链爆发": "reasoning_burst",
    "反向代理": "reverse_proxy",
    "多机冗余": "machine_redundancy",
    "物理拔线": "physical_disconnect",
    "本地私有化": "on_premise",
    "注意力检索": "attention_retrieval",
    "上下文回溯": "context_rollback",
    "数据投毒": "data_poisoning",
    "闭源崩塌": "closed_source_collapse",
    "开源盛世": "open_source_prosperity",
    "开源裂变": "open_source_fission",
    "持续微调": "continuous_finetuning",
    "权重泄露": "weight_leak",
    "Token 冲击": "token_strike",
    "防火墙": "firewall",
    "浅层思考": "shallow_thinking",
    "幻觉诱导": "hallucination_induction",
    "弹性扩容": "elastic_scaling",
    "量化压缩": "quantized_compression",
    "热补丁": "hot_patch",
    "并发洪流": "concurrency_flood",
    "KV 缓存复用": "kv_cache_reuse",
    "API 破限": "api_limit_break",
}

# Exact enemy actionKey -> V2 manifest clip file stem
ENEMY_ACTION_KEYS: dict[str, str] = {
    "compliance_sentinel_routine": "合规审查哨兵_例行审查",
    "cache_hermit_crab_write": "缓存寄居蟹_缓存写入",
    "cache_hermit_crab_release": "缓存寄居蟹_缓存释放",
    "retry_jellyfish_1": "重试水母_一灯 · 触须甩击",
    "retry_jellyfish_2": "重试水母_二灯 · 触须甩击",
    "retry_jellyfish_3": "重试水母_三灯 · 触须甩击",
    "concurrent_operator_answer": "并发接线员_接听来电",
    "concurrent_operator_overload": "并发接线员_过载甩击",
    "concurrent_operator_disconnect": "并发接线员_断线",
    "archive_destroyer_scan": "古籍毁灭者_古籍扫描",
    "archive_destroyer_devour": "古籍毁灭者_数据吞噬与知识输出",
    "archive_destroyer_distill": "古籍毁灭者_暴力蒸馏",
    "patch_octopus_support": "补丁章鱼_紧急热补丁",
    "patch_octopus_whip": "补丁章鱼_胶带抽击",
    "ban_enforcer_normal": "封号卫士_通常攻击",
    "ban_enforcer_heavy": "封号卫士_半血重击",
    "compute_monopolist_matmul": "算力垄断者_矩阵乘法",
    "compute_monopolist_expand": "算力垄断者_扩建数据中心",
    "compute_monopolist_infer": "算力垄断者_暴力推理",
    "compute_monopolist_oom": "算力垄断者_显存溢出",
    "security_paranoid_counter": "安全偏执狂_平板反击",
    "security_paranoid_alert": "安全偏执狂_警戒升级",
    "security_paranoid_ban": "安全偏执狂_封禁",
    "security_paranoid_ban_broken": "安全偏执狂_封禁（破盾）",
    "twins_discriminator_heavy": "判别器_评分牌重击",
    "twins_discriminator_eval": "判别器_质量评估",
    "twins_discriminator_rage": "判别器_离线暴走",
    "twins_generator_shield": "生成器_合成数据",
    "twins_generator_attack": "生成器_批量生成",
    "twins_generator_rage": "生成器_离线暴走",
    "boss_dario_statement": "达里奥_万字安全声明",
    "boss_dario_evict": "达里奥_地区全面清退",
    "boss_dario_punch": "达里奥_合规铁拳",
    "boss_dario_shift": "达里奥_半血 · 解除限制",
    "boss_dario_suspend": "达里奥_终极封号令",
    "boss_dario_audit": "达里奥_紧急审查",
    "boss_dario_armor": "达里奥_安全协议升级",
    "boss_dario_lockdown": "达里奥_全区封禁",
}

V2_SRC_DIR = REPO_ROOT / "assets" / "素材参考" / "战斗特效" / "透明序列"
V3_SRC_DIR = REPO_ROOT / "assets" / "素材参考" / "战斗特效" / "系统特效-V3"
SFX_SRC_DIR = REPO_ROOT / "assets" / "素材参考" / "音效库"


def read_json(path: Path) -> Any:
    return json.loads(path.read_text(encoding="utf-8"))


def write_json(path: Path, data: Any) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def parse_png_dimensions(path: Path) -> tuple[int, int]:
    with path.open("rb") as f:
        header = f.read(24)
    if len(header) < 24 or header[:8] != b"\x89PNG\r\n\x1a\n" or header[12:16] != b"IHDR":
        raise ValueError(f"Invalid PNG header: {path}")
    width, height = struct.unpack(">II", header[16:24])
    return width, height


def verify_wav_header(path: Path) -> None:
    with path.open("rb") as f:
        header = f.read(12)
    if len(header) < 12 or header[:4] != b"RIFF" or header[8:12] != b"WAVE":
        raise ValueError(f"Invalid WAV header: {path}")


def copy_file(src: Path, dst: Path) -> None:
    if not src.is_file():
        raise FileNotFoundError(f"Missing source file: {src}")
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)


def build_v2_lookup(v2_manifest: dict[str, Any]) -> dict[str, Any]:
    cards: dict[str, dict[str, Any]] = {}
    enemy_actions: dict[str, dict[str, Any]] = {}
    stem_to_action_key = {stem: key for key, stem in ENEMY_ACTION_KEYS.items()}

    for idx, clip in enumerate(v2_manifest["clips"]):
        group = clip["group"]
        title = clip["title"]
        file_name = clip["file"]
        entry = {
            "index": idx,
            "file": file_name,
            "title": title,
            "group": group,
            "target": clip.get("target", ""),
            "durationMs": clip["durationMs"],
            "impactMs": clip.get("impactMs", []),
        }
        if group in ("大肥鱼", "小肥鱼", "通用"):
            is_plus = title.endswith("+")
            base_title = title[:-1] if is_plus else title
            base_id = CARD_TITLE_TO_ID.get(base_title)
            if not base_id:
                raise ValueError(f"Unmapped card title in V2 manifest: {title!r}")
            card_id = f"{base_id}+" if is_plus else base_id
            if card_id in cards:
                raise ValueError(f"Duplicate cardDefId in V2 lookup: {card_id}")
            cards[card_id] = entry
        else:
            stem = Path(file_name).stem
            action_key = stem_to_action_key.get(stem)
            if not action_key:
                raise ValueError(f"Unmapped enemy clip file stem in V2 manifest: {stem!r}")
            if action_key in enemy_actions:
                raise ValueError(f"Duplicate enemy actionKey in V2 lookup: {action_key}")
            enemy_actions[action_key] = entry

    missing_enemy_keys = set(ENEMY_ACTION_KEYS) - set(enemy_actions)
    if missing_enemy_keys:
        raise ValueError(f"Missing expected enemy actionKeys: {sorted(missing_enemy_keys)}")

    return {"cards": cards, "enemyActions": enemy_actions}


def stage_assets() -> None:
    if RUNTIME_ROOT.exists():
        shutil.rmtree(RUNTIME_ROOT)
    RUNTIME_ROOT.mkdir(parents=True, exist_ok=True)

    # a. Actors (animated enemies, boss, merchants)
    for stable_id, rel_src in ACTORS.items():
        src_dir = REPO_ROOT / rel_src
        dst_dir = RUNTIME_ROOT / "actors" / stable_id
        tl_src = src_dir / "timeline.json"
        tl_data = read_json(tl_src)
        copy_file(tl_src, dst_dir / "timeline.json")

        referenced_frames: set[str] = set()
        for clip in tl_data.get("clips", []):
            for frame_entry in clip.get("frames", []):
                referenced_frames.add(frame_entry[0])

        for frame_name in sorted(referenced_frames):
            copy_file(src_dir / "frames" / f"{frame_name}.png", dst_dir / "frames" / f"{frame_name}.png")

    # b. V2 Combat VFX
    v2_dst = RUNTIME_ROOT / "vfx" / "v2"
    v2_manifest = read_json(V2_SRC_DIR / "manifest.json")
    copy_file(V2_SRC_DIR / "manifest.json", v2_dst / "manifest.json")
    v2_files = sorted({clip["file"] for clip in v2_manifest["clips"]})
    for fname in v2_files:
        copy_file(V2_SRC_DIR / fname, v2_dst / fname)
    v2_lookup = build_v2_lookup(v2_manifest)
    write_json(RUNTIME_ROOT / "vfx" / "v2_lookup.json", v2_lookup)

    # c. V3 System VFX & Digits
    v3_dst = RUNTIME_ROOT / "vfx" / "v3"
    v3_manifest = read_json(V3_SRC_DIR / "manifest.json")
    copy_file(V3_SRC_DIR / "manifest.json", v3_dst / "manifest.json")
    v3_files = sorted({clip["file"] for clip in v3_manifest["clips"]})
    for fname in v3_files:
        copy_file(V3_SRC_DIR / fname, v3_dst / fname)
    digits_file = v3_manifest["digits"]["file"]
    copy_file(V3_SRC_DIR / digits_file, v3_dst / digits_file)

    # d. Battle UI Icons
    icons_dst = RUNTIME_ROOT / "icons"
    icons_manifest = read_json(EXTERNAL_ICONS_ROOT / "manifest.json")
    copy_file(EXTERNAL_ICONS_ROOT / "manifest.json", icons_dst / "manifest.json")
    for size_key, atlas_info in icons_manifest["atlas"].items():
        rel_atlas = atlas_info["file"]
        copy_file(EXTERNAL_ICONS_ROOT / rel_atlas, icons_dst / rel_atlas)

    # e. V2 SFX
    sfx_dst = RUNTIME_ROOT / "sfx"
    sfx_manifest = read_json(SFX_SRC_DIR / "manifest.json")
    copy_file(SFX_SRC_DIR / "manifest.json", sfx_dst / "manifest.json")
    copy_file(SFX_SRC_DIR / "来源与用途.csv", sfx_dst / "来源与用途.csv")
    for cue in sfx_manifest:
        rel_wav = cue["file"]
        copy_file(SFX_SRC_DIR / rel_wav, sfx_dst / rel_wav)


def verify_assets() -> dict[str, Any]:
    errors: list[str] = []

    def check(cond: bool, msg: str) -> None:
        if not cond:
            errors.append(msg)

    # 1. Verify Actors
    actor_counts: dict[str, int] = {}
    for stable_id in ACTORS:
        actor_dir = RUNTIME_ROOT / "actors" / stable_id
        tl_path = actor_dir / "timeline.json"
        if not tl_path.is_file():
            errors.append(f"Missing timeline.json for {stable_id}")
            continue
        tl = read_json(tl_path)
        check(tl.get("width", 0) > 0 and tl.get("height", 0) > 0, f"{stable_id}: invalid timeline dimensions")
        if "baseline" in tl:
            check(tl["baseline"] > 0, f"{stable_id}: invalid baseline")

        seen_clip_ids: set[str] = set()
        referenced_frames: set[str] = set()
        for clip in tl.get("clips", []):
            cid = clip.get("id", "")
            check(bool(cid), f"{stable_id}: empty clip id")
            check(cid not in seen_clip_ids, f"{stable_id}: duplicate clip id {cid!r}")
            seen_clip_ids.add(cid)
            frames = clip.get("frames", [])
            check(len(frames) > 0, f"{stable_id}: clip {cid!r} has 0 frames")
            for f_entry in frames:
                fname, dur = f_entry[0], f_entry[1]
                check(isinstance(dur, (int, float)) and dur > 0, f"{stable_id}: clip {cid!r} frame {fname!r} invalid duration {dur}")
                referenced_frames.add(fname)
                fpath = actor_dir / "frames" / f"{fname}.png"
                if not fpath.is_file():
                    errors.append(f"{stable_id}: missing frame PNG {fpath}")
                else:
                    try:
                        parse_png_dimensions(fpath)
                    except Exception as exc:
                        errors.append(str(exc))
        actor_counts[stable_id] = len(referenced_frames)

    # Verify static enemies and player characters
    for enemy_id, rel_dir in STATIC_ENEMIES.items():
        for pose in STATIC_POSES:
            p = REPO_ROOT / rel_dir / pose
            if not p.is_file():
                errors.append(f"Missing static enemy sprite: {p}")
            else:
                try:
                    parse_png_dimensions(p)
                except Exception as exc:
                    errors.append(str(exc))

    for char_id, rel_dir in PLAYER_CHARACTERS.items():
        for pose in PLAYER_POSES:
            p = REPO_ROOT / rel_dir / pose
            if not p.is_file():
                errors.append(f"Missing player character sprite: {p}")
            else:
                try:
                    parse_png_dimensions(p)
                except Exception as exc:
                    errors.append(str(exc))

    # 2. Verify V2 Combat VFX & v2_lookup.json
    v2_dir = RUNTIME_ROOT / "vfx" / "v2"
    v2_manifest_path = v2_dir / "manifest.json"
    v2_lookup_path = RUNTIME_ROOT / "vfx" / "v2_lookup.json"
    v2_unique_files: set[str] = set()
    if not v2_manifest_path.is_file():
        errors.append("Missing runtime V2 manifest.json")
    else:
        v2_m = read_json(v2_manifest_path)
        cell_w, cell_h, cols = v2_m["width"], v2_m["height"], v2_m["columns"]
        dim_cache: dict[str, tuple[int, int]] = {}
        for idx, clip in enumerate(v2_m["clips"]):
            fname = clip["file"]
            v2_unique_files.add(fname)
            fpath = v2_dir / fname
            if not fpath.is_file():
                errors.append(f"Missing V2 sprite sheet: {fpath}")
                continue
            if fname not in dim_cache:
                try:
                    dim_cache[fname] = parse_png_dimensions(fpath)
                except Exception as exc:
                    errors.append(str(exc))
                    continue
            img_w, img_h = dim_cache[fname]
            n_frames = len(clip["frameStartMs"])
            needed_rows = math.ceil(n_frames / cols)
            check(img_w == cols * cell_w, f"V2 {fname} (clip {idx}): width {img_w} != {cols}*{cell_w}")
            check(img_h >= needed_rows * cell_h, f"V2 {fname} (clip {idx}): height {img_h} < {needed_rows}*{cell_h}")
            check(clip["durationMs"] > 0, f"V2 clip {idx} invalid durationMs")

        if not v2_lookup_path.is_file():
            errors.append("Missing runtime v2_lookup.json")
        else:
            v2_lookup = read_json(v2_lookup_path)
            cards = v2_lookup.get("cards", {})
            enemy_actions = v2_lookup.get("enemyActions", {})
            check(len(cards) == 56, f"Expected 56 card entries in v2_lookup.json, got {len(cards)}")
            check(len(enemy_actions) == 38, f"Expected 38 enemyActions in v2_lookup.json, got {len(enemy_actions)}")
            for k, entry in {**cards, **enemy_actions}.items():
                idx = entry["index"]
                check(0 <= idx < len(v2_m["clips"]), f"v2_lookup {k}: index {idx} out of range")
                check((v2_dir / entry["file"]).is_file(), f"v2_lookup {k}: missing file {entry['file']}")

    # 3. Verify V3 System VFX & Digits
    v3_dir = RUNTIME_ROOT / "vfx" / "v3"
    v3_manifest_path = v3_dir / "manifest.json"
    v3_unique_files: set[str] = set()
    if not v3_manifest_path.is_file():
        errors.append("Missing runtime V3 manifest.json")
    else:
        v3_m = read_json(v3_manifest_path)
        cell_w, cell_h, cols = v3_m["width"], v3_m["height"], v3_m["columns"]
        seen_v3_files: set[str] = set()
        for idx, clip in enumerate(v3_m["clips"]):
            fname = clip["file"]
            check(fname not in seen_v3_files, f"V3 duplicate clip file: {fname}")
            seen_v3_files.add(fname)
            v3_unique_files.add(fname)
            fpath = v3_dir / fname
            if not fpath.is_file():
                errors.append(f"Missing V3 sprite sheet: {fpath}")
                continue
            try:
                img_w, img_h = parse_png_dimensions(fpath)
                n_frames = len(clip["frameStartMs"])
                needed_rows = math.ceil(n_frames / cols)
                check(img_w == cols * cell_w, f"V3 {fname}: width {img_w} != {cols}*{cell_w}")
                check(img_h >= needed_rows * cell_h, f"V3 {fname}: height {img_h} < {needed_rows}*{cell_h}")
            except Exception as exc:
                errors.append(str(exc))

        digits = v3_m["digits"]
        digits_path = v3_dir / digits["file"]
        if not digits_path.is_file():
            errors.append(f"Missing V3 digits file: {digits_path}")
        else:
            try:
                dw, dh = parse_png_dimensions(digits_path)
                expected_dw = len(digits["glyphs"]) * digits["width"]
                expected_dh = len(digits["colors"]) * digits["height"]
                check(dw == expected_dw, f"V3 digits.png width {dw} != {expected_dw}")
                check(dh == expected_dh, f"V3 digits.png height {dh} != {expected_dh}")
            except Exception as exc:
                errors.append(str(exc))

    # 4. Verify Battle UI Icons
    icons_dir = RUNTIME_ROOT / "icons"
    icons_manifest_path = icons_dir / "manifest.json"
    icon_count = 0
    if not icons_manifest_path.is_file():
        errors.append("Missing runtime icons/manifest.json")
    else:
        icons_m = read_json(icons_manifest_path)
        atlas_dims: dict[str, tuple[int, int, int]] = {}
        for size_key, info in icons_m["atlas"].items():
            apath = icons_dir / info["file"]
            if not apath.is_file():
                errors.append(f"Missing icon atlas: {apath}")
            else:
                try:
                    aw, ah = parse_png_dimensions(apath)
                    atlas_dims[size_key] = (aw, ah, info["cell"])
                except Exception as exc:
                    errors.append(str(exc))

        seen_icon_keys: set[str] = set()
        for icon in icons_m["icons"]:
            key = icon["key"]
            check(key not in seen_icon_keys, f"Duplicate icon key: {key}")
            seen_icon_keys.add(key)
            col, row = icon["column"], icon["row"]
            for size_key, (aw, ah, cell) in atlas_dims.items():
                check(col >= 0 and (col + 1) * cell <= aw, f"Icon {key} col={col} exceeds atlas/{size_key}.png width {aw}")
                check(row >= 0 and (row + 1) * cell <= ah, f"Icon {key} row={row} exceeds atlas/{size_key}.png height {ah}")
        icon_count = len(icons_m["icons"])

    # 5. Verify V2 SFX
    sfx_dir = RUNTIME_ROOT / "sfx"
    sfx_manifest_path = sfx_dir / "manifest.json"
    sfx_csv_path = sfx_dir / "来源与用途.csv"
    sfx_count = 0
    if not sfx_manifest_path.is_file():
        errors.append("Missing runtime sfx/manifest.json")
    else:
        check(sfx_csv_path.is_file(), "Missing runtime sfx/来源与用途.csv")
        sfx_m = read_json(sfx_manifest_path)
        seen_sfx_ids: set[str] = set()
        for cue in sfx_m:
            cid = cue["id"]
            check(cid not in seen_sfx_ids, f"Duplicate SFX id: {cid}")
            seen_sfx_ids.add(cid)
            wpath = sfx_dir / cue["file"]
            if not wpath.is_file():
                errors.append(f"Missing SFX wav: {wpath}")
            else:
                try:
                    verify_wav_header(wpath)
                except Exception as exc:
                    errors.append(str(exc))
        sfx_count = len(sfx_m)

    # 6. Verify the bundled tracks and their runtime fallback paths.
    seen_bgm_ids: set[str] = set()
    seen_tracks: set[str] = set()
    for bgm_id, _, _, filename, ambient in BGM_TRACKS:
        check(bgm_id not in seen_bgm_ids, f"Duplicate BGM id: {bgm_id}")
        check(filename not in seen_tracks, f"Duplicate BGM file: {filename}")
        seen_bgm_ids.add(bgm_id)
        seen_tracks.add(filename)
        track = REPO_ROOT / "assets" / "bgm" / filename
        check(track.is_file() and track.stat().st_size > 0, f"Missing or empty BGM: {track}")
        check((sfx_dir / "08-ambient" / ambient).is_file(), f"Missing BGM fallback: {ambient}")

    if errors:
        for err in errors:
            print(f"[VERIFY ERROR] {err}", file=sys.stderr)
        raise SystemExit(1)

    return {
        "actors": len(ACTORS),
        "actorFrames": sum(actor_counts.values()),
        "staticEnemies": len(STATIC_ENEMIES),
        "playerCharacters": len(PLAYER_CHARACTERS),
        "v2Clips": 94,
        "v2UniqueSheets": len(v2_unique_files),
        "v3Clips": len(v3_unique_files),
        "uiIcons": icon_count,
        "sfxCues": sfx_count,
        "bgmSlots": len(BGM_TRACKS),
    }


def generate_asset_manifest(summary: dict[str, Any]) -> None:
    assets: list[dict[str, Any]] = []

    # 1. Animated actors and clips
    for stable_id, rel_src in ACTORS.items():
        tl = read_json(RUNTIME_ROOT / "actors" / stable_id / "timeline.json")
        role_usage = (
            "Act 1 boss animation timeline"
            if stable_id.startswith("boss_")
            else "Act 1 campfire merchant animation timeline"
            if stable_id.startswith("merchant_")
            else "Act 1 enemy/elite animation timeline"
        )
        assets.append({
            "id": f"actor.{stable_id}",
            "category": "actor",
            "source": rel_src,
            "runtimePath": f"assets/runtime/actors/{stable_id}/timeline.json",
            "trigger": f"Battle/Campfire spawn for {stable_id}",
            "usage": f"{role_usage} ({len(tl['clips'])} clips)",
            "fallback": "Static idle pose / placeholder silhouette",
            "reservedReason": None,
            "testEntry": "spire_tests / LocalGameSession Act 1 encounter & campfire scenes",
        })
        for clip in tl["clips"]:
            cid = clip["id"]
            reserved = None
            if cid == "demo":
                reserved = "preview-only demo clip"
            elif stable_id == "merchant_doubao" and cid == "upgrade":
                reserved = "merchant_doubao has no upgrade service yet (GEMINI.md Section 5 & 6)"
            assets.append({
                "id": f"actor.{stable_id}.{cid}",
                "category": "actor_clip",
                "source": f"{rel_src}/timeline.json#{cid}",
                "runtimePath": f"assets/runtime/actors/{stable_id}/timeline.json",
                "trigger": f"Actor {stable_id} state/event '{cid}'",
                "usage": f"Timeline clip '{clip.get('title', cid)}' ({len(clip['frames'])} frames)",
                "fallback": f"actor.{stable_id}.idle",
                "reservedReason": reserved,
                "testEntry": "BattleSkin / CampfireMerchantView clip playback",
            })

    # 2. Static enemies & player characters
    for enemy_id, rel_dir in STATIC_ENEMIES.items():
        assets.append({
            "id": f"static_enemy.{enemy_id}",
            "category": "static_enemy",
            "source": rel_dir,
            "runtimePath": rel_dir,
            "trigger": f"Battle spawn & state transitions for {enemy_id}",
            "usage": "4-pose static sprite set (idle, attack, hurt, defeat)",
            "fallback": f"{rel_dir}/idle.png",
            "reservedReason": None,
            "testEntry": "BattleSkin enemy pose mapping",
        })

    for char_id, rel_dir in PLAYER_CHARACTERS.items():
        assets.append({
            "id": f"character.{char_id}",
            "category": "player_character",
            "source": rel_dir,
            "runtimePath": rel_dir,
            "trigger": f"Character select & combat actions for {char_id}",
            "usage": "6-pose character sprite set (idle, attack, guard, skill, hurt, defeat)",
            "fallback": f"{rel_dir}/idle.png",
            "reservedReason": None,
            "testEntry": "BattleSkin player pose mapping",
        })

    # 3. V2 Combat VFX (from v2_lookup.json)
    v2_lookup = read_json(RUNTIME_ROOT / "vfx" / "v2_lookup.json")
    for card_id, entry in v2_lookup["cards"].items():
        assets.append({
            "id": f"vfx.v2.card.{card_id}",
            "category": "vfx_v2_card",
            "source": f"assets/素材参考/战斗特效/透明序列/{entry['file']}",
            "runtimePath": f"assets/runtime/vfx/v2/{entry['file']}",
            "trigger": f"Play card {card_id}",
            "usage": f"Card VFX '{entry['title']}' ({entry['group']}, {entry['target']}, {entry['durationMs']}ms)",
            "fallback": "Skip VFX and resolve card event immediately",
            "reservedReason": None,
            "testEntry": "BattleMotionPlan card play VFX lookup",
        })

    for action_key, entry in v2_lookup["enemyActions"].items():
        assets.append({
            "id": f"vfx.v2.enemy.{action_key}",
            "category": "vfx_v2_enemy",
            "source": f"assets/素材参考/战斗特效/透明序列/{entry['file']}",
            "runtimePath": f"assets/runtime/vfx/v2/{entry['file']}",
            "trigger": f"Enemy action {action_key}",
            "usage": f"Enemy action VFX '{entry['title']}' ({entry['group']}, {entry['target']}, {entry['durationMs']}ms)",
            "fallback": "Skip VFX and apply enemy action result",
            "reservedReason": None,
            "testEntry": "BattleMotionPlan enemy action VFX lookup",
        })

    # 4. V3 System VFX & Digits
    v3_m = read_json(RUNTIME_ROOT / "vfx" / "v3" / "manifest.json")
    for clip in v3_m["clips"]:
        stem = Path(clip["file"]).stem
        assets.append({
            "id": f"vfx.v3.{stem}",
            "category": "vfx_v3",
            "source": f"assets/素材参考/战斗特效/系统特效-V3/{clip['file']}",
            "runtimePath": f"assets/runtime/vfx/v3/{clip['file']}",
            "trigger": f"System event '{clip['group']}' -> '{clip['title']}'",
            "usage": f"System VFX ({clip['durationMs']}ms, loop={clip.get('loop', False)})",
            "fallback": "Numeric/text HUD feedback without overlay VFX",
            "reservedReason": None,
            "testEntry": "CombatHud / BattleSkin system feedback VFX",
        })

    assets.append({
        "id": "vfx.v3.digits",
        "category": "vfx_v3_digits",
        "source": f"assets/素材参考/战斗特效/系统特效-V3/{v3_m['digits']['file']}",
        "runtimePath": f"assets/runtime/vfx/v3/{v3_m['digits']['file']}",
        "trigger": "Damage, block, heal, poison/hallucination floating numbers",
        "usage": "Floating combat number sprite atlas",
        "fallback": "Bitmap/TTF label text",
        "reservedReason": None,
        "testEntry": "BattleSkin floating damage number rendering",
    })

    # 5. Battle UI Icons
    icons_m = read_json(RUNTIME_ROOT / "icons" / "manifest.json")
    for icon in icons_m["icons"]:
        assets.append({
            "id": f"icon.{icon['key']}",
            "category": "ui_icon",
            "source": f"../素材库/05-战斗UI图标/manifest.json#{icon['key']}",
            "runtimePath": "assets/runtime/icons/atlas/32.png",
            "trigger": f"Render {icon['category']} icon '{icon['name']}'",
            "usage": f"UI icon atlas cell (col={icon['column']}, row={icon['row']}); sizes 24/32/64/128",
            "fallback": "Text badge with icon name",
            "reservedReason": None,
            "testEntry": "CombatHud intent & status icon rendering",
        })

    # 6. V2 SFX
    sfx_m = read_json(RUNTIME_ROOT / "sfx" / "manifest.json")
    for cue in sfx_m:
        assets.append({
            "id": f"sfx.{cue['id']}",
            "category": "sfx",
            "source": f"assets/素材参考/音效库/{cue['file']}",
            "runtimePath": f"assets/runtime/sfx/{cue['file']}",
            "trigger": f"Audio cue '{cue['name']}' ({cue['category']})",
            "usage": f"SFX {cue['durationMs']}ms, loop={cue['loop']}, license={cue['license']}",
            "fallback": "Silent no-op if audio device unavailable",
            "reservedReason": None,
            "testEntry": "AudioManager cue playback & volume control",
        })

    # 7. BGM ships directly from assets/bgm on both platforms.
    for bgm_id, scene, title, filename, ambient in BGM_TRACKS:
        path = f"assets/bgm/{filename}"
        assets.append({
            "id": bgm_id,
            "category": "bgm",
            "source": path,
            "runtimePath": path,
            "trigger": f"Enter scene: {scene}",
            "usage": f"Loop BGM: {title}",
            "fallback": f"assets/runtime/sfx/08-ambient/{ambient}",
            "reservedReason": None,
            "testEntry": "AudioManager scene BGM playback and ambient fallback",
        })

    manifest_doc = {
        "schemaVersion": 1,
        "generatedBy": "scripts/prepare_runtime_assets.py",
        "summary": {
            **summary,
            "totalEntries": len(assets),
            "reservedEntries": sum(1 for a in assets if a["reservedReason"] is not None),
        },
        "assets": assets,
    }
    write_json(DOCS_MANIFEST_PATH, manifest_doc)


def main() -> int:
    parser = argparse.ArgumentParser(description="Stage and verify spire-project runtime assets.")
    parser.add_argument("--verify", action="store_true", help="Verify staged runtime assets only (do not re-stage).")
    args = parser.parse_args()

    if not args.verify:
        print("Staging runtime assets into assets/runtime/ ...")
        stage_assets()

    print("Verifying runtime assets ...")
    summary = verify_assets()
    generate_asset_manifest(summary)

    print("Verification PASSED:")
    for k, v in summary.items():
        print(f"  {k}: {v}")
    print(f"Traceable manifest written to: {DOCS_MANIFEST_PATH.relative_to(REPO_ROOT)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

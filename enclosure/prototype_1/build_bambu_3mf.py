"""
Build native multi-bed Bambu Studio Projects (.3mf) for Bambu Lab P1S (0.4 mm nozzle, PLA):
  1. enclosure/output/SportsScoreboard_BambuP1S.3mf      (full 4-bed project, all 9 parts)
  2. enclosure/output/Reprint_UpdatedParts_BambuP1S.3mf  (single bed: BackCover_Left + Barrel_Clamp ONLY)
  3. enclosure/output/renders/bambu_plates_preview.png   (2x2 preview of all 4 beds)
"""

import os
import json
import shutil
import zipfile
import tempfile
import subprocess
import xml.etree.ElementTree as ET
from PIL import Image, ImageDraw

BAMBU_EXE = r"C:\Program Files\Bambu Studio\bambu-studio.exe"
BBL_PROFILES = r"C:\Program Files\Bambu Studio\resources\profiles\BBL"

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
STL_DIR = os.path.join(BASE_DIR, "output", "stl")
OUT_FULL_3MF = os.path.join(BASE_DIR, "output", "SportsScoreboard_BambuP1S.3mf")
OUT_REPRINT_3MF = os.path.join(BASE_DIR, "output", "Reprint_UpdatedParts_BambuP1S.3mf")
RENDER_DIR = os.path.join(BASE_DIR, "output", "renders")


def resolve_bbl_profile(subdir: str, filename: str) -> dict:
    path = os.path.join(BBL_PROFILES, subdir, filename)
    with open(path, "r", encoding="utf-8") as f:
        data = json.load(f)
    parent_name = data.get("inherits")
    if parent_name:
        parent_file = parent_name if parent_name.endswith(".json") else f"{parent_name}.json"
        parent_path = os.path.join(BBL_PROFILES, subdir, parent_file)
        if os.path.exists(parent_path):
            merged = resolve_bbl_profile(subdir, parent_file)
            merged.update(data)
            return merged
    return data


def patch_model_settings(raw_xml: str, reprint_only: bool = False) -> str:
    root = ET.fromstring(raw_xml)
    id_to_name = {}
    for obj in root.findall("object"):
        oid = obj.attrib["id"]
        name_el = next((m for m in obj.findall("metadata") if m.attrib.get("key") == "name"), None)
        name = name_el.attrib["value"] if name_el is not None else ""
        clean_name = name[:-4] if name.lower().endswith(".stl") else name
        if name_el is not None:
            name_el.attrib["value"] = clean_name
        id_to_name[oid] = clean_name

        def set_obj_meta(k, v):
            existing = next((m for m in obj.findall("metadata") if m.attrib.get("key") == k), None)
            if existing is not None:
                existing.attrib["value"] = str(v)
            else:
                ET.SubElement(obj, "metadata", {"key": k, "value": str(v)})

        if clean_name in ("Frame_Left", "Frame_Right"):
            set_obj_meta("enable_support", "1")
            set_obj_meta("support_type", "tree(auto)")
            set_obj_meta("support_on_build_plate_only", "1")
            set_obj_meta("support_threshold_angle", "30")
            set_obj_meta("support_top_z_distance", "0.2")
        elif clean_name in ("Foot_Left", "Foot_Right", "Barrel_Clamp"):
            set_obj_meta("wall_loops", "4")
            set_obj_meta("sparse_infill_density", "25%")
            set_obj_meta("sparse_infill_pattern", "gyroid")
        elif clean_name in ("Alignment_Pin_1", "Alignment_Pin_2"):
            set_obj_meta("brim_type", "no_brim")
            set_obj_meta("sparse_infill_density", "100%")
            set_obj_meta("wall_loops", "4")

    for pl in root.findall("plate"):
        pid_el = next((m for m in pl.findall("metadata") if m.attrib.get("key") == "plater_id"), None)
        pid = pid_el.attrib["value"] if pid_el is not None else "?"
        part_names = []
        for mi in pl.findall("model_instance"):
            oid_el = next((m for m in mi.findall("metadata") if m.attrib.get("key") == "object_id"), None)
            if oid_el is not None:
                part_names.append(id_to_name.get(oid_el.attrib["value"], ""))

        if reprint_only:
            label = "Reprint Bed - Breakout BackCover & Barrel Clamp"
        elif "Frame_Left" in part_names:
            label = f"Bed {pid} - Frame Left & Hardware" if len(part_names) > 1 else f"Bed {pid} - Frame Left"
        elif "Frame_Right" in part_names:
            label = f"Bed {pid} - Frame Right"
        elif "BackCover_Left" in part_names:
            label = f"Bed {pid} - Back Cover Left (Breakout)"
        elif "BackCover_Right" in part_names:
            label = f"Bed {pid} - Back Cover Right"
        else:
            label = f"Bed {pid} - " + ", ".join(part_names[:3])

        pname_el = next((m for m in pl.findall("metadata") if m.attrib.get("key") == "plater_name"), None)
        if pname_el is not None:
            pname_el.attrib["value"] = label
        else:
            ET.SubElement(pl, "metadata", {"key": "plater_name", "value": label})

    return '<?xml version="1.0" encoding="UTF-8"?>\n' + ET.tostring(root, encoding="unicode")


def build_project(stl_names, out_path, mach_json, proc_json, fil_json, tmp_dir, reprint_only=False, save_grid=False):
    stl_paths = [os.path.join(STL_DIR, s) for s in stl_names]
    tag = "reprint" if reprint_only else "full"
    arranged_3mf = os.path.join(tmp_dir, f"arranged_{tag}.3mf")
    patched_3mf = os.path.join(tmp_dir, f"patched_{tag}.3mf")

    r1 = subprocess.run([
        BAMBU_EXE, "--arrange", "1",
        "--load-settings", f"{mach_json};{proc_json}",
        "--load-filaments", fil_json,
        "--export-3mf", arranged_3mf,
    ] + stl_paths, capture_output=True, text=True)
    if r1.returncode != 0 or not os.path.exists(arranged_3mf):
        raise RuntimeError(f"Bambu Studio arrange failed ({tag}): {r1.stderr}")

    with zipfile.ZipFile(arranged_3mf, "r") as zin, zipfile.ZipFile(patched_3mf, "w", zipfile.ZIP_DEFLATED) as zout:
        for item in zin.infolist():
            data = zin.read(item.filename)
            if item.filename == "Metadata/model_settings.config":
                data = patch_model_settings(data.decode("utf-8"), reprint_only=reprint_only).encode("utf-8")
            zout.writestr(item, data)

    r2 = subprocess.run([
        BAMBU_EXE, "--slice", "0", "--export-3mf", out_path, patched_3mf,
    ], capture_output=True, text=True)
    if r2.returncode != 0 or not os.path.exists(out_path):
        raise RuntimeError(f"Bambu Studio slice failed ({tag}): {r2.stderr}")

    with zipfile.ZipFile(out_path, "r") as z:
        ms_root = ET.fromstring(z.read("Metadata/model_settings.config").decode("utf-8"))
        si_root = ET.fromstring(z.read("Metadata/slice_info.config").decode("utf-8"))
        plate_stats = {}
        for pl in si_root.findall("plate"):
            meta = {m.attrib["key"]: m.attrib["value"] for m in pl.findall("metadata")}
            plate_stats[meta.get("index", "?")] = (int(float(meta.get("prediction", "0"))), float(meta.get("weight", "0")))

        id_to_name = {
            obj.attrib["id"]: next((m.attrib["value"] for m in obj.findall("metadata") if m.attrib.get("key") == "name"), obj.attrib["id"])
            for obj in ms_root.findall("object")
        }

        print(f"\n=== {os.path.basename(out_path)} ({os.path.getsize(out_path)//1024} KB) ===")
        plate_imgs = []
        for pl in ms_root.findall("plate"):
            pid = next((m.attrib["value"] for m in pl.findall("metadata") if m.attrib.get("key") == "plater_id"), "?")
            pname = next((m.attrib["value"] for m in pl.findall("metadata") if m.attrib.get("key") == "plater_name"), f"Plate {pid}")
            objs = [id_to_name.get(next(m.attrib["value"] for m in mi.findall("metadata") if m.attrib.get("key") == "object_id"), "?")
                    for mi in pl.findall("model_instance")]
            secs, grams = plate_stats.get(pid, (0, 0.0))
            hrs, rem = divmod(secs, 3600)
            mins = rem // 60
            print(f"  {pname:46s} | {hrs}h {mins:02d}m | {grams:5.1f}g PLA | Parts: {', '.join(objs)}")

            img_name = f"Metadata/plate_{pid}.png"
            if save_grid and img_name in z.namelist():
                img_path = os.path.join(tmp_dir, f"plate_{tag}_{pid}.png")
                with open(img_path, "wb") as f:
                    f.write(z.read(img_name))
                plate_imgs.append((f"{pname} ({hrs}h {mins:02d}m, {grams:.0f}g)", Image.open(img_path).convert("RGBA")))

        if save_grid and plate_imgs:
            os.makedirs(RENDER_DIR, exist_ok=True)
            pw, ph = plate_imgs[0][1].size
            cols = 2
            rows = (len(plate_imgs) + 1) // 2
            pad, header = 24, 36
            canvas = Image.new("RGB", (cols * pw + (cols + 1) * pad, rows * (ph + header) + (rows + 1) * pad), (244, 246, 249))
            draw = ImageDraw.Draw(canvas)
            for idx, (label, im) in enumerate(plate_imgs):
                r, c = divmod(idx, cols)
                x = pad + c * (pw + pad)
                y = pad + r * (ph + header + pad)
                draw.rectangle([x - 4, y - 4, x + pw + 4, y + ph + header + 4], fill=(255, 255, 255), outline=(210, 216, 224), width=2)
                draw.text((x + 8, y + 10), label, fill=(35, 42, 54))
                bg = Image.new("RGB", (pw, ph), (248, 250, 252))
                bg.paste(im, (0, 0), im)
                canvas.paste(bg, (x, y + header))
            canvas.save(os.path.join(RENDER_DIR, "bambu_plates_preview.png"))


def main():
    assert os.path.exists(BAMBU_EXE), f"Bambu Studio not found at {BAMBU_EXE}"
    machine_cfg = resolve_bbl_profile("machine", "Bambu Lab P1S 0.4 nozzle.json")
    process_cfg = resolve_bbl_profile("process", "0.20mm Standard @BBL X1C.json")
    filament_cfg = resolve_bbl_profile("filament", "Bambu PLA Basic @BBL P1S 0.4 nozzle.json")

    process_cfg.update({
        "layer_height": "0.2",
        "initial_layer_print_height": "0.2",
        "wall_loops": "3",
        "top_shell_layers": "5",
        "bottom_shell_layers": "4",
        "sparse_infill_density": "15%",
        "sparse_infill_pattern": "gyroid",
        "enable_support": "0",
        "support_type": "tree(auto)",
        "support_on_build_plate_only": "1",
        "brim_type": "no_brim",
        "seam_position": "aligned",
        "elefant_foot_compensation": "0.15",
    })
    for cfg in (machine_cfg, process_cfg, filament_cfg):
        cfg.pop("inherits", None)

    tmp_dir = tempfile.mkdtemp(prefix="bambu_scoreboard_r3_")
    try:
        mach_json = os.path.join(tmp_dir, "machine_p1s.json")
        proc_json = os.path.join(tmp_dir, "process_ideal.json")
        fil_json = os.path.join(tmp_dir, "filament_pla.json")
        for path, cfg in [(mach_json, machine_cfg), (proc_json, process_cfg), (fil_json, filament_cfg)]:
            with open(path, "w", encoding="utf-8") as f:
                json.dump(cfg, f, indent=2)

        full_stls = [
            "Frame_Left.stl", "Frame_Right.stl",
            "BackCover_Left.stl", "BackCover_Right.stl",
            "Foot_Left.stl", "Foot_Right.stl",
            "Barrel_Clamp.stl", "Alignment_Pin_1.stl", "Alignment_Pin_2.stl",
        ]
        build_project(full_stls, OUT_FULL_3MF, mach_json, proc_json, fil_json, tmp_dir, reprint_only=False, save_grid=True)

        # Single-bed quick reprint file with ONLY the 2 updated parts!
        reprint_stls = ["BackCover_Left.stl", "Barrel_Clamp.stl"]
        build_project(reprint_stls, OUT_REPRINT_3MF, mach_json, proc_json, fil_json, tmp_dir, reprint_only=True, save_grid=False)
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


if __name__ == "__main__":
    main()

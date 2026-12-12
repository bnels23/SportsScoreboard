"""
Build native multi-bed Bambu Studio Project (.3mf) for Sports Scoreboard Prototype 2
Target: Bambu Lab P1S (0.4 mm nozzle, PLA), 11 watertight parts.

Prototype 2 Upgrades in .3mf:
  - Adds Splice_Plate_Top & Splice_Plate_Bottom (4 walls, 25% gyroid, flat on PEI plate).
  - Injects 14 native Bambu Studio `support_blocker` modifier volumes directly over every M3
    nut pocket on Frame_Left and Frame_Right (from output/nut_support_blockers.json) so tree
    supports ONLY support open boss/cradle undersides and NEVER enter any nut slot!
  - Runs an automated G-code spatial audit on the sliced plates to verify 0 support extrusions
    fall inside any of the 14 nut-slot bounding boxes.

Outputs:
  - enclosure/prototype_2/output/SportsScoreboard_Proto2_BambuP1S.3mf
  - enclosure/prototype_2/output/renders/bambu_plates_preview.png
"""

import os
import re
import json
import uuid
import shutil
import zipfile
import tempfile
import subprocess
import xml.etree.ElementTree as ET
from PIL import Image, ImageDraw

BAMBU_EXE = r"C:\Program Files\Bambu Studio\bambu-studio.exe"
BBL_PROFILES = r"C:\Program Files\Bambu Studio\resources\profiles\BBL"

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
OUT_DIR = os.path.join(BASE_DIR, "output")
STL_DIR = os.path.join(OUT_DIR, "stl")
RENDER_DIR = os.path.join(OUT_DIR, "renders")
BLOCKERS_JSON = os.path.join(OUT_DIR, "nut_support_blockers.json")
OUT_FULL_3MF = os.path.join(OUT_DIR, "SportsScoreboard_Proto2_BambuP1S.3mf")

NS_3MF = "http://schemas.microsoft.com/3dmanufacturing/core/2015/02"
NS_PROD = "http://schemas.microsoft.com/3dmanufacturing/production/2015/06"
NS_BAMBU = "http://schemas.bambulab.com/package/2021"
ET.register_namespace("", NS_3MF)
ET.register_namespace("p", NS_PROD)
ET.register_namespace("BambuStudio", NS_BAMBU)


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


def box_mesh_xml(obj_id: int, x0: float, y0: float, z0: float, x1: float, y1: float, z1: float) -> ET.Element:
    """Create a watertight 12-triangle axis-aligned box <object> element for a 3MF sub-model."""
    obj = ET.Element(f"{{{NS_3MF}}}object", {
        "id": str(obj_id),
        f"{{{NS_PROD}}}UUID": str(uuid.uuid4()),
        "type": "model",
    })
    mesh = ET.SubElement(obj, f"{{{NS_3MF}}}mesh")
    verts_el = ET.SubElement(mesh, f"{{{NS_3MF}}}vertices")
    corners = [
        (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
        (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1),
    ]
    for vx, vy, vz in corners:
        ET.SubElement(verts_el, f"{{{NS_3MF}}}vertex", {
            "x": f"{vx:.4f}", "y": f"{vy:.4f}", "z": f"{vz:.4f}",
        })
    tris_el = ET.SubElement(mesh, f"{{{NS_3MF}}}triangles")
    # Outward-facing CCW triangles
    tris = [
        (0, 2, 1), (0, 3, 2),  # bottom (-Z)
        (4, 5, 6), (4, 6, 7),  # top (+Z)
        (0, 1, 5), (0, 5, 4),  # front (-Y)
        (2, 3, 7), (2, 7, 6),  # back (+Y)
        (0, 4, 7), (0, 7, 3),  # left (-X)
        (1, 2, 6), (1, 6, 5),  # right (+X)
    ]
    for a, b, c in tris:
        ET.SubElement(tris_el, f"{{{NS_3MF}}}triangle", {"v1": str(a), "v2": str(b), "v3": str(c)})
    return obj


def inject_blockers_and_patch(arranged_3mf: str, patched_3mf: str, blockers: list) -> None:
    """Patch Metadata/model_settings.config + 3D/3dmodel.model + 3D/Objects/*.model to embed
    per-part print settings AND all 14 native Bambu Studio support_blocker volumes."""
    with zipfile.ZipFile(arranged_3mf, "r") as zin:
        files = {item.filename: zin.read(item.filename) for item in zin.infolist()}

    ms_root = ET.fromstring(files["Metadata/model_settings.config"].decode("utf-8"))
    model_root = ET.fromstring(files["3D/3dmodel.model"].decode("utf-8"))
    model_resources = model_root.find(f"{{{NS_3MF}}}resources")

    # Map parent object id -> <object> in 3dmodel.model
    model_objs = {o.attrib["id"]: o for o in model_resources.findall(f"{{{NS_3MF}}}object")}

    # Find highest numeric ID currently used across all sub-models & model_settings
    max_id = 100
    for o in model_objs.values():
        max_id = max(max_id, int(o.attrib["id"]))
        comps = o.find(f"{{{NS_3MF}}}components")
        if comps is not None:
            for c in comps.findall(f"{{{NS_3MF}}}component"):
                max_id = max(max_id, int(c.attrib["objectid"]))

    blockers_by_part = {}
    for b in blockers:
        blockers_by_part.setdefault(b["part"], []).append(b)

    id_to_name = {}
    injected_count = 0

    for obj in ms_root.findall("object"):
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
            set_obj_meta("support_top_z_distance", "0.24")
        elif clean_name in ("Foot_Left", "Foot_Right", "Barrel_Clamp", "Splice_Plate_Top", "Splice_Plate_Bottom"):
            set_obj_meta("wall_loops", "4")
            set_obj_meta("sparse_infill_density", "25%")
            set_obj_meta("sparse_infill_pattern", "gyroid")
        elif clean_name in ("Alignment_Pin_1", "Alignment_Pin_2"):
            set_obj_meta("brim_type", "no_brim")
            set_obj_meta("sparse_infill_density", "100%")
            set_obj_meta("wall_loops", "4")

        # Inject native Bambu Studio support_blocker sub-parts for every nut pocket on this object
        part_blockers = blockers_by_part.get(clean_name, [])
        if part_blockers:
            normal_part = next((p for p in obj.findall("part") if p.attrib.get("subtype") == "normal_part"), None)
            assert normal_part is not None, f"Missing normal_part on {clean_name}"
            pmeta = {m.attrib["key"]: m.attrib["value"] for m in normal_part.findall("metadata")}
            ox = float(pmeta["source_offset_x"])
            oy = float(pmeta["source_offset_y"])
            oz = float(pmeta["source_offset_z"])

            parent_mobj = model_objs[oid]
            comps_el = parent_mobj.find(f"{{{NS_3MF}}}components")
            first_comp = comps_el.find(f"{{{NS_3MF}}}component")
            sub_path = first_comp.attrib[f"{{{NS_PROD}}}path"].lstrip("/")
            sub_root = ET.fromstring(files[sub_path].decode("utf-8"))
            sub_res = sub_root.find(f"{{{NS_3MF}}}resources")

            for b in part_blockers:
                max_id += 1
                bid = max_id
                x0, y0, z0, x1, y1, z1 = b["bounds_stl"]
                # Bambu Studio shifts normal_part (with source_offset=(ox,oy,oz)) to [0..2*ox, 0..2*oy, 0..2*oz] (= STL coords),
                # while keeping sub-part components at their explicit `component transform`.
                # Therefore setting component transform = (cx, cy, cz) places the blocker dead-center on the nut slot!
                hx = (x1 - x0) / 2.0 + 0.8
                hy = (y1 - y0) / 2.0 + 0.8
                hz = (z1 - z0) / 2.0 + 1.2
                cx = (x0 + x1) / 2.0
                cy = (y0 + y1) / 2.0
                cz = (z0 + z1) / 2.0

                sub_res.append(box_mesh_xml(bid, -hx, -hy, -hz, hx, hy, hz))
                ET.SubElement(comps_el, f"{{{NS_3MF}}}component", {
                    f"{{{NS_PROD}}}path": "/" + sub_path,
                    "objectid": str(bid),
                    f"{{{NS_PROD}}}UUID": str(uuid.uuid4()),
                    "transform": f"1 0 0 0 1 0 0 0 1 {cx:.4f} {cy:.4f} {cz:.4f}",
                })
                bpart = ET.SubElement(obj, "part", {
                    "id": str(bid),
                    "subtype": "support_blocker",
                    "uuid": str(uuid.uuid4()),
                })
                ET.SubElement(bpart, "metadata", {"key": "name", "value": f"Blocker_{b['tag']}"})
                ET.SubElement(bpart, "metadata", {"key": "matrix", "value": "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"})
                ET.SubElement(bpart, "metadata", {"key": "source_object_id", "value": "0"})
                ET.SubElement(bpart, "metadata", {"key": "source_volume_id", "value": "0"})
                ET.SubElement(bpart, "mesh_stat", {
                    "face_count": "12", "edges_fixed": "0", "degenerate_facets": "0",
                    "facets_removed": "0", "facets_reversed": "0", "backwards_edges": "0",
                })
                injected_count += 1

            files[sub_path] = ('<?xml version="1.0" encoding="UTF-8"?>\n' + ET.tostring(sub_root, encoding="unicode")).encode("utf-8")

    # Give plates clear human-readable names
    for pl in ms_root.findall("plate"):
        pid_el = next((m for m in pl.findall("metadata") if m.attrib.get("key") == "plater_id"), None)
        pid = pid_el.attrib["value"] if pid_el is not None else "?"
        part_names = []
        for mi in pl.findall("model_instance"):
            oid_el = next((m for m in mi.findall("metadata") if m.attrib.get("key") == "object_id"), None)
            if oid_el is not None:
                part_names.append(id_to_name.get(oid_el.attrib["value"], ""))

        if "Frame_Left" in part_names:
            label = f"Bed {pid} - Frame Left & Hardware" if len(part_names) > 1 else f"Bed {pid} - Frame Left"
        elif "Frame_Right" in part_names:
            label = f"Bed {pid} - Frame Right & Hardware" if len(part_names) > 1 else f"Bed {pid} - Frame Right"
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

    files["Metadata/model_settings.config"] = ('<?xml version="1.0" encoding="UTF-8"?>\n' + ET.tostring(ms_root, encoding="unicode")).encode("utf-8")
    files["3D/3dmodel.model"] = ('<?xml version="1.0" encoding="UTF-8"?>\n' + ET.tostring(model_root, encoding="unicode")).encode("utf-8")

    with zipfile.ZipFile(patched_3mf, "w", zipfile.ZIP_DEFLATED) as zout:
        for fname, data in files.items():
            zout.writestr(fname, data)
    print(f"Injected {injected_count} native Bambu Studio support_blocker volumes into {os.path.basename(patched_3mf)}")


def audit_gcode_nut_blockers(sliced_3mf: str, blockers: list) -> int:
    """Parse actual sliced G-code inside the .3mf and verify ZERO support extrusions land
    inside any of the 14 nut-slot bounding boxes on Frame_Left and Frame_Right!"""
    with zipfile.ZipFile(sliced_3mf, "r") as z:
        ms_root = ET.fromstring(z.read("Metadata/model_settings.config").decode("utf-8"))
        model_root = ET.fromstring(z.read("3D/3dmodel.model").decode("utf-8"))

        # Map object id -> (clean_name, (ox, oy, oz))
        obj_info = {}
        for obj in ms_root.findall("object"):
            oid = obj.attrib["id"]
            name = next((m.attrib["value"] for m in obj.findall("metadata") if m.attrib.get("key") == "name"), "")
            npart = next((p for p in obj.findall("part") if p.attrib.get("subtype") == "normal_part"), None)
            pmeta = {m.attrib["key"]: m.attrib["value"] for m in npart.findall("metadata")} if npart is not None else {}
            ox = float(pmeta.get("source_offset_x", "0"))
            oy = float(pmeta.get("source_offset_y", "0"))
            oz = float(pmeta.get("source_offset_z", "0"))
            obj_info[oid] = (name, (ox, oy, oz))

        # Map (plate_id, part_name) -> plate build transform (tx, ty, tz) + 3x3 rotation
        build_el = model_root.find(f"{{{NS_3MF}}}build")
        item_transforms = {}
        for idx, it in enumerate(build_el.findall(f"{{{NS_3MF}}}item")):
            item_transforms[it.attrib["objectid"]] = [float(v) for v in it.attrib["transform"].split()]

        plate_blockers = {}
        for pl in ms_root.findall("plate"):
            pid = next((m.attrib["value"] for m in pl.findall("metadata") if m.attrib.get("key") == "plater_id"), "?")
            for mi in pl.findall("model_instance"):
                oid = next((m.attrib["value"] for m in mi.findall("metadata") if m.attrib.get("key") == "object_id"), None)
                if oid not in obj_info:
                    continue
                pname, (ox, oy, oz) = obj_info[oid]
                if pname not in ("Frame_Left", "Frame_Right"):
                    continue
                tf = item_transforms.get(oid)
                if not tf or len(tf) != 12:
                    continue
                # In Bambu's sliced 3MF, normal_part sits at STL coords [0..2*ox, 0..2*oy, 0..2*oz] in parent space,
                # and build_item transform maps parent space directly to bed coordinates (tx, ty, tz)!
                for b in blockers:
                    if b["part"] != pname:
                        continue
                    x0, y0, z0, x1, y1, z1 = b["bounds_stl"]
                    corners = [
                        (cx, cy, cz)
                        for cx in (x0, x1)
                        for cy in (y0, y1)
                        for cz in (z0, z1)
                    ]
                    wpts = []
                    for lx, ly, lz in corners:
                        wx = tf[0] * lx + tf[3] * ly + tf[6] * lz + tf[9]
                        wy = tf[1] * lx + tf[4] * ly + tf[7] * lz + tf[10]
                        wz = tf[2] * lx + tf[5] * ly + tf[8] * lz + tf[11]
                        wpts.append((wx, wy, wz))
                    bx0 = min(p[0] for p in wpts); bx1 = max(p[0] for p in wpts)
                    by0 = min(p[1] for p in wpts); by1 = max(p[1] for p in wpts)
                    bz0 = min(p[2] for p in wpts); bz1 = max(p[2] for p in wpts)
                    plate_blockers.setdefault(pid, []).append((b["tag"], pname, (bx0, by0, bz0, bx1, by1, bz1)))

        print("\n=== G-CODE NUT-SLOT SUPPORT AUDIT ===")
        total_hits = 0
        for pid, blist in sorted(plate_blockers.items()):
            gcode_name = f"Metadata/plate_{pid}.gcode"
            if gcode_name not in z.namelist():
                print(f"  WARN: {gcode_name} missing in 3MF")
                continue
            gcode = z.read(gcode_name).decode("utf-8", errors="ignore")
            in_support = False
            cur_x = cur_y = cur_z = 0.0
            hits = {tag: 0 for tag, _, _ in blist}
            support_moves = 0

            for line in gcode.splitlines():
                if line.startswith((";TYPE:", "; FEATURE:", ";FEATURE:")):
                    t = line.split(":", 1)[1].strip().lower()
                    in_support = ("support" in t)
                    continue
                if not line or line[0] != "G":
                    continue
                if line.startswith(("G0 ", "G1 ")):
                    mx = re.search(r"X([-\d.]+)", line)
                    my = re.search(r"Y([-\d.]+)", line)
                    mz = re.search(r"Z([-\d.]+)", line)
                    me = re.search(r"E([-\d.]+)", line)
                    nx = float(mx.group(1)) if mx else cur_x
                    ny = float(my.group(1)) if my else cur_y
                    nz = float(mz.group(1)) if mz else cur_z
                    if in_support and me and float(me.group(1)) > 0:
                        support_moves += 1
                        mx_mid, my_mid = (cur_x + nx) * 0.5, (cur_y + ny) * 0.5
                        for tag, pname, (bx0, by0, bz0, bx1, by1, bz1) in blist:
                            if bz0 <= nz <= bz1:
                                if (bx0 <= nx <= bx1 and by0 <= ny <= by1) or (bx0 <= mx_mid <= bx1 and by0 <= my_mid <= by1):
                                    hits[tag] += 1
                    cur_x, cur_y, cur_z = nx, ny, nz

            bad = {k: v for k, v in hits.items() if v > 0}
            total_hits += sum(bad.values())
            print(f"  Plate {pid} ({len(blist)} nut pockets checked, {support_moves} total tree-support extrusions elsewhere): "
                  + ("PASS (0 support moves inside any nut slot!)" if not bad else f"FAIL hits={bad}"))
        return total_hits


def build_project(stl_names, out_path, mach_json, proc_json, fil_json, blockers, tmp_dir):
    stl_paths = [os.path.join(STL_DIR, s) for s in stl_names]
    arranged_3mf = os.path.join(tmp_dir, "arranged_p2.3mf")
    patched_3mf = os.path.join(tmp_dir, "patched_p2.3mf")

    r1 = subprocess.run([
        BAMBU_EXE, "--arrange", "1",
        "--load-settings", f"{mach_json};{proc_json}",
        "--load-filaments", fil_json,
        "--export-3mf", arranged_3mf,
    ] + stl_paths, capture_output=True, text=True)
    if r1.returncode != 0 or not os.path.exists(arranged_3mf):
        raise RuntimeError(f"Bambu Studio arrange failed: {r1.stderr}\n{r1.stdout}")

    inject_blockers_and_patch(arranged_3mf, patched_3mf, blockers)

    r2 = subprocess.run([
        BAMBU_EXE, "--slice", "0", "--export-3mf", out_path, patched_3mf,
    ], capture_output=True, text=True)
    if r2.returncode != 0 or not os.path.exists(out_path):
        raise RuntimeError(f"Bambu Studio slice failed: {r2.stderr}\n{r2.stdout}")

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
        total_secs, total_g = 0, 0.0
        plate_imgs = []
        for pl in ms_root.findall("plate"):
            pid = next((m.attrib["value"] for m in pl.findall("metadata") if m.attrib.get("key") == "plater_id"), "?")
            pname = next((m.attrib["value"] for m in pl.findall("metadata") if m.attrib.get("key") == "plater_name"), f"Plate {pid}")
            objs = [id_to_name.get(next(m.attrib["value"] for m in mi.findall("metadata") if m.attrib.get("key") == "object_id"), "?")
                    for mi in pl.findall("model_instance")]
            secs, grams = plate_stats.get(pid, (0, 0.0))
            total_secs += secs
            total_g += grams
            hrs, rem = divmod(secs, 3600)
            mins = rem // 60
            print(f"  {pname:46s} | {hrs}h {mins:02d}m | {grams:5.1f}g PLA | Parts: {', '.join(objs)}")

            img_name = f"Metadata/plate_{pid}.png"
            if img_name in z.namelist():
                img_path = os.path.join(tmp_dir, f"plate_{pid}.png")
                with open(img_path, "wb") as f:
                    f.write(z.read(img_name))
                plate_imgs.append((f"{pname} ({hrs}h {mins:02d}m, {grams:.0f}g)", Image.open(img_path).convert("RGBA")))

        th, trem = divmod(total_secs, 3600)
        print(f"  TOTAL: {th}h {trem//60:02d}m | {total_g:.1f}g PLA across {len(plate_imgs)} beds")

        if plate_imgs:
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
            grid_path = os.path.join(RENDER_DIR, "bambu_plates_preview.png")
            canvas.save(grid_path)
            print(f"  Saved plate preview grid: {grid_path}")

    hits = audit_gcode_nut_blockers(out_path, blockers)
    if hits > 0:
        print(f"  WARNING: {hits} support moves detected inside nut pockets — check blocker coordinates!")


def main():
    assert os.path.exists(BAMBU_EXE), f"Bambu Studio not found at {BAMBU_EXE}"
    assert os.path.exists(BLOCKERS_JSON), f"Run generate_enclosure.py first to create {BLOCKERS_JSON}"
    with open(BLOCKERS_JSON, "r", encoding="utf-8") as f:
        blockers = json.load(f)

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

    tmp_dir = tempfile.mkdtemp(prefix="bambu_scoreboard_p2_")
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
            "Splice_Plate_Top.stl", "Splice_Plate_Bottom.stl",
            "Foot_Left.stl", "Foot_Right.stl",
            "Barrel_Clamp.stl", "Alignment_Pin_1.stl", "Alignment_Pin_2.stl",
        ]
        build_project(full_stls, OUT_FULL_3MF, mach_json, proc_json, fil_json, blockers, tmp_dir)
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


if __name__ == "__main__":
    main()

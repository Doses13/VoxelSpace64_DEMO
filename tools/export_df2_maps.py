"""Read DF2 PFF3 archives and export base/detail terrain assets without changing the game.

Requires Pillow. Height PNGs contain original sample indices, not palette luminance.
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import struct

from PIL import Image


class Archive:
    def __init__(self, path):
        self.path = path
        self.entries = {}
        with path.open("rb") as stream:
            header_size, signature, count, stride, directory = struct.unpack("<5I", stream.read(20))
            if header_size != 20 or signature != int.from_bytes(b"PFF3", "little") or stride != 32:
                raise ValueError(f"Unsupported archive: {path}")
            if directory < 20 or directory + count * stride > path.stat().st_size:
                raise ValueError(f"Invalid archive directory: {path}")
            stream.seek(directory)
            for _ in range(count):
                flags, offset, size, timestamp, name = struct.unpack("<4I16s", stream.read(stride))
                name = name.split(b"\0", 1)[0].decode("ascii").upper()
                if offset < 20 or offset + size > directory or flags != 0:
                    raise ValueError(f"Unsupported archive entry: {name}")
                if name in self.entries:
                    raise ValueError(f"Duplicate archive entry: {name}")
                self.entries[name] = (offset, size)

    def read(self, name):
        offset, size = self.entries[name]
        with self.path.open("rb") as stream:
            stream.seek(offset)
            data = stream.read(size)
        if len(data) != size:
            raise ValueError(f"Truncated resource: {name}")
        return data


def settings(data):
    result = {}
    for line in data.decode("cp1252").splitlines():
        match = re.match(r"^\s*(\w+)\s+(.+?)\s*$", line)
        if match:
            result[match[1].lower()] = match[2].strip('"')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="Read-only source game folder")
    parser.add_argument("output", type=Path, help="Sandbox assets/maps/df2 folder")
    args = parser.parse_args()
    # Main archive takes precedence for duplicate resources; reject differing
    # duplicates rather than guessing load order for an unknown game version.
    archives = [Archive(args.game / name) for name in ("Df2.pff", "Terrains.pff")]
    resources = {}
    for archive in archives:
        for name in archive.entries:
            if name in resources:
                if resources[name].read(name) != archive.read(name):
                    raise ValueError(f"Conflicting resources require load-order investigation: {name}")
            else:
                resources[name] = archive

    def resource(stem, extensions):
        for ext in extensions:
            name = stem.upper() + ext
            if name in resources:
                return name, resources[name].read(name)
        raise ValueError(f"Resource missing: {stem}")

    results = []
    # Decode and validate every resource before creating output folders.
    for trn in sorted(name for name in resources if name.endswith(".TRN")):
        terrain_id = Path(trn).stem.lower()
        if not re.fullmatch(r"[a-z0-9_]+", terrain_id):
            raise ValueError(f"Unsafe terrain ID: {terrain_id}")
        config_data = resources[trn].read(trn)
        config = settings(config_data)
        height_name, height_data = resource(config["elev_map"], (".PCX",))
        color_name, color_data = resource(config["color_map"], (".JPG", ".TGA", ".PCX"))
        with Image.open(io.BytesIO(height_data)) as source:
            source.load()
            if source.mode not in ("L", "P") or source.size != (1024, 1024):
                raise ValueError(f"Unexpected height image: {height_name} {source.mode} {source.size}")
            # Mode P stores numerical heights as palette indices. Converting P
            # to L would apply palette colors and could corrupt those heights.
            height = Image.frombytes("L", source.size, source.tobytes())
        with Image.open(io.BytesIO(color_data)) as source:
            source.load()
            color = source.convert("RGB")
        if color.size != height.size:
            raise ValueError(f"Map dimensions differ for {terrain_id}")
        detail_sources = {}
        detail_images = {}
        for role, key, extensions in (
            ("selection", "detail_map", (".PCX",)),
            ("color", "detail_color", (".TGA",)),
            ("height", "detail_elev", (".PCX",)),
        ):
            name, data = resource(config[key], extensions)
            detail_sources[role] = (name, data)
            with Image.open(io.BytesIO(data)) as source:
                source.load()
                if role != "color":
                    if source.mode not in ("L", "P"):
                        raise ValueError(f"Expected byte data: {name}")
                    detail_images[role] = Image.frombytes("L", source.size, source.tobytes())
                else:
                    detail_images[role] = source.convert("RGBA")
        selection = detail_images["selection"]
        strip_color = detail_images["color"]
        strip_height = detail_images["height"]
        if selection.size != height.size or strip_color.size != strip_height.size:
            raise ValueError(f"Detail resource dimensions differ: {terrain_id}")
        if strip_color.width != 64 or strip_color.height % 64:
            raise ValueError(f"Unexpected detail strip: {terrain_id}")
        tile_count = strip_color.height // 64
        used_ids = sorted(set(selection.tobytes()))
        if max(used_ids) >= tile_count:
            raise ValueError(f"Selection references nonexistent tile: {terrain_id}")
        columns = 16
        atlas_size = (columns * 64, ((tile_count + columns - 1) // columns) * 64)
        atlas_color = Image.new("RGBA", atlas_size)
        atlas_height = Image.new("L", atlas_size)
        for tile_id in range(tile_count):
            box = (0, tile_id * 64, 64, (tile_id + 1) * 64)
            position = ((tile_id % columns) * 64, (tile_id // columns) * 64)
            atlas_color.paste(strip_color.crop(box), position)
            atlas_height.paste(strip_height.crop(box), position)
        cal_name, cal_data = resource(config["char_data"], (".CAL",))
        detail_sources["settings"] = (cal_name, cal_data)
        character_entries = []
        for line in cal_data.decode("cp1252").splitlines():
            if not line.strip():
                continue
            match = re.fullmatch(r"\s*([^,]+),\s*(-?\d+)\s*", line)
            if not match:
                raise ValueError(f"Unexpected character settings: {cal_name}: {line}")
            character_entries.append({"index": len(character_entries),
                                      "character": match[1].strip(), "value_raw": int(match[2])})
        detail_outputs = {"detail_selection.png": selection,
                          "detail_color_atlas.png": atlas_color,
                          "detail_height_atlas.png": atlas_height,
                          "detail_alpha_atlas.png": atlas_color.getchannel("A")}
        metadata = {
            "id": terrain_id,
            "display_name": config.get("terrain_name", terrain_id),
            "width": height.width, "height": height.height,
            "height_file": "height.png", "color_file": "color.png",
            "height_encoding": "uint8 source sample indices, range 0..255; not world units",
            "color_encoding": "RGB8 decoded from original image; PNG adds no further loss",
            "orientation": "Both PNGs use source image top-left orientation. DF2 vertically flips both before terrain preprocessing.",
            "processing": "Source assets only: no smoothing, 16-bit elevation scaling, material offsets, lighting, or detail overlays applied.",
            "terrain_settings": config,
            "sources": {
                "settings": {"archive": resources[trn].path.name, "entry": trn},
                "height": {"archive": resources[height_name].path.name, "entry": height_name,
                           "sha256": hashlib.sha256(height_data).hexdigest()},
                "color": {"archive": resources[color_name].path.name, "entry": color_name,
                          "sha256": hashlib.sha256(color_data).hexdigest()},
            },
        }
        metadata["detail"] = {
            "selection_file": "detail_selection.png", "color_file": "detail_color_atlas.png",
            "height_file": "detail_height_atlas.png", "alpha_file": "detail_alpha_atlas.png",
            "tile_size": 64, "tile_count": tile_count, "atlas_columns": columns,
            "atlas_size": list(atlas_size), "used_source_ids": used_ids,
            "source_to_runtime_compact_id": {str(value): index for index, value in enumerate(used_ids)},
            "layout": "Tile ID i is at (i % 16, i // 16), in 64-pixel units. Source strip tiles ordered top to bottom. No tiles discarded or renumbered.",
            "encoding": "Selection and height are raw uint8 data. Color is RGBA8; alpha is meaningful terrain blend data, not ordinary surface transparency.",
            "orientation": "Source image orientation retained. The loader reverses rows within each loaded 64x64 tile; do not reverse the entire atlas or reorder tile IDs.",
            "character_settings": "detail_characters.json; includes all CAL entries, including entries beyond the image tile count.",
            "sources": {role: {"archive": resources[name].path.name, "entry": name,
                               "sha256": hashlib.sha256(data).hexdigest()}
                        for role, (name, data) in detail_sources.items()},
        }
        results.append((terrain_id, height, color, config_data, metadata,
                        detail_outputs, detail_sources, character_entries))

    for terrain_id, height, color, config_data, metadata, detail_outputs, detail_sources, character_entries in results:
        folder = args.output / terrain_id
        folder.mkdir(parents=True, exist_ok=True)
        for filename, image in {"height.png": height, "color.png": color, **detail_outputs}.items():
            target = folder / filename
            image.save(target)
            with Image.open(target) as verify:
                verify.load()
                if verify.mode != image.mode or verify.size != image.size or verify.tobytes() != image.tobytes():
                    raise ValueError(f"PNG round-trip mismatch: {target}")
        # Reconstruct each original strip tile from the square atlases to verify
        # tile IDs, orientation, and all color/alpha/height samples survived.
        for role, atlas_name in (("color", "detail_color_atlas.png"), ("height", "detail_height_atlas.png")):
            original = Image.open(io.BytesIO(detail_sources[role][1]))
            original.load()
            if role == "color":
                original = original.convert("RGBA")
            else:
                original = Image.frombytes("L", original.size, original.tobytes())
            atlas = detail_outputs[atlas_name]
            for tile_id in range(metadata["detail"]["tile_count"]):
                x, y = (tile_id % 16) * 64, (tile_id // 16) * 64
                if atlas.crop((x, y, x + 64, y + 64)).tobytes() != original.crop((0, tile_id * 64, 64, (tile_id + 1) * 64)).tobytes():
                    raise ValueError(f"Detail tile mismatch: {terrain_id} {role} {tile_id}")
        source_folder = folder / "detail_sources"
        source_folder.mkdir(exist_ok=True)
        for name, data in detail_sources.values():
            (source_folder / name.lower()).write_bytes(data)
        (folder / "detail_characters.json").write_text(json.dumps(character_entries, indent=2) + "\n", encoding="utf-8")
        (folder / "terrain.trn").write_bytes(config_data)
        (folder / "metadata.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
        print(f"{terrain_id}: {metadata['detail']['tile_count']} detail tiles, {len(metadata['detail']['used_source_ids'])} used")

    index = [{"id": item[0], "display_name": item[4]["display_name"],
              "height": f"{item[0]}/height.png", "color": f"{item[0]}/color.png",
              "metadata": f"{item[0]}/metadata.json",
              "detail_selection": f"{item[0]}/detail_selection.png",
              "detail_color": f"{item[0]}/detail_color_atlas.png",
              "detail_height": f"{item[0]}/detail_height_atlas.png",
              "detail_alpha": f"{item[0]}/detail_alpha_atlas.png"} for item in results]
    (args.output / "index.json").write_text(json.dumps(index, indent=2) + "\n", encoding="utf-8")
    print(f"Exported and verified {len(results)} terrain sets into {args.output}")


if __name__ == "__main__":
    main()

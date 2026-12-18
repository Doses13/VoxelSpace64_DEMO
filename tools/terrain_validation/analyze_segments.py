"""Summarize terrain_benchmark's segment/cooperative comparisons and captures."""
import csv
from pathlib import Path
import statistics
import sys

import numpy as np
from PIL import Image

folder = Path(sys.argv[1]).resolve()
with (folder / "timings.csv").open(newline="") as stream:
    rows = list(csv.DictReader(stream))
assert rows and all(int(row["exhausted_segments"]) == 0 for row in rows)
width, height = int(rows[0]["width"]), int(rows[0]["height"])
for capture in folder.glob("*.rgba"):
    Image.frombytes("RGBA", (width, height), capture.read_bytes()).save(capture.with_suffix(".png"))

views = ["overview", "standing", "moving", "downward"]
names = list(dict.fromkeys(row["mode"] for row in rows))
with (folder / "summary.csv").open("w", newline="") as stream:
    writer = csv.writer(stream)
    writer.writerow(["mode", "view", "gpu_ms", "min_round_ms", "max_round_ms", "samples", "bounds_queries"])
    print("mode," + ",".join(views))
    for name in names:
        medians = []
        for view in views:
            cases = [row for row in rows if row["mode"] == name and row["view"] == view]
            assert len(cases) == 3, (name, view, len(cases))
            timings = [float(row["gpu_ms"]) for row in cases]
            median = statistics.median(timings)
            writer.writerow([name, view, median, min(timings), max(timings),
                             cases[0]["samples"], cases[0]["bounds_queries"]])
            medians.append(format(median, ".3f"))
        print(name + "," + ",".join(medians))

baseline_name = "columns8-rows128" if "columns8-rows128" in names else "cooperative8"
sky = np.asarray(Image.open(folder / ("overview-"+baseline_name+".png")))[0, 0, :3]
with (folder / "image_comparison.csv").open("w", newline="") as stream:
    writer = csv.writer(stream)
    writer.writerow(["view", "mode", "changed_pixels_pct", "rgb_mean_absolute_error_255", "silhouette_changed_pct"])
    for view in views:
        baseline = np.asarray(Image.open(folder / (view + "-"+baseline_name+".png")))[:, :, :3].astype(np.int16)
        base_coverage = np.any(baseline != sky, axis=2)
        for name in names:
            pixels = np.asarray(Image.open(folder / (view + "-" + name + ".png")))[:, :, :3].astype(np.int16)
            changed = np.any(pixels != baseline, axis=2).mean() * 100
            error = np.abs(pixels - baseline).mean()
            silhouette = (base_coverage != np.any(pixels != sky, axis=2)).mean() * 100
            writer.writerow([view, name, changed, error, silhouette])
print("Saved summary.csv, image_comparison.csv, and PNG captures; no traversal budgets exhausted.")

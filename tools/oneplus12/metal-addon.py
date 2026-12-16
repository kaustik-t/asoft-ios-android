"""Build the optional 24A446 OnePlus Metal update from pinned release add-ons."""
import argparse
import hashlib
import json
import shutil
import subprocess
import tarfile
import tempfile
import sys
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("asoft_hosted", type=Path)
parser.add_argument("original_addon", type=Path)
parser.add_argument("oneios_24a446_addon", type=Path)
parser.add_argument("--seed-kit", type=Path, help="Pinned hosted27 helper kit")
args = parser.parse_args()
sys.path.insert(0, str(args.asoft_hosted / "sapd/addon"))
import sapd_addon as addon

root = Path(__file__).resolve().parents[2]
assets = root / "app/src/debug/assets/hosted"
pins = json.loads((root / "app/src/main/assets/hosted/runtime.json").read_text())["gpu_addon"]


def read_checked(path, digest):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"Unexpected SHA-256 for {path}")
    return addon.validate(data)


old = read_checked(args.original_addon, pins["sha256"])
new = read_checked(args.oneios_24a446_addon, "70421f3ec888646da5333be2d73b3b94f737f06a257489a833cdf7574d8c83b3")
metal = {e.name: e for e in new if e.name.startswith("addons/NativeAdrenoMetal")}
if set(metal) != {e.name for e in old if e.name.startswith("addons/NativeAdrenoMetal")}:
    raise ValueError("Unexpected Metal bundle layout")
plugin_path = "camera/MediaCapture/H9ISP.mediacapture"
installer_path = "camera/oneios-camera-install"
plugin = (root / "app/src/main/assets/hosted/24A446/H9ISP.mediacapture").read_bytes()
if hashlib.sha256(plugin).hexdigest() != "1c5724875d717aae87c19e7e2812643229275a984d15f554b275563a54f653c7":
    raise ValueError("Unexpected capture plug-in")
here = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as temp:
    obj = Path(temp) / "camera.o"
    exe = Path(temp) / "oneios-camera-install"
    subprocess.run(["clang", "-target", "arm64-apple-ios16.0", "-Os", "-ffreestanding", "-c",
                    here / "camera-install.c", "-o", obj], check=True)
    subprocess.run(["ld64.lld", "-arch", "arm64", "-platform_version", "ios", "16.0", "16.0",
                    "-adhoc_codesign", "-no_uuid", "-o", exe, obj, here / "libSystem.tbd"], check=True)
    installer = exe.read_bytes()
    subprocess.run(["clang", "-target", "arm64-apple-ios16.0", "-Os", "-ffreestanding", "-c",
                    here / "bluetooth-start.c", "-o", obj], check=True)
    subprocess.run(["ld64.lld", "-arch", "arm64", "-platform_version", "ios", "16.0", "16.0",
                    "-adhoc_codesign", "-no_uuid", "-o", Path(temp) / "bt-start", obj, here / "libSystem.tbd"], check=True)
    bt = addon.Entry.from_data("oneios/bin/oneios-init", 0o755, (Path(temp) / "bt-start").read_bytes())
kit = json.loads((root / "setup/hosted27.json").read_text())["kit"]
with tarfile.open(args.seed_kit or assets / kit["url"].split("/")[-1]) as archive:
    manager = archive.extractfile("bin/helpers/oneios-init").read()
if hashlib.sha256(manager).hexdigest() != "accade48b7e8c7c33b525af0d72f673e5eea6371c8eebdfc7e0a7326f9459fe6":
    raise ValueError("Unexpected guest service manager")
bluetooth = [bt, addon.Entry.from_data("bluetooth/stock/oneios-init", 0o755, manager)]
camera = [addon.Entry.from_data(plugin_path, 0o755, plugin),
          addon.Entry.from_data(installer_path, 0o755, installer),
          addon.Entry.from_data("oneios/services.d/camera-install.conf", 0o644,
                                b"arg=/private/var/ngpu/camera/oneios-camera-install\nkeepalive=0\nbootstrap=0\n"),
          addon.Entry.from_data("oneios/enabled/camera-install", 0o644, b"")]
assets.mkdir(parents=True, exist_ok=True)
shutil.copyfile(args.original_addon, assets / pins["file"])
for name, replacements in [("oneplus-camera", {}), ("oneplus-metal", metal)]:
    merged = addon.build([replacements.get(e.name, e) for e in old] + camera + bluetooth)
    addon.validate(merged)
    hashes = [dict(item) for item in pins["cdhashes"]]
    for item in hashes:
        if item["name"] in replacements:
            item["cdhash"] = addon.macho_cdhash(addon.inflate(replacements[item["name"]]))
    for entry in [*camera[:2], *bluetooth]:
        hashes.append({"name": entry.name, "cdhash": addon.macho_cdhash(addon.inflate(entry))})
    variant = {"file": pins["file"], "sha256": hashlib.sha256(merged).hexdigest(),
               "size": len(merged), "cdhashes": hashes}
    (assets / (name + ".bin")).write_bytes(merged)
    (assets / (name + ".json")).write_text(json.dumps({"gpu_addon": variant}) + "\n")

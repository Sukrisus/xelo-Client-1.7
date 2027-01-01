#!/usr/bin/env python3
"""Build and run the CIT parser/pack/runtime host tests without Android."""

from __future__ import annotations

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import urllib.request
import zipfile


UUID = "11111111-1111-4111-8111-111111111111"
OTHER_UUID = "22222222-2222-4222-8222-222222222222"


def repository_root() -> Path:
    here = Path(__file__).resolve()
    for candidate in (here.parent, *here.parents):
        if (candidate / "app/src/main/cpp/via/src/Cit.cpp").is_file():
            return candidate
    raise RuntimeError("could not locate the repository root")


def json_include(root: Path, cache: Path) -> Path:
    configured = os.environ.get("JSON_INCLUDE")
    if configured:
        return Path(configured)
    candidates = [
        Path("/tmp/xelo-via-deps/json-3.11.3/include"),
        cache / "json-3.11.3/include",
    ]
    for candidate in candidates:
        if (candidate / "nlohmann/json.hpp").is_file():
            return candidate
    archive = cache / "json.tar.xz"
    url = "https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz"
    print(f"Downloading nlohmann JSON for host tests: {url}")
    try:
        urllib.request.urlretrieve(url, archive)
        shutil.unpack_archive(str(archive), str(cache))
    except Exception as error:
        raise RuntimeError(
            "nlohmann JSON is required; set JSON_INCLUDE or allow the test dependency download"
        ) from error
    candidate = cache / "json-3.11.3/include"
    if not (candidate / "nlohmann/json.hpp").is_file():
        raise RuntimeError("the downloaded JSON archive has an unexpected layout")
    return candidate


def zlib_library(cxx: str) -> str:
    configured = os.environ.get("ZLIB_LIBRARY")
    if configured:
        return configured
    for name in ("libz.so.1", "libz.so", "libz.dylib"):
        result = subprocess.run(
            [cxx, "-print-file-name=" + name],
            check=True,
            capture_output=True,
            text=True,
        ).stdout.strip()
        if result and Path(result).is_file():
            return result
    return "-lz"


def write_pack(root: Path, uuid: str, name: str, texture_marker: bytes) -> None:
    items = root / "assets/minecraft/optifine/cit/items"
    items.mkdir(parents=True)
    (root / "manifest.json").write_text(
        json.dumps({"format_version": 2, "header": {"uuid": uuid, "name": name}}),
        encoding="utf-8",
    )
    (items / "ember.properties").write_text(
        "type=item\n"
        "items=minecraft:diamond_sword\n"
        "texture=./ember.png\n"
        "nbt.display.Name=Ember Brand\n"
        "weight=5\n",
        encoding="utf-8",
    )
    (items / "ember.png").write_bytes(b"\x89PNG\r\n\x1a\n" + texture_marker)
    # Unsupported and out-of-scope files must not become item rules.
    (items / "block.properties").write_text(
        "type=block\ntexture=./ember.png\n", encoding="utf-8"
    )
    (items / "model.properties").write_text(
        "type=item\nitems=minecraft:stick\nmodel=minecraft:item/handheld\n",
        encoding="utf-8",
    )
    ctm = root / "assets/minecraft/optifine/ctm/items"
    ctm.mkdir(parents=True)
    (ctm / "ignored.properties").write_text(
        "type=item\nitems=minecraft:stick\ntexture=./ignored.png\n",
        encoding="utf-8",
    )
    (ctm / "ignored.png").write_bytes(b"not an active CIT texture")


def make_fixtures(root: Path) -> None:
    game = root / "game"
    (game / "minecraftpe").mkdir(parents=True)
    (game / "minecraftpe/global_resource_packs.json").write_text(
        json.dumps([UUID]), encoding="utf-8"
    )
    write_pack(game / "resource_packs/ActivePack", UUID, "Active", b"active-texture")
    write_pack(game / "resource_packs/DisabledPack", OTHER_UUID, "Disabled", b"disabled")

    zip_game = root / "zipgame"
    (zip_game / "minecraftpe").mkdir(parents=True)
    (zip_game / "minecraftpe/global_resource_packs.json").write_text(
        json.dumps([UUID]), encoding="utf-8"
    )
    (zip_game / "resource_packs").mkdir(parents=True)
    with zipfile.ZipFile(
        zip_game / "resource_packs/ActivePack.mcpack", "w", zipfile.ZIP_DEFLATED
    ) as archive:
        archive.writestr("manifest.json", json.dumps({"header": {"uuid": UUID}}))
        archive.writestr(
            "assets/minecraft/optifine/cit/items/ember.properties",
            "type=item\nitems=minecraft:diamond_sword\n"
            "texture=./ember.png\nnbt.display.Name=Ember Brand\n",
        )
        archive.writestr(
            "assets/minecraft/optifine/cit/items/ember.png",
            b"\x89PNG\r\n\x1a\nzip-texture",
        )


def main() -> None:
    root = repository_root()
    cxx = os.environ.get("CXX", "g++")
    with tempfile.TemporaryDirectory(prefix="xelo-cit-host-") as temporary:
        work = Path(temporary)
        fixtures = work / "fixtures"
        make_fixtures(fixtures)
        include = json_include(root, work)
        executable = work / "cit_host_tests"
        sources = [
            root / "app/src/main/cpp/via/tests/CitHostTests.cpp",
            root / "app/src/main/cpp/via/src/Cit.cpp",
            root / "app/src/main/cpp/via/src/CitPack.cpp",
            root / "app/src/main/cpp/via/src/CitRuntime.cpp",
        ]
        command = [
            cxx,
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-UNDEBUG",
            "-pthread",
            f"-I{root / 'app/src/main/cpp/via/src'}",
            f"-I{include}",
            f"-I{root / 'app/src/main/cpp/libHttpClient/External/zlib'}",
            *(str(source) for source in sources),
            zlib_library(cxx),
            "-o",
            str(executable),
        ]
        print("Building CIT host tests")
        subprocess.run(command, cwd=root, check=True)
        subprocess.run([str(executable), str(fixtures)], cwd=root, check=True)


if __name__ == "__main__":
    main()

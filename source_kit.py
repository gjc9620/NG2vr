"""Build or apply the NG2 VR source kit. Requires Python 3.9+ and Git."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from zipfile import ZIP_DEFLATED, ZipFile


ROOT_COMMIT = "b6e92005e2a637920a675ee339d21f9ff69ee646"
PACKAGING = Path(__file__).resolve().parent
TOOLS = ["source_kit.py", "SOURCE.txt", "README.txt", "split_release.py", "Make-Package.ps1",
         "Play-VR.cmd", "Play-VR.ps1", "test_vr_settings.ps1", "graphics-defaults.toml", "VR-settings.default.ini"]


def git(repo, *args, data=None):
    return subprocess.run(["git", "-C", str(repo), *args], input=data, check=True,
                          stdout=subprocess.PIPE).stdout


def pack(repo, output):
    if git(repo, "rev-parse", "HEAD").decode().strip() != ROOT_COMMIT:
        raise ValueError("This package targets ng2recomp v0.7.1")
    subs = git(repo, "submodule", "foreach", "--quiet", "--recursive",
               'printf "%s\\n" "$displaypath"').decode().splitlines()
    contents = {}
    manifest = {"base": ROOT_COMMIT, "patches": [], "additions": []}
    for name in [".", *subs]:
        path = repo / name
        # A release contains source changes, never generated game code, build
        # outputs or user data. Submodule changes are captured in their own patch.
        changed = git(path, "diff", "--ignore-submodules=all", "--name-only", "-z", "HEAD").decode()
        files = [s for s in changed.split("\0") if s]
        for file in files:
            p = Path(file)
            if p.parts[0] in {"generated", "game_files", "out", "userdata"} or (
                    p.suffix.lower() not in {".h", ".hpp", ".cpp", ".c", ".hlsl", ".hlsli", ".cmake", ".ps1", ".py"}
                    and p.name != "CMakeLists.txt"):
                raise ValueError(f"Review unexpected tracked release input {name}/{file}")
        if files:
            content = git(path, "diff", "--ignore-submodules=all", "--binary", "--no-ext-diff",
                          "HEAD", "--", *files)
            patch = "patches/" + ("ng2" if name == "." else name.replace("/", "-")) + ".patch"
            contents[patch] = content
            manifest["patches"].append({"repo": name, "base": git(path, "rev-parse", "HEAD").decode().strip(),
                                        "path": patch})
    extra = git(repo, "ls-files", "--others", "--exclude-standard", "-z", "--",
                "src/*.cpp", "src/*.h", "src/*.hpp", "src/gpu/shaders/*.hlsl", "src/gpu/shaders/*.hlsli",
                "packaging/windows/build-vr.ps1", "tests/*.cpp", "tests/*.h", "tests/*.hpp", "tests/*.py").decode()
    for name in filter(None, extra.split("\0")):
        content = (repo / name).read_bytes()
        contents["overlay/" + name] = content
        manifest["additions"].append({"path": name, "sha256": hashlib.sha256(content).hexdigest()})
    contents["manifest.json"] = json.dumps(manifest, indent=2).encode()
    for filename in TOOLS:
        contents[filename] = (PACKAGING / filename).read_bytes()
        if filename in ("README.txt", "SOURCE.txt"):
            contents[filename] = contents[filename].decode("utf-8-sig").encode("utf-8-sig")
    for name in ["LICENSE", "THIRD_PARTY.md", "thirdparty/plume/LICENSE", "thirdparty/XenosRecomp/LICENSE.md", "thirdparty/rexglue-sdk/LICENSE",
                 "thirdparty/rexglue-sdk/thirdparty/sdl3/LICENSE.txt"]:
        contents["licenses/" + name] = (repo / name).read_bytes()
    with ZipFile(output, "x", ZIP_DEFLATED, compresslevel=9) as archive:
        for name, content in contents.items():
            archive.writestr(name, content)
    print(f"{output}: {output.stat().st_size:,} bytes")


def apply(repo):
    manifest = json.loads((PACKAGING / "manifest.json").read_text(encoding="utf8"))
    if git(repo, "rev-parse", "HEAD").decode().strip() != ROOT_COMMIT or manifest["base"] != ROOT_COMMIT:
        raise ValueError("Checkout must be pinned to ng2recomp v0.7.1")
    # Preflight all patches and overlays before making the first write.
    patches = []
    for item in manifest["patches"]:
        target = repo / item["repo"]
        if git(target, "rev-parse", "HEAD").decode().strip() != item["base"]:
            raise ValueError(f"Wrong submodule revision at {target}")
        content = (PACKAGING / item["path"]).read_bytes()
        git(target, "apply", "--check", "--whitespace=nowarn", "-", data=content)
        patches.append((target, content))
    additions = []
    for item in manifest["additions"]:
        dest = repo / item["path"]
        content = (PACKAGING / "overlay" / item["path"]).read_bytes()
        if dest.exists() or hashlib.sha256(content).hexdigest() != item["sha256"]:
            raise ValueError(f"Overlay conflict or damaged file at {dest}")
        additions.append((dest, content))
    for target, content in patches:
        git(target, "apply", "--whitespace=nowarn", "-", data=content)
    for dest, content in additions:
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(content)
    print(f"VR source applied to {repo}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    create = actions.add_parser("pack")
    create.add_argument("checkout", type=Path)
    create.add_argument("zip", type=Path)
    actions.add_parser("apply").add_argument("checkout", type=Path)
    args = parser.parse_args()
    if args.action == "pack":
        pack(args.checkout.resolve(), args.zip)
    else:
        apply(args.checkout.resolve())

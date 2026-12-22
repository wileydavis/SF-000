"""One-way, first-run copy. Neither the source nor an existing target is updated."""
import json
import os
from pathlib import Path
import shutil
import stat
import sys
import tempfile


def clone(source, target):
    source = source.expanduser().resolve(strict=True)
    if os.path.lexists(target):
        raise ValueError("Grid data already exists. Nothing was changed.")
    if source == target or source in target.parents or target in source.parents:
        raise ValueError("The two library directories must be separate.")
    root = source / "session.json"
    if root.is_symlink() or not root.is_file():
        raise ValueError("Expected a regular session.json in " + str(source))
    raw = root.read_bytes()
    obj = json.loads(raw.decode("utf-8-sig"))
    if not isinstance(obj, dict) or not obj:
        raise ValueError("The source session is not an SF-000 object.")
    # Disable stored external device routes only in this test copy.
    obj.pop("laneOut", None)
    obj.pop("laneIn", None)
    files = []
    for media in ("clips", "samples"):
        d = source / media
        if d.is_symlink() or (d.exists() and not d.is_dir()):
            raise ValueError("Expected a regular media directory at " + str(d))
        if not d.exists():
            continue
        def fail(exc):
            raise exc
        for parent, directories, names in os.walk(str(d), onerror=fail, followlinks=False):
            for name in directories + names:
                file = Path(parent) / name
                mode = file.lstat().st_mode
                if stat.S_ISDIR(mode):
                    continue
                if not stat.S_ISREG(mode):
                    raise ValueError("Links and special files cannot be copied. Check " + str(file))
                files.append(file)
    target.parent.mkdir(parents=True, exist_ok=True)
    available = shutil.disk_usage(target.parent).free
    if sum(f.stat().st_size for f in files) + 2 * len(raw) >= available:
        raise ValueError("Insufficient space for an independent copy.")
    # Rebase paths only for material managed by SF-000 itself. Other source paths
    # keep their role as references, as in the original sample library.
    def rebase(value):
        if isinstance(value, dict):
            return {k: rebase(v) for k, v in value.items()}
        if isinstance(value, list):
            return [rebase(v) for v in value]
        if isinstance(value, str) and any(value.startswith(str(source / sub) + "/")
                                         for sub in ("samples", "clips")):
            return str(target / Path(value).relative_to(source))
        return value
    with tempfile.TemporaryDirectory(prefix=".grid-copy-", dir=str(target.parent)) as tmp:
        stage = Path(tmp)
        for f in files:
            dest = stage / f.relative_to(source)
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(str(f), str(dest), follow_symlinks=False)
            if dest.is_symlink() or dest.stat().st_size != f.stat().st_size:
                raise ValueError("A source media file changed. Try again with both apps closed.")
        session = stage / "session.json"
        session.write_text(json.dumps(rebase(obj), ensure_ascii=False, allow_nan=False),
                           encoding="utf-8")
        if root.read_bytes() != raw:
            raise ValueError("Source session changed during the copy. Try again with both apps closed.")
        # Exclusive mkdir prevents a race with any existing test set. Only a fresh
        # directory gets the new files, with the session installed last.
        target.mkdir(mode=0o700, exist_ok=False)
        marker = target / ".copying"
        marker.touch(exist_ok=False)
        for name in ("clips", "samples", "session.json"):
            if (stage / name).exists():
                (stage / name).rename(target / name)
        marker.unlink()
    print("Copied session and", len(files), "media files to", target)
    print("Grid starts with its own device, online and library settings.")


def main():
    if len(sys.argv) > 2:
        raise ValueError("Pass at most one source library folder.")
    support = Path.home() / "Library" / "Application Support"
    home = support / "SF-000"
    if len(sys.argv) == 2:
        src = Path(sys.argv[1])
    else:
        places = home / "places.json"
        info = json.loads(places.read_text(encoding="utf-8-sig")) if places.exists() else {}
        chosen = info.get("library") or "(home)"
        src = home if chosen == "(home)" else Path(chosen)
    clone(src, support / "SF-000 Grid")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RecursionError) as error:
        sys.exit("Copy stopped. " + str(error))

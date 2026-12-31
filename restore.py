"""Restore the ten optional open films from the documented Wikimedia versions."""
import csv
from hashlib import sha256
from pathlib import Path
from tempfile import NamedTemporaryFile
from urllib.request import Request, urlopen

root = Path(__file__).resolve().parent
(root / "examples").mkdir(exist_ok=True)
with (root / "web/films.csv").open(encoding="utf-8") as manifest:
    for row in csv.DictReader(manifest):
        if row["type"] != "video":
            continue
        dest = root / "examples" / Path(row["file"]).name
        if dest.exists():
            print("Keeping", dest.name)
            continue
        url = row["source"]
        if not url.startswith("https://upload.wikimedia.org/wikipedia/commons/transcoded/"):
            raise ValueError("Unexpected source")
        req = Request(url, headers={"User-Agent": "DimLocal/1.0 (https://github.com/kaclark/dim-facil)"})
        digest = sha256()
        with NamedTemporaryFile(dir=dest.parent, prefix=".download-", delete=False) as tmp:
            path = Path(tmp.name)
        try:
            with urlopen(req, timeout=120) as source, path.open("wb") as target:
                for chunk in iter(lambda: source.read(1024 * 512), b""):
                    digest.update(chunk)
                    target.write(chunk)
            if digest.hexdigest() != row["sha256"]:
                raise ValueError("Different Wikimedia transcode for " + dest.name)
            if not dest.exists():
                path.chmod(0o644)
                path.rename(dest)
                print("Restored", dest.name)
        finally:
            path.unlink(missing_ok=True)

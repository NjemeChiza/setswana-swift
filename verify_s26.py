"""Check the published S26 model archive without extracting files."""
import argparse
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile

ARCHIVE_SHA256 = "2ca5e3442cabd6271f13ecc66ae1d2b72f2ee756bac4bef3649d330d89f5908c"


def digest(stream):
    result = hashlib.sha256()
    for block in iter(lambda: stream.read(1024 * 1024), b""):
        result.update(block)
    return result.hexdigest()


def verify(path):
    manifest = json.loads(Path(__file__).with_name("s26-manifest.json").read_text())
    with path.open("rb") as stream:
        if digest(stream) != ARCHIVE_SHA256:
            raise SystemExit("Archive SHA-256 mismatch. Do not install this download.")
    with ZipFile(path) as archive:
        for item in manifest["files"]:
            name = manifest["directory"] + "/" + item["name"]
            with archive.open(name) as stream:
                if (archive.getinfo(name).file_size != item["bytes"]
                        or digest(stream) != item["sha256"]):
                    raise SystemExit("Verification failed for " + name)
            print("Verified", name)
    print("Archive and all runtime files verified.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    verify(parser.parse_args().archive)

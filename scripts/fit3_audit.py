"""Read-only GitHub and Google Drive release verification."""

import json
import os
import re
import subprocess
from urllib.parse import urlencode
from fit3_evidence import require
from qa_fit3_release import STOCK_SHA


def package_name(tag):
    """Release file name without its suffix. Tags up to v0.18.4 keep the old one."""
    old = tuple(map(int, tag[1:].split("."))) <= (0, 18, 4)
    return ("deathwatch-fw-" if old else "gallaxy-fit-3-vox-relay-") + tag


def read(*args):
    return subprocess.check_output(args, text=True).strip()


def verify(tag, commit, release, files, metadata, checksum):
    package = package_name(tag) + ".bin"
    require(
        release["tagName"] == tag
        and not release["isDraft"]
        and not release["isPrerelease"],
        "not a published release",
    )
    require(
        not any(f["name"].endswith(".bin") for f in release["assets"]),
        "firmware must be Drive-only",
    )
    require(
        not re.search(r"(drive|docs)\.google\.com|googleusercontent", release["body"]),
        "Drive link in public release notes",
    )
    data = files[package]
    sha = data["sha256Checksum"]
    require(
        re.fullmatch("[a-f0-9]{64}", sha) and sha in release["body"],
        "release hash mismatch",
    )
    verify_metadata(tag, commit, sha, int(data["size"]), metadata, checksum)
    return sha


def verify_metadata(tag, commit, sha, size, metadata, checksum):
    package = package_name(tag) + ".bin"
    require(10 << 20 <= size <= 12000000, "invalid production size")
    require(checksum.split() == [sha, package], "checksum file mismatch")
    expected = dict(
        version=tag,
        commit=commit,
        sha256=sha,
        size=size,
        variant="release",
        dirty=False,
        languages="en,ko",
        bluetooth_patches=False,
        stock_sha256=STOCK_SHA,
        firmware="R390XXU0AZA3",
        image_files="all",
    )
    for k, v in expected.items():
        require(
            metadata[k] == v and type(metadata[k]) is type(v), f"wrong metadata: {k}"
        )


def audit(tag):
    commit = read("git", "rev-parse", f"refs/tags/{tag}^{{commit}}")
    remote = read(
        "git", "ls-remote", "origin", f"refs/tags/{tag}", f"refs/tags/{tag}^{{}}"
    )
    require(
        remote and remote.splitlines()[-1].split()[0] == commit, "remote tag mismatch"
    )
    release = json.loads(
        read(
            "gh",
            "release",
            "view",
            tag,
            "--json",
            "url,body,tagName,isDraft,isPrerelease,assets",
        )
    )
    token = read(
        "gcloud",
        "auth",
        "print-access-token",
        "--account=" + os.getenv("DW_GDRIVE_ACCOUNT", "rootsik1221@gmail.com"),
    )

    def get(path="", **query):
        # Avoid including OAuth credentials in argv, logs and exceptions.
        url = (
            "https://www.googleapis.com/drive/v3/files" + path + "?" + urlencode(query)
        )
        return subprocess.run(
            ["curl", "-fsS", "--max-time", "45", "--retry", "2", "-H", "@-", url],
            input="Authorization: Bearer " + token + "\n",
            check=True,
            text=True,
            stdout=subprocess.PIPE,
        ).stdout

    def child(parent, name):
        escaped = name.replace("\\", "\\\\").replace("'", "\\'")
        result = json.loads(
            get(
                q=f"'{parent}' in parents and name='{escaped}' and trashed=false",
                fields="nextPageToken,files(id,name,size,sha256Checksum,mimeType)",
            )
        )
        require(
            not result.get("nextPageToken") and len(result["files"]) == 1,
            f"missing or ambiguous Drive item: {name}",
        )
        return result["files"][0]

    parent = "root"
    for folder in [*os.getenv("DW_GDRIVE_FOLDER", "Warhammer40k VOX RELAY/BIN").split("/"), tag]:
        item = child(parent, folder)
        require(
            item["mimeType"] == "application/vnd.google-apps.folder",
            f"not a folder: {folder}",
        )
        parent = item["id"]
    base = package_name(tag)
    files = {
        base + suffix: child(parent, base + suffix)
        for suffix in (".bin", ".bin.sha256", ".build-info.json")
    }

    def sidecar(suffix):
        return get("/" + files[base + suffix]["id"], alt="media")

    sha = verify(
        tag,
        commit,
        release,
        files,
        json.loads(sidecar(".build-info.json")),
        sidecar(".bin.sha256"),
    )
    print("Verified", release["url"], commit, sha)

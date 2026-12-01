#!/usr/bin/env python3
"""Empacota o perfil CPU Linux com Qt e PortAudio fornecidos pelo sistema."""

import argparse
import hashlib
import shutil
import subprocess
import tarfile
import tempfile
from pathlib import Path


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--build", type=Path, required=True)
    p.add_argument("--nemo", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--cmake", default="cmake")
    args = p.parse_args()
    repo = Path(__file__).resolve().parents[1]
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.out) as tmp:
        stage = Path(tmp) / "escutenus-live"
        subprocess.run(
            [
                args.cmake,
                "--install",
                str(args.build.resolve()),
                "--prefix",
                str(stage.resolve()),
            ],
            check=True,
        )
        lib = stage / "lib"
        lib.mkdir()
        hashes = repo / "docs/reproducao/runtime-cpu.sha256"
        runtime = args.nemo.resolve()
        for entry in hashes.read_text().splitlines():
            expected, filename = entry.split(maxsplit=1)
            source = runtime / filename
            with source.open("rb") as f:
                if hashlib.file_digest(f, "sha256").hexdigest() != expected:
                    p.error(f"Biblioteca diferente do perfil CPU validado: {source}")
            shutil.copy2(source, lib / source.name)
        for link in (runtime / "lib").glob("*.so*"):
            if link.is_symlink() and (lib / link.resolve().name).exists():
                (lib / link.name).symlink_to(link.readlink().name)
        shutil.copytree(
            runtime / "share/licenses", stage / "share/licenses", dirs_exist_ok=True
        )
        shutil.copytree(
            repo / "docs/reproducao", stage / "share/escutenus-live/reproducao"
        )
        shutil.copy(repo / "docs/licencas.md", stage / "share/escutenus-live")
        shutil.copy(repo / "docs/instalacao.md", stage / "LEIA-ME.md")
        digest = stage / "SHA256SUMS"
        with digest.open("w") as manifest:
            for file in sorted(stage.rglob("*")):
                if file.is_file() and file != digest and not file.is_symlink():
                    with file.open("rb") as f:
                        sha = hashlib.file_digest(f, "sha256").hexdigest()
                    print(sha, file.relative_to(stage), sep="  ", file=manifest)
        # Validate that the archive's worker actually loads the bundled libraries.
        worker = stage / "bin/escutenus-worker"
        linked = subprocess.check_output(["ldd", str(worker)], text=True)
        if "not found" in linked or not any(
            "libnemo_speech_asr_c" in line and str(stage.resolve()) in line
            for line in linked.splitlines()
        ):
            p.error("O auxiliar não resolveu o runtime empacotado")
        subprocess.run(
            [
                "python3",
                str(repo / "tests/itn.py"),
                str(worker),
                str(stage / "share/escutenus-live/itn/pt"),
            ],
            check=True,
        )
        identity = (args.build / "identity.h").read_text()
        version = next(
            s.split('"')[1]
            for s in identity.splitlines()
            if s.startswith("#define LIVE_VERSION")
        )
        commit = next(
            s.split('"')[1][:12]
            for s in identity.splitlines()
            if s.startswith("#define LIVE_COMMIT")
        )
        target = args.out / f"escutenus-live-{version}-{commit}-linux-x86_64-cpu.tar.gz"
        archive = Path(tmp) / target.name
        with tarfile.open(archive, "w:gz") as tar:
            tar.add(stage, arcname="escutenus-live")
        archive.replace(target)
        print(target)


if __name__ == "__main__":
    main()

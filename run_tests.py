"""Build and run the three host-only fixtures with GCC."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory
import os

ROOT = Path(__file__).resolve().parent


def main():
    models = sorted((ROOT / "Motors").glob("HTDW-*.c"))
    if len(models) != 3:
        raise SystemExit("Expected three motor profiles")
    with TemporaryDirectory() as build:
        for model in models:
            binary = Path(build) / (model.stem + (".exe" if os.name == "nt" else ""))
            run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                 "-I", "Src", "-I", "Core/Inc", "Src/ht_protocol.c", "Src/bench.c",
                 str(model), "tests/bench_test.c", "-o", str(binary), "-lm"],
                check=True, cwd=ROOT)
            run([str(binary)], check=True, cwd=ROOT)


if __name__ == "__main__":
    main()

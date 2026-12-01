"""Build the variant-specific embedded page and its deterministic gzip asset."""

import argparse
import gzip
from pathlib import Path
import re


def select_section(source: str, name: str, keep: bool) -> str:
    begin = f"<!-- {name}_BEGIN -->"
    end = f"<!-- {name}_END -->"
    if source.count(begin) != source.count(end):
        raise ValueError(f"Unbalanced {name} page markers")
    if not keep:
        return re.sub(re.escape(begin) + r".*?" + re.escape(end), "", source, flags=re.S)
    return source.replace(begin, "").replace(end, "")


def build_page(source: str, variant: str, partition_layout_mb: int = 4) -> str:
    if variant not in ("next", "refiz"):
        raise ValueError(f"Unknown display variant: {variant}")
    if partition_layout_mb not in (4, 8):
        raise ValueError(f"Unknown partition layout: {partition_layout_mb} MB")
    source = select_section(source, "REFIZ_ONLY", variant == "refiz")
    source = select_section(source, "4MB_ONLY", partition_layout_mb == 4)
    return select_section(source, "8MB_ONLY", partition_layout_mb == 8)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--variant", choices=("next", "refiz"), required=True)
    parser.add_argument("--partition-layout-mb", choices=(4, 8), type=int, default=4)
    args = parser.parse_args()
    data = build_page(
        args.source.read_text(encoding="utf-8"), args.variant, args.partition_layout_mb
    ).encode("utf-8")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(data)
    Path(str(args.output) + ".gz").write_bytes(gzip.compress(data, compresslevel=9, mtime=0))

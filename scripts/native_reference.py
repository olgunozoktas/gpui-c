"""Summarize every round in the published native comparison."""
from decimal import Decimal
from pathlib import Path
import re
from statistics import median

WORKLOADS = [
    ("Arena · 10K raw", "Arena raw", "Rust raw arena"),
    ("Arena · 10K zeroed", "Arena initialized", "Rust/GPUI Arena"),
    ("Entities · 10K", "GPUI-C EntityStore", "Rust/GPUI EntityMap"),
    ("UTF-8 · 1 MB", "SIMD UTF-8 1MB [AVX512]", "Rust std::str"),
    ("Blend · 1080p", "SIMD Blend 1080p [AVX512]", "Rust Blend"),
    ("Hit test · 100K", "SIMD HitTest 100K [AVX512]", "Rust/GPUI HitTest"),
    ("Resize · 100K leaves", "Layout FULL", "Rust AoS Layout FULL"),
    ("Edit one leaf · 100K", "Layout INCR", "Rust AoS Layout INCR"),
    ("Scroll · 1M rows", "VirtualList: 1M var-height", "Rust Vec PrefixSum 1M scroll"),
    ("Update height · 1M", "VirtualList: 1M height", "Rust Vec PrefixSum 1M height"),
]


def native_results(root):
    report = Path(root, "reports/benchmarks/cloud-reference.txt")
    rounds = re.split(r"^Round \d+ of 8$", report.read_text(), flags=re.M)[1:]
    if len(rounds) != 8:
        raise ValueError("Expected eight rounds in the native reference")

    def read(block, prefix):
        values = re.findall("^" + re.escape(prefix) + r".*med=\s*([0-9.]+)", block, re.M)
        if len(values) != 1 or Decimal(values[0]) <= 0:
            raise ValueError(f"Missing or ambiguous median for {prefix}")
        return Decimal(values[0])

    for title, c, rust in WORKLOADS:
        a, b = ([read(block, prefix) for block in rounds] for prefix in (c, rust))
        x, y = median(a), median(b)
        yield (title, f"{x:.3f}", f"{y:.3f}", f"{y/x:.2f}×",
               f"{sum(i < j for i, j in zip(a, b))}/8")


if __name__ == "__main__":
    for row in native_results(Path(__file__).resolve().parents[1]):
        print("| " + " | ".join(row) + " |")

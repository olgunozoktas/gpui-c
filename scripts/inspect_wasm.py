#!/usr/bin/env python3
"""
Pure-stdlib WebAssembly binary inspector for GPUI-C.
Validates magic/version, memory limits, imports, exports, GSAP symbol presence/absence,
and scans Code section opcodes for SIMD128 prefix (0xFD) without Node.js or external tools.
"""
import argparse
import hashlib
import json
import os
import sys


def read_uleb128(data: bytes, pos: int):
    result = 0
    shift = 0
    while True:
        b = data[pos]
        pos += 1
        result |= (b & 0x7F) << shift
        if (b & 0x80) == 0:
            break
        shift += 7
    return result, pos


def read_sleb128(data: bytes, pos: int):
    result = 0
    shift = 0
    while True:
        b = data[pos]
        pos += 1
        result |= (b & 0x7F) << shift
        shift += 7
        if (b & 0x80) == 0:
            if b & 0x40:
                result |= -(1 << shift)
            break
    return result, pos


def read_str(data: bytes, pos: int):
    n, pos = read_uleb128(data, pos)
    s = data[pos:pos + n].decode("utf-8", errors="replace")
    return s, pos + n


def scan_body_for_simd(body: bytes) -> int:
    """Walk WASM function body instruction stream and count 0xFD (SIMD128) prefix opcodes."""
    pos = 0
    n = len(body)
    # Skip local declarations
    local_decl_count, pos = read_uleb128(body, pos)
    for _ in range(local_decl_count):
        _, pos = read_uleb128(body, pos)
        pos += 1  # valtype

    simd_ops = 0
    while pos < n:
        op = body[pos]
        pos += 1
        if op == 0x00 or op == 0x01 or op == 0x05 or op == 0x0B or op == 0x0F or op == 0x1A or op == 0x1B:
            continue
        elif op in (0x02, 0x03, 0x04):  # block, loop, if + blocktype
            bt = body[pos]
            if bt in (0x40, 0x7F, 0x7E, 0x7D, 0x7C, 0x7B, 0x70, 0x6F):
                pos += 1
            else:
                _, pos = read_sleb128(body, pos)
        elif op in (0x0C, 0x0D, 0x10, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0xD0, 0xD2):
            _, pos = read_uleb128(body, pos)
        elif op == 0x0E:  # br_table
            cnt, pos = read_uleb128(body, pos)
            for _ in range(cnt + 1):
                _, pos = read_uleb128(body, pos)
        elif op == 0x11:  # call_indirect
            _, pos = read_uleb128(body, pos)
            _, pos = read_uleb128(body, pos)
        elif op == 0x1C:  # select t*
            cnt, pos = read_uleb128(body, pos)
            pos += cnt
        elif 0x28 <= op <= 0x3E:  # load/store memarg
            _, pos = read_uleb128(body, pos)
            _, pos = read_uleb128(body, pos)
        elif op in (0x3F, 0x40):  # memory.size / memory.grow
            _, pos = read_uleb128(body, pos)
        elif op == 0x41:  # i32.const
            _, pos = read_sleb128(body, pos)
        elif op == 0x42:  # i64.const
            _, pos = read_sleb128(body, pos)
        elif op == 0x43:  # f32.const
            pos += 4
        elif op == 0x44:  # f64.const
            pos += 8
        elif op == 0xFC:  # misc prefix (trunc_sat, memory.copy/fill, table ops)
            sub, pos = read_uleb128(body, pos)
            if sub in (8, 12, 14):  # memory.init, table.init, table.copy
                _, pos = read_uleb128(body, pos)
                _, pos = read_uleb128(body, pos)
            elif sub in (9, 11, 13, 15, 16, 17):
                _, pos = read_uleb128(body, pos)
            elif sub == 10:  # memory.copy
                _, pos = read_uleb128(body, pos)
                _, pos = read_uleb128(body, pos)
        elif op == 0xFD:  # SIMD128 prefix!
            simd_ops += 1
            sub, pos = read_uleb128(body, pos)
            if sub <= 11 or sub in (92, 93):  # v128.load* / v128.store*
                _, pos = read_uleb128(body, pos)
                _, pos = read_uleb128(body, pos)
            elif sub in (12, 13):  # v128.const / i8x16.shuffle (16 imm bytes)
                pos += 16
            elif 21 <= sub <= 34:  # extract_lane / replace_lane (1 lane byte)
                pos += 1
            elif 84 <= sub <= 91:  # v128.load*_lane / store*_lane (memarg + 1 lane byte)
                _, pos = read_uleb128(body, pos)
                _, pos = read_uleb128(body, pos)
                pos += 1
        elif op == 0xFE:  # threads/atomics prefix
            sub, pos = read_uleb128(body, pos)
            if sub != 0x03:
                _, pos = read_uleb128(body, pos)
                _, pos = read_uleb128(body, pos)
        else:
            # All standard scalar arithmetic/conversion ops have zero immediates
            continue
    return simd_ops


def inspect_wasm(path: str) -> dict:
    with open(path, "rb") as f:
        data = f.read()

    if len(data) < 8 or data[:4] != b"\x00asm":
        raise ValueError(f"Invalid WASM magic in {path}")
    version = int.from_bytes(data[4:8], "little")
    if version != 1:
        raise ValueError(f"Unsupported WASM version {version}")

    pos = 8
    imports = []
    exports = []
    memories = []
    custom_sections = []
    func_count = 0
    simd_opcode_count = 0

    while pos < len(data):
        sec_id = data[pos]
        pos += 1
        sec_len, pos = read_uleb128(data, pos)
        sec_end = pos + sec_len
        p = pos

        if sec_id == 0:  # Custom
            cname, p = read_str(data, p)
            custom_sections.append(cname)
        elif sec_id == 2:  # Import
            cnt, p = read_uleb128(data, p)
            for _ in range(cnt):
                mod, p = read_str(data, p)
                name, p = read_str(data, p)
                kind = data[p]
                p += 1
                if kind == 0:  # func
                    _, p = read_uleb128(data, p)
                elif kind == 1:  # table
                    p += 1
                    flags = data[p]; p += 1
                    _, p = read_uleb128(data, p)
                    if flags & 1:
                        _, p = read_uleb128(data, p)
                elif kind == 2:  # memory
                    flags = data[p]; p += 1
                    _, p = read_uleb128(data, p)
                    if flags & 1:
                        _, p = read_uleb128(data, p)
                elif kind == 3:  # global
                    p += 2
                imports.append(f"{mod}.{name}")
        elif sec_id == 5:  # Memory
            cnt, p = read_uleb128(data, p)
            for _ in range(cnt):
                flags = data[p]; p += 1
                min_p, p = read_uleb128(data, p)
                max_p = None
                if flags & 1:
                    max_p, p = read_uleb128(data, p)
                memories.append({"initial_pages": min_p, "max_pages": max_p, "shared": bool(flags & 2)})
        elif sec_id == 7:  # Export
            cnt, p = read_uleb128(data, p)
            for _ in range(cnt):
                name, p = read_str(data, p)
                kind = data[p]; p += 1
                _, p = read_uleb128(data, p)
                kind_str = {0: "func", 1: "table", 2: "memory", 3: "global"}.get(kind, str(kind))
                exports.append({"name": name, "kind": kind_str})
        elif sec_id == 10:  # Code
            cnt, p = read_uleb128(data, p)
            func_count = cnt
            for _ in range(cnt):
                body_len, p = read_uleb128(data, p)
                body = data[p:p + body_len]
                p += body_len
                simd_opcode_count += scan_body_for_simd(body)

        pos = sec_end

    export_names = [e["name"] for e in exports]
    gsap_exports = [n for n in export_names if "gsap" in n.lower()]
    return {
        "file": os.path.basename(path),
        "bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "version": version,
        "function_count": func_count,
        "simd128_opcodes": simd_opcode_count,
        "imports": imports,
        "memories": memories,
        "export_count": len(exports),
        "exports": export_names,
        "gsap_exports": gsap_exports,
        "custom_sections": custom_sections,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("wasm_file")
    ap.add_argument("--expect-simd", choices=["yes", "no", "any"], default="any")
    ap.add_argument("--expect-gsap", choices=["yes", "no", "any"], default="any")
    ap.add_argument("--allowed-imports", default="env.now_ms")
    ap.add_argument("--json-out", default="")
    args = ap.parse_args()

    info = inspect_wasm(args.wasm_file)
    errors = []

    allowed = set(x.strip() for x in args.allowed_imports.split(",") if x.strip())
    unexpected_imports = [imp for imp in info["imports"] if imp not in allowed]
    if unexpected_imports:
        errors.append(f"Unexpected WASM imports: {unexpected_imports}")

    if args.expect_simd == "no" and info["simd128_opcodes"] > 0:
        errors.append(f"Scalar WASM contains {info['simd128_opcodes']} SIMD128 opcodes!")
    if args.expect_simd == "yes" and info["simd128_opcodes"] == 0:
        errors.append("SIMD128 WASM contains 0 SIMD128 opcodes!")

    if args.expect_gsap == "no" and info["gsap_exports"]:
        errors.append(f"GSAP-disabled WASM exports GSAP symbols: {info['gsap_exports']}")
    if args.expect_gsap == "yes" and not info["gsap_exports"]:
        errors.append("GSAP-enabled WASM exports no GSAP symbols!")

    for m in info["memories"]:
        if m["shared"]:
            errors.append("Portable baseline must not require SharedArrayBuffer/shared memory!")
        if m["max_pages"] is None:
            errors.append("WASM linear memory must specify explicit max_pages!")

    if args.json_out:
        os.makedirs(os.path.dirname(os.path.abspath(args.json_out)), exist_ok=True)
        with open(args.json_out, "w", encoding="utf-8") as f:
            json.dump(info, f, indent=2, sort_keys=True)

    print(
        f"[inspect_wasm] {info['file']}: {info['bytes']} B, funcs={info['function_count']}, "
        f"simd128_ops={info['simd128_opcodes']}, imports={info['imports']}, "
        f"exports={info['export_count']}, gsap_exports={len(info['gsap_exports'])}, "
        f"mem={info['memories']}"
    )
    if errors:
        for e in errors:
            sys.stderr.write(f"ERROR: {e}\n")
        sys.exit(1)


if __name__ == "__main__":
    main()

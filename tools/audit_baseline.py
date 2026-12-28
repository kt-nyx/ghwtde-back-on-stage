"""Inspect supported on-disk PE images without loading or executing them.

Produces local compatibility metadata: hashes, hook entry shapes, PE relocation
masks, instruction boundaries, and absolute operands. This is not a live-memory
check or permission to execute extracted game code in a helper.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

import capstone
import pefile


DLL_TARGETS = (
    ("input_hook_update", 0x703C0, "_ZN9InputHook6UpdateEv"),
    ("poll_sdl_events", 0x43360, "_Z13PollSDLEventsv"),
    ("controller_get_state", 0x69300, "_ZN15InputController14GetXInputStateEPN9InputHook7XIStateE"),
    ("controller_native_get_state", 0x68C50, "_ZN15InputController21GetXInputState_NativeEPN9InputHook7XIStateE"),
    ("underlying_xinput_stub", 0x70110, "_ZN9InputHook14XInputGetStateEmPNS_7XIStateE@8"),
    ("grab_bind_values", 0x683D0, "_ZN15InputController14GrabBindValuesEv"),
    ("get_string_value", 0x6FBF0, "_ZN9InputHook14GetStringValueEPKcS1_S1_PcS1_"),
    ("set_default_binds", 0x680C0, "_ZN15InputController15SetDefaultBindsEv"),
    ("save_key_binding", 0x6A230, "_ZN15InputController14SaveKeyBindingEj"),
    ("save_axis_binding", 0x6A340, "_ZN15InputController15SaveAxisBindingEj"),
    ("set_device_type", 0x6A7D0, "_ZN15InputController13SetDeviceTypeEi"),
    ("cfunc_pair_controller", 0x6EBF0, "_ZN9InputHook20CFunc_PairControllerEPN5GHWTP10LazyStructEPNS0_10LazyScriptE"),
    ("mod_guitar_update", 0x666E0, "_ZN3Mdl11GuitarInput9do_updateEv"),
    ("mod_vocals_highway_update", 0x76BE0, "_ZN3Mdl13VocalsHighway9do_updateEv"),
)

EXE_TARGETS = (
    ("native_guitar_update", 0x445E10),
    ("native_drums_update", 0x43B670),
    ("native_vocals_update", 0x474390),
    ("native_vocals_highway_update", 0x4709C0),
    ("pause_predicate_reference_not_called", 0x47C280),
)

EXPECTED_HASHES = {
    "GHWTDE.dll": "bbe9b29940fce311e3164d6ed4cc20eb28c11ff22b555f549448c4a6a5a82b84",
    "GHWT_Definitive.exe": "ddb3cceafeeaae4084dad39894731829e451b7d0d5c1ec3b6594c9844d97a79a",
    "SDL2.dll": "25003b5bb2bda0d5b558d357cd8eb6c96fa20d776b815950b46ff3444791d1cf",
}


def hx(value: int) -> str:
    return f"0x{value:08x}"


def relocations(pe: pefile.PE) -> list[dict]:
    result = []
    for block in getattr(pe, "DIRECTORY_ENTRY_BASERELOC", []):
        for item in block.entries:
            if item.type == pefile.RELOCATION_TYPE["IMAGE_REL_BASED_ABSOLUTE"]:
                continue
            width = 4 if item.type == pefile.RELOCATION_TYPE["IMAGE_REL_BASED_HIGHLOW"] else 8 if item.type == pefile.RELOCATION_TYPE["IMAGE_REL_BASED_DIR64"] else 0
            result.append({"rva": item.rva, "type": item.type, "width": width})
    return result


def masked_window(pe: pefile.PE, rva: int, length: int, relocs: list[dict]) -> dict:
    data = pe.get_data(rva, length)
    mask = bytearray(b"\xff" * len(data))
    matching = []
    unsupported = []
    for item in relocs:
        start, width = item["rva"], item["width"]
        if width and start < rva + len(data) and start + width > rva:
            left, right = max(start, rva) - rva, min(start + width, rva + len(data)) - rva
            mask[left:right] = b"\x00" * (right - left)
            matching.append({"rva": hx(start), "window_offset": start - rva, "width": width, "type": item["type"]})
        elif not width and rva <= start < rva + len(data):
            unsupported.append({"rva": hx(start), "type": item["type"]})
    pattern = " ".join(f"{byte:02x}" if keep else "??" for byte, keep in zip(data, mask))
    return {"length": len(data), "bytes_hex": data.hex(), "mask_hex": mask.hex(), "pattern": pattern, "relocations": matching, "unsupported_relocations": unsupported}


def section_name(pe: pefile.PE, rva: int) -> str | None:
    sec = pe.get_section_by_rva(rva)
    return sec.Name.rstrip(b"\0").decode("ascii", errors="replace") if sec else None


def target_metadata(pe: pefile.PE, label: str, rva: int, export: str | None, relocs: list[dict]) -> dict:
    base = pe.OPTIONAL_HEADER.ImageBase
    symbols = {s.name.decode(): s.address for s in getattr(getattr(pe, "DIRECTORY_ENTRY_EXPORT", None), "symbols", []) if s.name}
    sec = pe.get_section_by_rva(rva)
    result = {
        "name": label,
        "rva": hx(rva),
        "preferred_va": hx(base + rva),
        "section": section_name(pe, rva),
        "executable_section": bool(sec and sec.Characteristics & 0x20000000),
        "export_name": export,
        "actual_export_rva": hx(symbols[export]) if export in symbols else None,
        "export_matches": export is None or symbols.get(export) == rva,
        "window32": masked_window(pe, rva, 32, relocs),
        "window64": masked_window(pe, rva, 64, relocs),
    }
    dis = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    dis.detail = True
    instructions, operands = [], []
    for ins in dis.disasm(pe.get_data(rva, 64), base + rva):
        entry = {"offset": ins.address - (base + rva), "rva": hx(ins.address - base), "size": ins.size, "bytes_hex": ins.bytes.hex(), "mnemonic": ins.mnemonic, "operands": ins.op_str}
        instructions.append(entry)
        for op in ins.operands:
            kind, value, encoded_offset, encoded_size = None, 0, 0, 0
            if op.type == capstone.x86.X86_OP_MEM and op.mem.base == 0:
                kind = "segment_relative_memory" if op.mem.segment else "indexed_absolute_memory" if op.mem.index else "absolute_memory"
                value, encoded_offset, encoded_size = op.mem.disp & 0xFFFFFFFF, ins.disp_offset, ins.disp_size
            elif op.type == capstone.x86.X86_OP_IMM and base <= (op.imm & 0xFFFFFFFF) < base + pe.OPTIONAL_HEADER.SizeOfImage:
                if ins.group(capstone.CS_GRP_JUMP) or ins.group(capstone.CS_GRP_CALL):
                    kind, value, encoded_offset, encoded_size = "relative_control_target", op.imm & 0xFFFFFFFF, ins.imm_offset, ins.imm_size
                else:
                    kind, value, encoded_offset, encoded_size = "image_absolute_immediate_candidate", op.imm & 0xFFFFFFFF, ins.imm_offset, ins.imm_size
            if kind:
                field_rva = ins.address - base + encoded_offset
                covered = any(x["rva"] <= field_rva and x["rva"] + x["width"] >= field_rva + encoded_size and x["width"] for x in relocs)
                operands.append({"instruction_rva": hx(ins.address - base), "kind": kind, "address": hx(value), "referenced_rva": hx(value - base) if base <= value < base + pe.OPTIONAL_HEADER.SizeOfImage else None, "referenced_section": section_name(pe, value - base) if base <= value < base + pe.OPTIONAL_HEADER.SizeOfImage else None, "field_rva": hx(field_rva), "encoded_size": encoded_size, "pe_relocation_covers_field": covered})
    result["instructions"] = instructions
    result["operands"] = operands
    for minimum in (5, 6, 8, 16, 32):
        ends = [x["offset"] + x["size"] for x in instructions if x["offset"] + x["size"] >= minimum]
        result[f"whole_instruction_span_at_least_{minimum}"] = min(ends) if ends else None
    return result


def inspect_image(path: Path, target_spec: tuple, exe: bool = False) -> dict:
    data = path.read_bytes()
    pe = pefile.PE(data=data)
    relocs = relocations(pe)
    base = pe.OPTIONAL_HEADER.ImageBase
    targets = []
    for item in target_spec:
        label, address = item[:2]
        targets.append(target_metadata(pe, label, address - base if exe else address, None if exe else item[2], relocs))
    result = {
        "filename": path.name,
        "sha256": hashlib.sha256(data).hexdigest(),
        "size_bytes": len(data),
        "machine": hx(pe.FILE_HEADER.Machine),
        "preferred_image_base": hx(base),
        "size_of_image": hx(pe.OPTIONAL_HEADER.SizeOfImage),
        "entrypoint_rva": hx(pe.OPTIONAL_HEADER.AddressOfEntryPoint),
        "timestamp": pe.FILE_HEADER.TimeDateStamp,
        "relocations_stripped": bool(pe.FILE_HEADER.Characteristics & pefile.IMAGE_CHARACTERISTICS["IMAGE_FILE_RELOCS_STRIPPED"]),
        "dynamic_base": bool(pe.OPTIONAL_HEADER.DllCharacteristics & pefile.DLL_CHARACTERISTICS["IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE"]),
        "relocation_count": len(relocs),
        "unsupported_relocation_types": sorted({x["type"] for x in relocs if not x["width"]}),
        "targets": targets,
    }
    pe.close()
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    report = {"schema": 1, "inspection": "on-disk only; no library loading or code execution", "byte_mask_semantics": "compare (loaded_byte & mask) == (expected_byte & mask); ff=compare,00=ignore PE relocation operand only", "images": [inspect_image(args.game_dir / "GHWTDE.dll", DLL_TARGETS), inspect_image(args.game_dir / "GHWT_Definitive.exe", EXE_TARGETS, exe=True)], "file_hashes": []}
    for relative, expected in EXPECTED_HASHES.items():
        p = args.game_dir / relative
        actual = hashlib.sha256(p.read_bytes()).hexdigest()
        report["file_hashes"].append({"relative_path": relative, "sha256": actual, "expected_sha256": expected, "matches_expected": actual == expected})
    # Archive hashes are provenance only. The script dependency validator checks
    # required functions independently; unrelated archive edits are compatible.
    report["archive_provenance"] = [{"relative_path": name, "sha256": hashlib.sha256((args.game_dir / name).read_bytes()).hexdigest()} for name in ("DATA/PAK/tb.pak.xen", "DATA/PAK/tb.pab.xen")]
    failures = [f"hash differs: {x['relative_path']}" for x in report["file_hashes"] if not x["matches_expected"]]
    for image in report["images"]:
        for item in image["targets"]:
            if not item["export_matches"]:
                failures.append(f"export differs: {image['filename']}:{item['name']}")
            if not item["executable_section"]:
                failures.append(f"target not executable: {image['filename']}:{item['name']}")
            if item["window64"]["unsupported_relocations"]:
                failures.append(f"unhandled relocation: {image['filename']}:{item['name']}")
    report["failures"] = failures
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    text = ["GHWTDE ON-DISK BASELINE AUDIT", "No game/library code was loaded or executed.", ""]
    for image in report["images"]:
        text += [f"{image['filename']} sha256={image['sha256']}", f"preferred_base={image['preferred_image_base']} relocations={image['relocation_count']} dynamic_base={image['dynamic_base']}"]
        for item in image["targets"]:
            text += [f"  {item['name']} RVA={item['rva']} VA={item['preferred_va']} export_match={item['export_matches']}", f"    {item['window32']['pattern']}"]
    text += ["", "PASS" if not failures else "FAIL: " + "; ".join(failures), "", "PE masks cover loader relocation fields only. Relative CALL/JMP encodings stay fixed under image rebasing; their decoded absolute targets are reported separately. Unrelocated absolute image references require preferred-base loading or separate verified handling. Immediate candidates in an image address range can be ordinary data, including ASCII constants, rather than pointers. Segment-relative operands are reported separately. Metadata is not a live hook installation check."]
    args.output.with_suffix(".txt").write_text("\n".join(text) + "\n", encoding="utf-8")
    print(json.dumps({"output": str(args.output), "images": len(report["images"]), "targets": sum(len(x["targets"]) for x in report["images"]), "failures": failures}))
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())

"""Read PE64 DLL export names and ordinals without executing the DLL."""
from pathlib import Path
import struct


def exports(path):
    data = Path(path).read_bytes()

    def unpack(fmt, offset):
        size = struct.calcsize(fmt)
        if offset < 0 or offset + size > len(data):
            raise ValueError("Truncated PE file")
        return struct.unpack_from(fmt, data, offset)

    if data[:2] != b"MZ":
        raise ValueError("Expected a Windows PE DLL")
    nt = unpack("<I", 0x3C)[0]
    if data[nt:nt + 4] != b"PE\0\0":
        raise ValueError("Invalid PE signature")
    machine, section_count = unpack("<HH", nt + 4)
    optional_size = unpack("<H", nt + 20)[0]
    optional = nt + 24
    if machine != 0x8664 or unpack("<H", optional)[0] != 0x20B:
        raise ValueError("Only Windows x86-64 PE32+ DLLs are supported")
    if optional_size < 120 or not 0 < section_count < 97:
        raise ValueError("Invalid PE headers")
    export_rva, export_size = unpack("<II", optional + 112)
    if not export_rva or export_size < 40:
        raise ValueError("DLL has no export directory")
    headers_size = unpack("<I", optional + 60)[0]
    sections = []
    for index in range(section_count):
        entry = optional + optional_size + index * 40
        virtual_size, virtual_rva, raw_size, raw_offset = unpack("<IIII", entry + 8)
        sections.append((virtual_rva, max(virtual_size, raw_size), raw_offset, raw_size))

    def offset(rva, size=1):
        if rva < headers_size and rva + size <= min(headers_size, len(data)):
            return rva
        for start, span, raw, raw_size in sections:
            delta = rva - start
            if 0 <= delta and delta + size <= span and delta + size <= raw_size:
                result = raw + delta
                if result + size <= len(data):
                    return result
        raise ValueError("Export points outside the PE file")

    def string(rva):
        start = offset(rva)
        end = data.find(b"\0", start, min(start + 4096, len(data)))
        if end == -1:
            raise ValueError("Invalid PE export string")
        return data[start:end].decode("ascii")

    directory = offset(export_rva, 40)
    base, count, name_count, functions, names, ordinals = unpack("<IIIIII", directory + 16)
    if not 0 < count <= 65536 or name_count > count:
        raise ValueError("Invalid PE export counts")
    named = {}
    for index in range(name_count):
        name_rva = unpack("<I", offset(names + index * 4, 4))[0]
        ordinal_index = unpack("<H", offset(ordinals + index * 2, 2))[0]
        if ordinal_index >= count or ordinal_index in named:
            raise ValueError("Unsupported duplicate or aliased export ordinal")
        named[ordinal_index] = string(name_rva)
    result = []
    for index in range(count):
        function_rva = unpack("<I", offset(functions + index * 4, 4))[0]
        if function_rva:
            result.append({"name": named.get(index), "ordinal": base + index,
                           "forwarder": string(function_rva) if export_rva <= function_rva < export_rva + export_size else None})
    return result


def export_layout(path):
    return [{"ordinal": item["ordinal"], "name": item["name"]} for item in exports(path)]

#!/usr/bin/env python3
"""Read section and symbol sizes from a firmware ELF file.

The firmware builds (ESP8266, ESP32, ESP32-C2) write a 32-bit,
little-endian ELF file next to firmware.bin. This module reads its
section table and its symbol table with the Python standard library only,
so the size report of CI (tools/compare_build_size.py) needs no tool of
the compiler.

Only parts that take room on the device are counted: sections with the
"allocate" flag (SHF_ALLOC), and symbols with a size inside such a
section. Debug sections take no room on the device and are left out.

Use from Python:
    from elf_sizes import read_elf
    sections, symbols = read_elf(Path("firmware.elf"))
"""
import struct

# Values from the ELF format (System V ABI).
ELF_MAGIC = b"\x7fELF"
ELF_CLASS_32 = 1        # e_ident[4]: 32-bit file
ELF_LITTLE_ENDIAN = 1   # e_ident[5]: little-endian
SHT_PROGBITS = 1        # section type: code or data of the program
SHT_SYMTAB = 2          # section type: the symbol table
SHF_ALLOC = 2           # section flag: takes room on the device
# Layouts: the file header after its 16 first bytes, one section header,
# one symbol.
HEADER = struct.Struct("<HHIIIIIHHHHHH")
SECTION = struct.Struct("<IIIIIIIIII")
SYMBOL = struct.Struct("<IIIBBH")
# The largest file read (the biggest firmware ELF is about 30 MB).
MAX_ELF_BYTES = 256 * 1024 * 1024


class ElfError(ValueError):
    """The file is not a 32-bit little-endian ELF file or is broken."""


def text_at(table, offset):
    """The zero-ended name at `offset` of a string table."""
    end = table.find(b"\0", offset)
    if end < 0:
        raise ElfError("a name has no end")
    return table[offset:end].decode("utf-8", "replace")


def section_headers(data):
    """The section headers of the file as a list of dicts.

    Each dict has name, type, flags, offset, size and link.
    """
    # The 16 first bytes plus the rest of the file header must be there
    # before any of its fields can be read.
    if len(data) < 16 + HEADER.size:
        raise ElfError("the file is shorter than an ELF header")
    if data[:4] != ELF_MAGIC or data[4] != ELF_CLASS_32 \
            or data[5] != ELF_LITTLE_ENDIAN:
        raise ElfError("not a 32-bit little-endian ELF file")
    fields = HEADER.unpack_from(data, 16)
    shoff, shentsize, shnum, shstrndx = (fields[5], fields[10],
                                         fields[11], fields[12])
    if shentsize != SECTION.size or shoff + shnum * shentsize > len(data):
        raise ElfError("broken section table")
    raw = [SECTION.unpack_from(data, shoff + i * shentsize)
           for i in range(shnum)]
    if shstrndx >= shnum:
        raise ElfError("no section name table")
    names = section_bytes(data, raw[shstrndx][4], raw[shstrndx][5])
    return [{"name": text_at(names, s[0]), "type": s[1], "flags": s[2],
             "offset": s[4], "size": s[5], "link": s[6]} for s in raw]


def section_bytes(data, offset, size):
    """The `size` bytes of one section that start at `offset`."""
    if offset + size > len(data):
        raise ElfError("a section is outside the file")
    return data[offset:offset + size]


def symbol_sizes(data, sections):
    """Bytes per symbol name inside sections that take room on the device.

    Symbols of the same name (for example two "static" helpers in two
    files) are added together.
    """
    sizes = {}
    for table in (s for s in sections if s["type"] == SHT_SYMTAB):
        # "link" is the number of the section that holds the symbol names.
        if table["link"] >= len(sections):
            raise ElfError("the symbol table has no name table")
        strings = sections[table["link"]]
        names = section_bytes(data, strings["offset"], strings["size"])
        # The table must hold whole symbols and lie inside the file.
        if table["size"] % SYMBOL.size:
            raise ElfError("the symbol table holds a partial symbol")
        start = table["offset"]
        section_bytes(data, start, table["size"])
        for pos in range(start, start + table["size"], SYMBOL.size):
            name, _, size, _, _, index = SYMBOL.unpack_from(data, pos)
            if size and index < len(sections) and \
                    sections[index]["flags"] & SHF_ALLOC:
                key = text_at(names, name)
                sizes[key] = sizes.get(key, 0) + size
    return sizes


def read_elf(path):
    """Read one ELF file.

    Returns:
        tuple: ({section name: bytes}, {symbol name: bytes}), both only
        for what takes room on the device.
    Raises:
        ElfError: the file is not a usable ELF file.
        OSError: the file cannot be read.
    """
    if path.stat().st_size > MAX_ELF_BYTES:
        raise ElfError(f"larger than {MAX_ELF_BYTES} bytes")
    data = path.read_bytes()
    try:
        sections = section_headers(data)
        symbols = symbol_sizes(data, sections)
    except struct.error as error:
        raise ElfError(f"broken file: {error}") from error
    kept = {s["name"]: s["size"] for s in sections
            if s["flags"] & SHF_ALLOC and s["size"]}
    return kept, symbols

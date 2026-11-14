# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Shared IRX1 parsing and ABI checks for the module verifiers.

Each verify_*.py script checks one module. The checks common to every module
live here: IRX1 header, module identity, import and export tables compared
against src/iop/abi.json, and relocation types the BIOS loader accepts.
"""

import json
import struct
import sys
from collections import namedtuple
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ABI_MANIFEST = ROOT / 'src' / 'iop' / 'abi.json'

IMPORT_MARKER = 0x41e00000
EXPORT_MARKER = 0x41c00000
SHT_NOBITS = 8
SHT_REL = 9
SHF_ALLOC = 2
# R_MIPS_32, R_MIPS_26, R_MIPS_HI16, R_MIPS_LO16.
ALLOWED_RELOCATIONS = {2, 4, 5, 6}
STUB_RETURN = 0x03e00008
STUB_ORDINAL = 0x24000000

Section = namedtuple('Section', 'name type flags address offset size')


def library_key(name, version):
    return f'{name}@{version:04x}'


class Irx:
    """A parsed IRX1 module."""

    def __init__(self, path):
        self.path = Path(path)
        self.data = self.path.read_bytes()
        header = struct.unpack_from('<16sHHIIIIIHHHHHH', self.data)
        assert header[0][:7] == b'\x7fELF\x01\x01\x01', 'Expected little-endian ELF32'
        assert header[1:3] == (0xff80, 8), 'Expected MIPS IRX1'
        self.entry = header[4]
        records = [struct.unpack_from('<10I', self.data, header[6] + index * header[11])
                   for index in range(header[12])]
        strings = records[header[13]]
        names = self.data[strings[4]:strings[4] + strings[5]]
        self.sections = {}
        for record in records:
            name = names[record[0]:].split(b'\0', 1)[0].decode()
            self.sections[name] = Section(name, record[1], record[2],
                                          record[3], record[4], record[5])
        self.text = self.contents('.text')

    def contents(self, name):
        section = self.sections[name]
        return self.data[section.offset:section.offset + section.size]

    def has_section(self, name):
        return name in self.sections

    def allocated(self):
        """Concatenated .text, .rodata, and .data contents."""
        return b''.join(self.contents(name) for name in ('.text', '.rodata', '.data')
                        if name in self.sections)

    def loaded(self, address):
        """File bytes from a loaded virtual address to the end of its section."""
        for section in self.sections.values():
            if (section.flags & SHF_ALLOC and section.type != SHT_NOBITS
                    and section.address <= address < section.address + section.size):
                start = section.offset + address - section.address
                return self.data[start:section.offset + section.size]
        raise AssertionError(f'{address:#x} is outside loaded sections')

    def address_of(self, section_name, needle):
        """Virtual address of the first occurrence of needle in a section."""
        return self.sections[section_name].address + self.contents(section_name).index(needle)

    def text_words(self):
        return struct.unpack(f'<{len(self.text) // 4}I', self.text)

    def identity(self):
        """The module name and version from the .iopmod record."""
        identity, entry = struct.unpack_from('<II', self.contents('.iopmod'))
        assert entry == self.entry, '.iopmod entry differs from the ELF entry'
        name_address, version = struct.unpack_from('<IH', self.loaded(identity))
        return self.loaded(name_address).split(b'\0', 1)[0], version

    def _tables(self, marker):
        """Offsets past each library table header with the given marker in .text."""
        tables = {}
        for offset in range(0, len(self.text) - 20, 4):
            first, second = struct.unpack_from('<II', self.text, offset)
            if first != marker or second != 0:
                continue
            version, = struct.unpack_from('<H', self.text, offset + 8)
            name = self.text[offset + 12:offset + 20].split(b'\0', 1)[0].decode('ascii')
            key = library_key(name, version)
            assert key not in tables, f'Duplicate library table {key}'
            tables[key] = offset + 20
        return tables

    def imports(self):
        """Map of library key to the tuple of imported ordinals."""
        result = {}
        for key, offset in self._tables(IMPORT_MARKER).items():
            ordinals = []
            while True:
                jump, ordinal = struct.unpack_from('<II', self.text, offset)
                offset += 8
                if jump == 0 and ordinal == 0:
                    break
                assert jump == STUB_RETURN, f'{key} import stub is not jr $ra'
                assert ordinal & 0xffff0000 == STUB_ORDINAL, f'{key} import stub has no ordinal'
                ordinals.append(ordinal & 0xffff)
            result[key] = tuple(ordinals)
        return result

    def exports(self):
        """Map of library key to the tuple of export slot addresses."""
        result = {}
        for key, offset in self._tables(EXPORT_MARKER).items():
            slots = []
            while True:
                slot, = struct.unpack_from('<I', self.text, offset)
                offset += 4
                if slot == 0:
                    break
                slots.append(slot)
            result[key] = tuple(slots)
        return result

    def relocation_kinds(self):
        kinds = []
        for section in self.sections.values():
            if section.type != SHT_REL:
                continue
            assert section.size % 8 == 0, f'{section.name} has a partial entry'
            for offset in range(section.offset, section.offset + section.size, 8):
                kinds.append(struct.unpack_from('<II', self.data, offset)[1] & 255)
        return kinds


def load_abi():
    return json.loads(ABI_MANIFEST.read_text(encoding='utf-8'))


def check_identity(irx, name, version):
    actual_name, actual_version = irx.identity()
    assert actual_name == name, f'Module name {actual_name!r}, expected {name!r}'
    assert actual_version == version, f'Module version {actual_version:#06x}, expected {version:#06x}'


def check_abi(irx, module):
    """Compare the module's import and export tables with abi.json.

    Returns the export slots keyed by library, for module-specific checks.
    """
    abi = load_abi()
    description = abi['modules'][module]
    libraries = abi['libraries']

    expected_imports = {}
    for key, symbols in description.get('imports', {}).items():
        expected_imports[key] = tuple(libraries[key]['symbols'][symbol] for symbol in symbols)
    assert irx.imports() == expected_imports, (
        f'Import tables differ from abi.json:\n  built: {irx.imports()}\n  abi:   {expected_imports}')

    tables = []
    if 'exports' in description:
        tables.append(description['exports'])
    tables.extend(description.get('additional_exports', []))
    exports = irx.exports()
    expected_keys = {library_key(table['name'], table['version']) for table in tables}
    assert set(exports) == expected_keys, f'Export libraries {sorted(exports)}, expected {sorted(expected_keys)}'

    for table in tables:
        key = library_key(table['name'], table['version'])
        slots = exports[key]
        entries = table['entries']
        assert len(slots) == len(entries), f'{key} has {len(slots)} slots, expected {len(entries)}'
        by_symbol = {}
        for symbol, slot in zip(entries, slots):
            assert by_symbol.setdefault(symbol, slot) == slot, f'{key} slots for {symbol} differ'
        if '_start' in by_symbol:
            assert by_symbol['_start'] == irx.entry, f'{key} _start slot is not the entry point'
    return exports


def check_relocations(irx):
    kinds = irx.relocation_kinds()
    assert kinds, 'Relocatable pointers must be preserved'
    unsupported = set(kinds) - ALLOWED_RELOCATIONS
    assert not unsupported, f'Unsupported relocation types {sorted(unsupported)}'


def check_module(path, module, name, version):
    """Run every common check and return the parsed module and its exports."""
    irx = Irx(path)
    check_identity(irx, name, version)
    exports = check_abi(irx, module)
    check_relocations(irx)
    return irx, exports


def run(verify, default_paths):
    """Command-line entry point: verify each argument, or the default paths."""
    for filename in sys.argv[1:] or default_paths:
        verify(Path(filename))

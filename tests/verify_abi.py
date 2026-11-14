#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Check every IOP module in abi.json against its built IRX and its headers.

Usage: verify_abi.py MODULE_DIR

Each module's import and export tables must match abi.json and its relocations
must be ones the BIOS loader accepts. Module-specific checks live in the
individual verify_*.py scripts.

Headers follow the ownership rule in CODE_STYLE.md: every imported library is
declared in include/iop/<module>/<library>.h, in the exporting module's
directory, and a module's other headers are used only by that module.
"""

import re
import sys
from pathlib import Path

from irx import Irx, check_abi, check_relocations, load_abi


ROOT = Path(__file__).resolve().parents[1]

# Headers other modules may include although they declare no import library.
INTERFACE_HEADERS = {
    'intrman/syscall.h': 'the syscall selectors MODLOAD and THREADMAN issue',
    'intrman/interrupt_context.h': 'the interrupt frame THREADMAN saves and restores',
}


def module_directories():
    """Maps each IOP module in abi.json to its source directory, from
    cmake/Modules.cmake."""
    text = (ROOT / 'cmake' / 'Modules.cmake').read_text()
    iop_list = re.search(r'set\(TEALBIOS_IOP_MODULES(.*?)\)', text, re.S).group(1)
    directories = {}
    for directory, output in re.findall(r'^\s*(?:[\w.-]+=)?(\w+)/([\w.-]+)\s*$', iop_list, re.M):
        directories[Path(output).stem.lower()] = directory

    return directories


def exported_libraries(abi, directories):
    """Maps each library name to the directories of the modules exporting it."""
    exporters = {}
    for module, info in abi['modules'].items():
        tables = [info.get('exports')] + info.get('additional_exports', [])
        for table in filter(None, tables):
            exporters.setdefault(table['name'], set()).add(directories[module])

    return exporters


def check_headers(abi):
    directories = module_directories()
    exporters = exported_libraries(abi, directories)
    errors = []

    for key, library in abi['libraries'].items():
        name = library['name']
        headers = [ROOT / 'include' / 'iop' / directory / f'{name}.h'
                   for directory in sorted(exporters.get(name, ()))]
        header = next((path for path in headers if path.exists()), None)
        if header is None:
            errors.append(f'{key}: no header include/iop/<exporter>/{name}.h')
            continue

        text = header.read_text()
        for symbol in library['symbols']:
            if not re.search(rf'\b{symbol}\s*\(', text):
                errors.append(f'{header.relative_to(ROOT)}: {symbol} from {key} is not declared')

    sources = [path for pattern in ('src/**/*.[chS]', 'src/**/*.cpp', 'include/**/*.h')
               for path in ROOT.glob(pattern)]
    for directory in sorted(set(directories.values())):
        for header in sorted((ROOT / 'include' / 'iop' / directory).glob('*.h')):
            relative = f'{directory}/{header.name}'
            if header.stem in exporters and directory in exporters[header.stem]:
                continue
            if relative in INTERFACE_HEADERS:
                continue

            include = f'<iop/{relative}>'
            owners = (ROOT / 'src' / 'iop' / directory, ROOT / 'include' / 'iop' / directory)
            for source in sources:
                if source.is_relative_to(owners[0]) or source.is_relative_to(owners[1]):
                    continue
                if include in source.read_text():
                    errors.append(f'{source.relative_to(ROOT)}: includes {include}, '
                                  f'which is internal to {directory.upper()}')

    return errors


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__.strip().splitlines()[2])

    module_dir = Path(sys.argv[1])
    abi = load_abi()
    modules = abi['modules']
    for module in modules:
        path = module_dir / f'{module.upper()}.irx'
        irx = Irx(path)
        irx.identity()
        check_abi(irx, module)
        check_relocations(irx)

    errors = check_headers(abi)
    if errors:
        sys.exit('Header ownership:\n' + '\n'.join(errors))

    print(f'{module_dir}: {len(modules)} modules match abi.json and their headers')


if __name__ == '__main__':
    main()

# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Check that assembly uses only real machine instructions, in .S files and
in inline asm in C and C++ sources.

Assembler pseudo-instructions hide what is emitted: a macro such as `li` or
`la` can expand to two instructions, and in a branch delay slot only the
first one executes on the taken path. See CODE_STYLE.md.
"""

import pathlib
import re
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]

# GNU as aliases and macros for MIPS. Each one has a real instruction or
# sequence to write instead, such as `or $a0, $v0, $zero` for `move`.
PSEUDO_INSTRUCTIONS = {
    'abs', 'b', 'bal', 'beqz', 'beqzl', 'bge', 'bgeu', 'bgt', 'bgtu', 'ble',
    'bleu', 'blt', 'bltu', 'bnez', 'bnezl', 'dabs', 'dla', 'dli', 'dmul',
    'dneg', 'dnegu', 'drem', 'dremu', 'la', 'li', 'move', 'mul', 'neg',
    'negu', 'nop', 'not', 'rem', 'remu', 'rol', 'ror', 'seq', 'sge', 'sgeu',
    'sgt', 'sgtu', 'sle', 'sleu', 'sne', 'ssnop', 'uld', 'ulh', 'ulhu', 'ulw',
    'usd', 'ush', 'usw',
}

LABEL = re.compile(r'^[\w.$]+:\s*')
INLINE_ASM = re.compile(r'\b(?:__asm__|asm)\s*(?:(?:volatile|__volatile__|goto)\s*)*\(\s*')
STRING_LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"\s*')


def assembly_sources():
    for path in sorted((ROOT / 'src').rglob('*.S')):
        if not path.name.endswith('.ld.S'):
            yield path


def c_sources():
    for directory in ('src', 'include'):
        for pattern in ('*.c', '*.cpp', '*.h', '*.hpp'):
            yield from sorted((ROOT / directory).rglob(pattern))


def inline_templates(path):
    """Yields each asm statement's line and template: the string literals that
    open the statement, joined."""
    text = path.read_text()
    for statement in INLINE_ASM.finditer(text):
        line_start = text.rfind('\n', 0, statement.start()) + 1
        if 'register' in text[line_start:statement.start()]:
            # A register variable: the string names a register.
            continue

        number = text.count('\n', 0, statement.start()) + 1
        position = statement.end()
        template = ''
        while literal := STRING_LITERAL.match(text, position):
            template += literal.group(1)
            position = literal.end()

        yield number, template


def template_lines(template):
    for code in re.split(r'\\n|;', template):
        code = LABEL.sub('', code.replace('\\t', ' ').strip())
        if code:
            yield code


def inline_instructions(path):
    """Yields the line and first word of each instruction in inline asm."""
    for number, template in inline_templates(path):
        for code in template_lines(template):
            if not code.startswith('.'):
                yield number, code.split()[0]


def instructions(path):
    in_comment = False
    for number, line in enumerate(path.read_text().splitlines(), 1):
        code = line
        if in_comment:
            end = code.find('*/')
            if end < 0:
                continue
            code = code[end + 2:]
            in_comment = False
        code = re.sub(r'/\*.*?\*/', '', code)
        start = code.find('/*')
        if start >= 0:
            code = code[:start]
            in_comment = True
        code = re.sub(r'(#|//).*', '', code).strip()
        code = LABEL.sub('', code)
        if code and not code.startswith('.'):
            yield number, code.split()[0]


INCLUDE = re.compile(r'^\s*#\s*include\s*<([^>]+)>', re.MULTILINE)


def assembly_headers():
    """Yields each header that a .S file, linker scripts included, includes."""
    seen = set()
    for path in sorted((ROOT / 'src').rglob('*.S')):
        for name in INCLUDE.findall(path.read_text()):
            header = ROOT / 'include' / name
            if header not in seen:
                seen.add(header)
                yield header


def non_preprocessor_lines(path):
    """Yields each line that is not blank, a comment or a preprocessor line."""
    text = re.sub(r'/\*.*?\*/', '', path.read_text(), flags=re.DOTALL)
    continued = False
    for number, line in enumerate(text.splitlines(), 1):
        code = re.sub(r'//.*', '', line).strip()
        if continued or not code or code.startswith('#'):
            continued = code.endswith('\\')
            continue
        yield number, line


class AssemblyTests(unittest.TestCase):
    def test_no_pseudo_instructions(self):
        found = []
        for path in assembly_sources():
            for number, mnemonic in instructions(path):
                if mnemonic in PSEUDO_INSTRUCTIONS:
                    found.append(f'{path.relative_to(ROOT)}:{number}: {mnemonic}')

        self.assertEqual(found, [], 'pseudo-instructions in assembly:\n' + '\n'.join(found))

    def test_no_pseudo_instructions_inline(self):
        found = []
        for path in c_sources():
            for number, mnemonic in inline_instructions(path):
                if mnemonic in PSEUDO_INSTRUCTIONS:
                    found.append(f'{path.relative_to(ROOT)}:{number}: {mnemonic}')

        self.assertEqual(found, [], 'pseudo-instructions in inline asm:\n' + '\n'.join(found))

    def test_inline_sequences_not_reordered(self):
        # One instruction is emitted as written; a sequence needs the
        # assembler kept from moving or expanding any of it.
        missing = []
        for path in c_sources():
            for number, template in inline_templates(path):
                lines = list(template_lines(template))
                count = sum(1 for line in lines if not line.startswith('.'))
                directives = {'.set push', '.set noreorder', '.set nomacro', '.set pop'}
                if count > 1 and not directives <= set(lines):
                    missing.append(f'{path.relative_to(ROOT)}:{number}')

        self.assertEqual(missing, [], 'inline asm sequences without .set push, noreorder, '
                         'nomacro and pop:\n' + '\n'.join(missing))

    def test_assembly_headers_only_define(self):
        # Assembly includes headers holding only preprocessor definitions;
        # C declarations live in a separate header that includes them.
        found = []
        for header in assembly_headers():
            for number, line in non_preprocessor_lines(header):
                found.append(f'{header.relative_to(ROOT)}:{number}: {line.strip()}')

        for directory in ('src', 'include'):
            for path in sorted((ROOT / directory).rglob('*')):
                if path.is_file() and '__ASSEMBLER__' in path.read_text(errors='ignore'):
                    found.append(f'{path.relative_to(ROOT)}: __ASSEMBLER__')

        self.assertEqual(found, [], 'C code in headers included from assembly:\n' + '\n'.join(found))

    def test_macros_and_reordering_disabled(self):
        missing = []
        for path in assembly_sources():
            text = path.read_text()
            for directive in ('.set noreorder', '.set nomacro'):
                if directive not in text:
                    missing.append(f'{path.relative_to(ROOT)}: {directive}')

        self.assertEqual(missing, [], 'missing directives:\n' + '\n'.join(missing))


if __name__ == '__main__':
    unittest.main()

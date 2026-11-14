# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

import pathlib
import shutil
import subprocess
import tempfile
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]


class VramLayoutTests(unittest.TestCase):
    def test_allocations_are_aligned_and_do_not_overlap(self):
        compiler = shutil.which("g++")
        if compiler is None:
            self.skipTest("host C++ compiler is unavailable")

        source = r'''
#include <ee/osdsys/vram_layout.hpp>

int main()
{
    VramLayout layout;
    const auto frame = layout.Allocate(
        640, 448, GS_PSMCT32, VramLayout::PageAlignment);
    const auto depth = layout.Allocate(
        640, 448, GS_PSMZ32, VramLayout::PageAlignment);
    const auto icon = layout.Allocate(128, 128, GS_PSMCT16);
    const auto indexed = layout.Allocate(17, 17, GS_PSMT4);

    if (!frame.IsValid() || !depth.IsValid()
        || !icon.IsValid() || !indexed.IsValid())
        return 1;
    if (frame.m_address % VramLayout::PageAlignment != 0
        || depth.m_address % VramLayout::PageAlignment != 0
        || icon.m_address % VramLayout::BlockAlignment != 0)
        return 2;
    if (frame.m_size != 640 * 448 * 4
        || depth.m_size != 640 * 448 * 4
        || icon.m_size != 128 * 128 * 2
        || indexed.m_size != 128 * 128 / 2)
        return 3;
    if (frame.m_address + frame.m_size > depth.m_address
        || depth.m_address + depth.m_size > icon.m_address
        || icon.m_address + icon.m_size > indexed.m_address)
        return 4;
    if (layout.Available() + layout.Used() != VramLayout::Capacity)
        return 5;

    const auto impossible = layout.Allocate(2048, 2048, GS_PSMCT32);
    if (impossible.IsValid() || !layout.Exhausted())
        return 6;
    layout.Reset(0x2000);
    const auto scratch = layout.Allocate(128, 128, GS_PSMCT16);
    if (layout.Exhausted() || scratch.m_address != 0x2000)
        return 7;
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            directory = pathlib.Path(directory)
            test_source = directory / "vram_layout_test.cpp"
            executable = directory / "vram_layout_test"
            test_source.write_text(source)
            subprocess.run(
                [
                    compiler,
                    "-std=c++23",
                    str(test_source),
                    str(ROOT / "src/ee/osdsys/vram_layout.cpp"),
                    "-I" + str(ROOT / "include"),
                    "-o",
                    str(executable),
                ],
                check=True,
            )
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()

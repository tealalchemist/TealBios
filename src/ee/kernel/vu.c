// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// Vector unit reset, along with the VIFs that feed them.

#include <common/compiler.h>
#include <ee/kernel/ee.h>

#include <ee/hw/intc.h>
#include <ee/hw/mmio.h>
#include <ee/hw/vif.h>

enum
{
    VU0_MICRO_MEM = 0x11000000,
    VU0_DATA_MEM = 0x11004000,
    VU1_MICRO_MEM = 0x11008000,
    VU1_DATA_MEM = 0x1100c000,
    VU0_CONTROL = 0x1000f510
};

// In vu_init.S.
void kernel_clear_vu0_registers();
void kernel_clear_vu1_registers();

void kernel_reset_vif1()
{
    alignas(16) static const u32 commands[][4] =
    {
        {
            EE_VIF_CODE(EE_VIF_STCYCL, 0, EE_VIF_STCYCL_CL_WL(4, 4)),
            EE_VIF_CODE(EE_VIF_STMOD, 0, 0),
            EE_VIF_CODE(EE_VIF_MSKPATH3, 0, 0),
            EE_VIF_CODE(EE_VIF_MARK, 0, 0),
        },
        {
            EE_VIF_CODE(EE_VIF_BASE, 0, 0),
            EE_VIF_CODE(EE_VIF_OFFSET, 0, 0),
            EE_VIF_CODE(EE_VIF_ITOP, 0, 0),
            EE_VIF_CODE(EE_VIF_NOP, 0, 0),
        },
        {
            EE_VIF_CODE(EE_VIF_STMASK, 0, 0),
            0, // Mask word
            EE_VIF_CODE(EE_VIF_STROW, 0, 0),
            0, // Row words
        },
        {
            0,
            0,
            0,
            EE_VIF_CODE(EE_VIF_STCOL, 0, 0),
        },
        {0, 0, 0, 0}, // Column words
    };

    ee_mmio_write32(EE_VIF1_BASE + EE_VIF_REGISTER_FBRST, EE_VIF_FBRST_RESET);
    ee_mmio_write32(EE_VIF1_BASE + EE_VIF_REGISTER_STAT, 0);
    kernel_write_fifo(EE_VIF1_FIFO, commands, ARRAY_SIZE(commands));
    kernel_reset_interrupts(EE_INTC_VIF1);
}

void kernel_reset_vif0()
{
    // SCPH-39001 sends these VIF0 words at reset.
    alignas(16) static const u32 commands[][4] =
    {
        {
            EE_VIF_CODE(EE_VIF_STCYCL, 0, EE_VIF_STCYCL_CL_WL(4, 4)),
            EE_VIF_CODE(EE_VIF_STMASK, 0, 0),
            0, // Mask word
            EE_VIF_CODE(EE_VIF_STMOD, 0, 0),
        },
        {
            EE_VIF_CODE(EE_VIF_ITOP, 0, 0),
            EE_VIF_CODE(EE_VIF_NOP, 0, 0),
            EE_VIF_CODE(EE_VIF_NOP, 0, 0),
            EE_VIF_CODE(EE_VIF_NOP, 0, 0),
        },
    };

    ee_mmio_write32(EE_VIF0_BASE + EE_VIF_REGISTER_MARK, 0);
    ee_mmio_write32(EE_VIF0_BASE + EE_VIF_REGISTER_ERR, 0);
    ee_mmio_write32(EE_VIF0_BASE + EE_VIF_REGISTER_FBRST, EE_VIF_FBRST_RESET);
    u32 reset;
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "cfc2 %0, $vi28\n\t"
                     "ori %0, %0, 2\n\t"
                     "ctc2 %0, $vi28\n\t"
                     "sync\n\t"
                     "sync.p\n\t"
                     ".set pop"
                     : "=&r"(reset) :: "memory");
    kernel_write_fifo(EE_VIF0_FIFO, commands, ARRAY_SIZE(commands));
    kernel_reset_interrupts(EE_INTC_VIF0);
}

static void clear_vu_memory(uptr address, u32 size)
{
    for (uptr end = address + size; address < end; address += 16)
    {
        __asm__ volatile("sq $zero, 0(%0)" :: "r"(address) : "memory");
    }
}

void kernel_reset_vu0()
{
    ee_mmio_write32(VU0_CONTROL, 0);
    kernel_reset_interrupts(EE_INTC_VU0_WATCHDOG);
    clear_vu_memory(VU0_MICRO_MEM, 4096);
    clear_vu_memory(VU0_DATA_MEM, 4096);
    kernel_clear_vu0_registers();
    kernel_reset_interrupts(EE_INTC_VU0);
}

void kernel_reset_vu1()
{
    kernel_clear_vu1_registers();
    clear_vu_memory(VU1_DATA_MEM, 16384);

    // Initialize each VU1 microinstruction to an ending NOP pair.
    for (uptr address = VU1_MICRO_MEM; address < VU1_MICRO_MEM + 16384; address += 8)
    {
        ee_mmio_write64(address, 0x8000033c080002ffull);
    }

    kernel_reset_interrupts(EE_INTC_VU1);
}

/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

// KERNEL is the EE kernel: syscalls, threads and scheduling, interrupts, alarms
// and SIF DMA. RESET copies it into EE memory. At boot it copies EENULL and
// EELOAD into place and runs EELOAD.

#include <reset/layout.h>
#include <ee/eenull/eenull.h>
#include <ee/hw/cop0_regs.h>
#include <ee/kernel/thread_layout.h>
#include <ee/kernel/sif_dma.h>
#include <ee/kernel/syscall.h>

.set noreorder
.set nomacro
.set noat

// Allow both the 1044-byte MCSERV request and the 1048-byte FILEIO request.
// This is the probe's staging capacity, independent of the RPC ABI.
.equ SIF1_EE_IRQ, 0x02
.equ SIF1_IOP_IRQ, 0x04
.equ SIF1_SOURCE_HEADER, 0x20
.equ SIF1_IOP_END, 0x40
.equ KERNEL_THREAD_COUNT, THREAD_COUNT
.equ KERNEL_THREAD_RECORD_SHIFT, 6

.macro sif_iop_destination
    lw $t2, 4($t4)
    sll $t2, $t2, 8
    srl $t2, $t2, 8
    lw $k0, 12($t4)
    andi $t3, $k0, SIF1_IOP_IRQ
    sll $t3, $t3, 28
    or $t2, $t2, $t3
    andi $t3, $k0, SIF1_IOP_END
    sll $t3, $t3, 25
    or $t2, $t2, $t3
.endm

.macro sif_ee_irq tag
    lw $k0, 12($t4)
    andi $k0, $k0, SIF1_EE_IRQ
    sll $k0, $k0, 30
    or \tag, \tag, $k0
.endm

.section .text.vectors, "ax"
    beq $zero, $zero, .Lexception
    sll $zero, $zero, 0
.org 0x80
    beq $zero, $zero, kernel_stop
    sll $zero, $zero, 0
.org 0x100
    beq $zero, $zero, kernel_stop
    sll $zero, $zero, 0
.org 0x180
    beq $zero, $zero, .Lexception
    sll $zero, $zero, 0
.org 0x200
    beq $zero, $zero, .Lcpu_interrupt
    sll $zero, $zero, 0
.org 0x280
    beq $zero, $zero, .Lexception
    sll $zero, $zero, 0

.section .text, "ax"
.Lcpu_interrupt:
    lui $k0, %hi(kernel_entry_k1)
    sq $k1, %lo(kernel_entry_k1)($k0)
    mfc0 $k0, $13
    mfc0 $k1, $12
    and $k0, $k0, $k1
    srl $k0, $k0, 8
    andi $k0, $k0, 0xff
    beq $k0, $zero, kernel_schedule_interrupt
    sll $zero, $zero, 0
    plzcw $k0, $k0
    addiu $k1, $zero, 30
    subu $k0, $k1, $k0
    sll $k0, $k0, 2
    lui $k1, %hi(kernel_cpu_interrupt_entries)
    daddiu $k1, $k1, %lo(kernel_cpu_interrupt_entries)
    addu $k0, $k0, $k1
    lw $k0, 0($k0)
    beq $k0, $zero, kernel_schedule_interrupt
    sll $zero, $zero, 0
    lui $k1, %hi(kernel_entry_k1)
    jr $k0
    lq $k1, %lo(kernel_entry_k1)($k1)
.Lexception:
    lui $k0, %hi(kernel_entry_k1)
    sq $k1, %lo(kernel_entry_k1)($k0)
    mfc0 $k0, $13
    andi $k0, $k0, 0x7c
    addiu $k1, $zero, 0x20
    bne $k0, $k1, .Lexception_entry
    sll $zero, $zero, 0
    addiu $k0, $zero, -EE_SYSCALL_ALARM_RETURN
    beq $v1, $k0, .Lalarm_return
    sll $zero, $zero, 0
    // Both syscall entry paths use the same installed handler table.
    bgez $v1, .Llookup_syscall
    or $k0, $v1, $zero
    subu $k0, $zero, $v1
.Llookup_syscall:
    sltiu $k1, $k0, 256
    beq $k1, $zero, .Lbuiltin_syscall
    sll $k0, $k0, 2
    lui $k1, %hi(kernel_syscall_table)
    daddiu $k1, $k1, %lo(kernel_syscall_table)
    addu $k0, $k0, $k1
    lw $k0, 0($k0)
    bne $k0, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lbuiltin_syscall:
    addiu $k0, $zero, EE_SYSCALL_RESET_EE
    beq $v1, $k0, .Lreset_ee
    addiu $k0, $zero, EE_SYSCALL_CALLBACK_RETURN
    beq $v1, $k0, .Lcallback_return
    addiu $k0, $zero, -EE_SYSCALL_CALLBACK_RETURN
    beq $v1, $k0, .Lcallback_return
    addiu $k0, $zero, EE_SYSCALL_SET_ALARM
    beq $v1, $k0, .Lset_alarm
    addiu $k0, $zero, -EE_SYSCALL_SET_ALARM
    beq $v1, $k0, .Lset_alarm
    addiu $k0, $zero, EE_SYSCALL_I_SET_ALARM
    beq $v1, $k0, .Lset_alarm
    addiu $k0, $zero, -EE_SYSCALL_I_SET_ALARM
    beq $v1, $k0, .Lset_alarm
    addiu $k0, $zero, EE_SYSCALL_RELEASE_ALARM
    beq $v1, $k0, .Lrelease_alarm
    addiu $k0, $zero, -EE_SYSCALL_RELEASE_ALARM
    beq $v1, $k0, .Lrelease_alarm
    addiu $k0, $zero, EE_SYSCALL_I_RELEASE_ALARM
    beq $v1, $k0, .Lrelease_alarm
    addiu $k0, $zero, -EE_SYSCALL_I_RELEASE_ALARM
    beq $v1, $k0, .Lrelease_alarm
    addiu $k0, $zero, EE_SYSCALL_GET_ALARM_COUNT
    beq $v1, $k0, .Lalarm_count
    addiu $k0, $zero, EE_SYSCALL_GET_THREAD_COUNT
    beq $v1, $k0, .Lthread_count
    addiu $k0, $zero, EE_SYSCALL_GET_SEMAPHORE_COUNT
    beq $v1, $k0, .Lsemaphore_count
    addiu $k0, $zero, EE_SYSCALL_GET_INTERRUPT_HANDLER_COUNT
    beq $v1, $k0, .Linterrupt_handler_count
    addiu $k0, $zero, EE_SYSCALL_SET_TLB_ENTRY
    beq $v1, $k0, .Lset_tlb_entry
    addiu $k0, $zero, EE_SYSCALL_RESET_TLB
    beq $v1, $k0, .Lreset_tlb
    addiu $k0, $zero, EE_SYSCALL_ADD_SBUS_HANDLER
    beq $v1, $k0, .Lsif_interrupt_add
    addiu $k0, $zero, EE_SYSCALL_REMOVE_SBUS_HANDLER
    beq $v1, $k0, .Lsif_interrupt_remove
    addiu $k0, $zero, EE_SYSCALL_INTERRUPT_IOP
    beq $v1, $k0, .Lsif_interrupt_send
    addiu $k0, $zero, EE_SYSCALL_SET_TLB_REFILL_HANDLER
    beq $v1, $k0, .Lset_tlb_exception
    addiu $k0, $zero, EE_SYSCALL_SET_COMMON_HANDLER
    beq $v1, $k0, .Lset_general_exception
    addiu $k0, $zero, EE_SYSCALL_SET_INTERRUPT_HANDLER
    beq $v1, $k0, .Lset_cpu_interrupt
    sll $zero, $zero, 0
    addiu $k0, $zero, EE_SYSCALL_CREATE_THREAD
    beq $v1, $k0, .Lcreate_thread
    addiu $k0, $zero, EE_SYSCALL_DELETE_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_TERMINATE_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_TERMINATE_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_TERMINATE_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_DISABLE_DISPATCH_THREAD
    beq $v1, $k0, .Lget_thread_id
    addiu $k0, $zero, EE_SYSCALL_ENABLE_DISPATCH_THREAD
    beq $v1, $k0, .Lget_thread_id
    addiu $k0, $zero, EE_SYSCALL_START_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_EXIT_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_EXIT_DELETE_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_CHANGE_THREAD_PRIORITY
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_CHANGE_THREAD_PRIORITY
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_CHANGE_THREAD_PRIORITY
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_ROTATE_THREAD_READY_QUEUE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_ROTATE_THREAD_READY_QUEUE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_ROTATE_THREAD_READY_QUEUE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_RELEASE_WAIT_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_RELEASE_WAIT_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_RELEASE_WAIT_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_SIGNAL_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_SIGNAL_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_WAIT_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_REFER_THREAD_STATUS
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_REFER_THREAD_STATUS
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_REFER_THREAD_STATUS
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_POLL_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_SET_OSD_CONFIG
    beq $v1, $k0, .Lset_osd_config
    addiu $k0, $zero, EE_SYSCALL_GET_OSD_CONFIG
    beq $v1, $k0, .Lget_osd_config
    addiu $k0, $zero, EE_SYSCALL_GET_OSD_DEVICE_STATUS
    beq $v1, $k0, .Lget_osd_device_status
    addiu $k0, $zero, EE_SYSCALL_GET_CRT_OFFSETS
    beq $v1, $k0, .Lget_crt_offsets
    addiu $k0, $zero, EE_SYSCALL_GET_OSD_CAPABILITIES
    beq $v1, $k0, .Lget_osd_capabilities
    addiu $k0, $zero, EE_SYSCALL_SET_OSD_OUTPUT
    beq $v1, $k0, .Lset_osd_output
    addiu $k0, $zero, EE_SYSCALL_SET_OSD_DEVICE_MODE
    beq $v1, $k0, .Lset_osd_device_mode
    addiu $k0, $zero, EE_SYSCALL_GET_CRT_MODE_OFFSETS
    beq $v1, $k0, .Lget_crt_mode_offsets
    addiu $k0, $zero, EE_SYSCALL_SET_OSD_CONFIG2
    beq $v1, $k0, .Losd_config2
    addiu $k0, $zero, EE_SYSCALL_GET_OSD_CONFIG2
    beq $v1, $k0, .Losd_config2
    addiu $k0, $zero, EE_SYSCALL_GET_THREAD_ID
    beq $v1, $k0, .Lget_thread_id
    addiu $k0, $zero, -EE_SYSCALL_GET_THREAD_ID
    beq $v1, $k0, .Lget_thread_id
    addiu $k0, $zero, EE_SYSCALL_SLEEP_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_WAKEUP_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_WAKEUP_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_WAKEUP_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_CANCEL_WAKEUP_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_CANCEL_WAKEUP_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_CANCEL_WAKEUP_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_SUSPEND_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_SUSPEND_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_SUSPEND_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_RESUME_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_RESUME_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_RESUME_THREAD
    beq $v1, $k0, kernel_schedule_syscall
    sll $zero, $zero, 0
    addiu $k0, $zero, EE_SYSCALL_CREATE_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_DELETE_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_SIGNAL_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_POLL_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_POLL_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_REFER_SEMAPHORE_STATUS
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_REFER_SEMAPHORE_STATUS
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_REFER_SEMAPHORE_STATUS
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, -EE_SYSCALL_I_DELETE_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_I_DELETE_SEMAPHORE
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_SET_SYSCALL
    beq $v1, $k0, .Lset_syscall
    sll $zero, $zero, 0
    addiu $k0, $zero, EE_SYSCALL_SET_GS_CRT
    beq $v1, $k0, kernel_schedule_syscall
    addiu $k0, $zero, EE_SYSCALL_LOAD_EXEC
    beq $v1, $k0, .Lload_exec
    sll $zero, $zero, 0
    addiu $k0, $zero, EE_SYSCALL_EXIT
    beq $v1, $k0, .Lboot_browser
    addiu $k0, $zero, EE_SYSCALL_LOAD_OSDSYS
    beq $v1, $k0, .Lload_osdsys
    sll $zero, $zero, 0
    addiu $k0, $zero, EE_SYSCALL_EXEC
    beq $v1, $k0, .Lexec
    addiu $k0, $zero, EE_SYSCALL_ADD_INTC_HANDLER
    beq $v1, $k0, .Lintc_add
    addiu $k0, $zero, EE_SYSCALL_REMOVE_INTC_HANDLER
    beq $v1, $k0, .Lintc_remove
    addiu $k0, $zero, EE_SYSCALL_ENABLE_INTC_HANDLER
    beq $v1, $k0, .Linterrupt_enable_handler
    addiu $k0, $zero, -EE_SYSCALL_ENABLE_INTC_HANDLER
    beq $v1, $k0, .Linterrupt_enable_handler
    addiu $k0, $zero, EE_SYSCALL_DISABLE_INTC_HANDLER
    beq $v1, $k0, .Linterrupt_disable_handler
    addiu $k0, $zero, -EE_SYSCALL_DISABLE_INTC_HANDLER
    beq $v1, $k0, .Linterrupt_disable_handler
    addiu $k0, $zero, EE_SYSCALL_ENABLE_INTC
    beq $v1, $k0, .Lintc_mask
    addiu $k0, $zero, EE_SYSCALL_DISABLE_INTC
    beq $v1, $k0, .Lintc_mask
    addiu $k0, $zero, EE_SYSCALL_GS_GET_IMR
    beq $v1, $k0, .Lgs_get_imr
    addiu $k0, $zero, -EE_SYSCALL_GS_GET_IMR
    beq $v1, $k0, .Lgs_get_imr
    addiu $k0, $zero, EE_SYSCALL_GS_PUT_IMR
    beq $v1, $k0, .Lgs_put_imr
    addiu $k0, $zero, -EE_SYSCALL_GS_PUT_IMR
    beq $v1, $k0, .Lgs_put_imr
    addiu $k0, $zero, EE_SYSCALL_SET_INTC_15
    beq $v1, $k0, .Lset_intc_15
    addiu $k0, $zero, EE_SYSCALL_SET_VSYNC_FLAG
    beq $v1, $k0, .Lset_vsync_flag
    sll $zero, $zero, 0
    addiu $k0, $zero, EE_SYSCALL_ENABLE_DMAC_HANDLER
    beq $v1, $k0, .Linterrupt_enable_handler
    addiu $k0, $zero, -EE_SYSCALL_ENABLE_DMAC_HANDLER
    beq $v1, $k0, .Linterrupt_enable_handler
    addiu $k0, $zero, EE_SYSCALL_DISABLE_DMAC_HANDLER
    beq $v1, $k0, .Linterrupt_disable_handler
    addiu $k0, $zero, -EE_SYSCALL_DISABLE_DMAC_HANDLER
    beq $v1, $k0, .Linterrupt_disable_handler
    addiu $k0, $zero, EE_SYSCALL_ADD_DMAC_HANDLER
    beq $v1, $k0, .Ldmac_add
    addiu $k0, $zero, EE_SYSCALL_REMOVE_DMAC_HANDLER
    beq $v1, $k0, .Ldmac_remove
    addiu $k0, $zero, EE_SYSCALL_ENABLE_DMAC
    beq $v1, $k0, .Ldmac_mask
    addiu $k0, $zero, EE_SYSCALL_DISABLE_DMAC
    beq $v1, $k0, .Ldmac_mask
    addiu $k0, $zero, -EE_SYSCALL_I_ENABLE_INTC
    beq $v1, $k0, .Lintc_mask
    addiu $k0, $zero, EE_SYSCALL_I_ENABLE_INTC
    beq $v1, $k0, .Lintc_mask
    addiu $k0, $zero, -EE_SYSCALL_I_DISABLE_INTC
    beq $v1, $k0, .Lintc_mask
    addiu $k0, $zero, EE_SYSCALL_I_DISABLE_INTC
    beq $v1, $k0, .Lintc_mask
    addiu $k0, $zero, -EE_SYSCALL_I_ENABLE_DMAC
    beq $v1, $k0, .Ldmac_mask
    addiu $k0, $zero, EE_SYSCALL_I_ENABLE_DMAC
    beq $v1, $k0, .Ldmac_mask
    addiu $k0, $zero, -EE_SYSCALL_I_DISABLE_DMAC
    beq $v1, $k0, .Ldmac_mask
    addiu $k0, $zero, EE_SYSCALL_I_DISABLE_DMAC
    beq $v1, $k0, .Ldmac_mask
    addiu $k0, $zero, EE_SYSCALL_READ_COP0
    beq $v1, $k0, .Lread_cp0
    addiu $k0, $zero, EE_SYSCALL_SET_SEGMENT_CACHE_MODE
    beq $v1, $k0, .Lset_segment_cache_mode
    addiu $k0, $zero, EE_SYSCALL_ENABLE_CACHE
    beq $v1, $k0, .Lset_cache_enable
    addiu $k0, $zero, EE_SYSCALL_DISABLE_CACHE
    beq $v1, $k0, .Lset_cache_enable
    addiu $k0, $zero, EE_SYSCALL_I_READ_COP0
    beq $v1, $k0, .Lread_cp0
    addiu $k0, $zero, -EE_SYSCALL_I_READ_COP0
    beq $v1, $k0, .Lread_cp0
    addiu $k0, $zero, EE_SYSCALL_FLUSH_CACHE
    beq $v1, $k0, .Lflush_cache
    addiu $k0, $zero, EE_SYSCALL_I_FLUSH_CACHE
    beq $v1, $k0, .Lflush_cache
    addiu $k0, $zero, -EE_SYSCALL_I_FLUSH_CACHE
    beq $v1, $k0, .Lflush_cache
    addiu $k0, $zero, EE_SYSCALL_SYNC_DATA_CACHE
    beq $v1, $k0, .Lsync_data_cache
    addiu $k0, $zero, EE_SYSCALL_I_SYNC_DATA_CACHE
    beq $v1, $k0, .Lsync_data_cache
    addiu $k0, $zero, EE_SYSCALL_CONTROL_CACHE
    beq $v1, $k0, .Lcontrol_cache
    addiu $k0, $zero, EE_SYSCALL_I_CONTROL_CACHE
    beq $v1, $k0, .Lcontrol_cache
    addiu $k0, $zero, -EE_SYSCALL_I_CONTROL_CACHE
    beq $v1, $k0, .Lcontrol_cache
    addiu $k0, $zero, EE_SYSCALL_SIF_STOP_RECEIVE
    beq $v1, $k0, .Lsif_stop_receive
    addiu $k0, $zero, EE_SYSCALL_SET_TIMER_HANDLER
    beq $v1, $k0, .Lset_timer_handler
    addiu $k0, $zero, EE_SYSCALL_SET_CPU_TIMER
    beq $v1, $k0, .Lset_cpu_timer
    sll $zero, $zero, 0
    addiu $k0, $zero, EE_SYSCALL_PRINT
    beq $v1, $k0, .Lconsole_print
    addiu $k0, $zero, EE_SYSCALL_SIF_DMA_STATUS
    beq $v1, $k0, .Lsif_dma_status
    // Jonny Moseley Mad Trix used -118 during its intro-to-menu transition.
    // The SCPH-39001 dispatcher resolves both signs to SIF DMA status.
    addiu $k0, $zero, -EE_SYSCALL_SIF_DMA_STATUS
    beq $v1, $k0, .Lsif_dma_status
    addiu $k0, $zero, EE_SYSCALL_SIF_SET_DMA
    beq $v1, $k0, .Lsif_dma_submit
    addiu $k0, $zero, -EE_SYSCALL_SIF_SET_DMA
    beq $v1, $k0, .Lsif_dma_submit
    sll $zero, $zero, 0
    addiu $k0, $zero, EE_SYSCALL_SIF_SET_RECEIVE_CHAIN
    beq $v1, $k0, .Lsif_receive
    addiu $k0, $zero, -EE_SYSCALL_SIF_SET_RECEIVE_CHAIN
    beq $v1, $k0, .Lsif_receive
    sll $zero, $zero, 0
    addiu $k0, $zero, EE_SYSCALL_SETUP_THREAD
    beq $v1, $k0, .Lsetup_thread
    addiu $k0, $zero, EE_SYSCALL_SETUP_HEAP
    beq $v1, $k0, .Lsetup_heap
    addiu $k0, $zero, EE_SYSCALL_END_OF_HEAP
    beq $v1, $k0, .Lend_of_heap
    or $v0, $zero, $zero
    addiu $k0, $zero, EE_SYSCALL_SIF_SET_REGISTER
    beq $v1, $k0, .Lsif_set
    addiu $k0, $zero, EE_SYSCALL_SIF_GET_REGISTER
    beq $v1, $k0, .Lsif_get
    addiu $k0, $zero, EE_SYSCALL_DECI2_CALL
    beq $v1, $k0, .Ldeci2_call
    addiu $k0, $zero, EE_SYSCALL_SET_BOOT_FLAG
    beq $v1, $k0, .Lset_boot_flag
    addiu $k0, $zero, EE_SYSCALL_GET_BOOT_FLAGS
    beq $v1, $k0, .Lget_boot_flags
    addiu $k0, $zero, EE_SYSCALL_GET_MEMORY_SIZE
    beq $v1, $k0, .Lget_memory_size
    sll $zero, $zero, 0
    beq $zero, $zero, kernel_stop
    sll $zero, $zero, 0
.Lexception_entry:
    lui $k1, %hi(kernel_exception_entries)
    daddiu $k1, $k1, %lo(kernel_exception_entries)
    addu $k0, $k0, $k1
    lw $k0, 0($k0)
    beq $k0, $zero, kernel_stop
    sll $zero, $zero, 0
    jr $k0
    sll $zero, $zero, 0
.Lset_tlb_entry:
    srl $k0, $a1, 24
    addiu $k1, $zero, 4
    bne $k0, $k1, .Lsema_error
    sll $zero, $zero, 0
    // SCPH-39001 uses Random as the selected index and returns it in v0.
    // Callers pass PageMask, EntryHi, EntryLo0 and EntryLo1 in a0–a3.
    // Commit that CP0 state with TLBWI and pipeline synchronization.
    mfc0 $v0, $1
    mtc0 $v0, $0
    mtc0 $a0, $5
    mtc0 $a1, $10
    mtc0 $a2, $2
    mtc0 $a3, $3
    sync.p
    tlbwi
    sync.p
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.Lreset_tlb:
    lui $k0, %hi(kernel_reset_tlb)
    daddiu $k0, $k0, %lo(kernel_reset_tlb)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lset_tlb_exception:
    addiu $k0, $a0, -1
    sltiu $k0, $k0, 3
    beq $zero, $zero, .Lset_exception_entry
    sll $zero, $zero, 0
.Lset_general_exception:
    addiu $k0, $a0, -4
    sltiu $k0, $k0, 10
.Lset_exception_entry:
    beq $k0, $zero, .Lreturn
    or $v0, $zero, $zero
    lui $k1, %hi(kernel_exception_entries)
    daddiu $k1, $k1, %lo(kernel_exception_entries)
    sll $k0, $a0, 2
    addu $k0, $k0, $k1
    sw $a1, 0($k0)
    beq $zero, $zero, .Lreturn
    or $v0, $a1, $zero
.Lset_cpu_interrupt:
    sltiu $k0, $a0, 8
    beq $k0, $zero, .Lreturn
    movz $v0, $zero, $k0
    lui $k1, %hi(kernel_cpu_interrupt_entries)
    daddiu $k1, $k1, %lo(kernel_cpu_interrupt_entries)
    sll $k0, $a0, 2
    addu $k0, $k0, $k1
    beq $zero, $zero, .Lreturn
    sw $a1, 0($k0)
.Lset_alarm:
    lui $k0, %hi(kernel_alarm_set)
    daddiu $k0, $k0, %lo(kernel_alarm_set)
    beq $zero, $zero, .Linstalled_syscall
    or $a3, $gp, $zero
.Lrelease_alarm:
    lui $k0, %hi(kernel_alarm_release)
    daddiu $k0, $k0, %lo(kernel_alarm_release)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lalarm_count:
    lui $k0, %hi(kernel_alarm_count)
    daddiu $k0, $k0, %lo(kernel_alarm_count)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lthread_count:
    lui $k0, %hi(kernel_thread_count)
    daddiu $k0, $k0, %lo(kernel_thread_count)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lsemaphore_count:
    lui $k0, %hi(kernel_semaphore_count)
    daddiu $k0, $k0, %lo(kernel_semaphore_count)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Linterrupt_handler_count:
    lui $k0, %hi(kernel_interrupt_handler_count)
    daddiu $k0, $k0, %lo(kernel_interrupt_handler_count)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lget_memory_size:
    beq $zero, $zero, .Lreturn
    lui $v0, 0x0200
.Lset_boot_flag:
    lui $k0, %hi(kernel_boot_flags)
    daddiu $k0, $k0, %lo(kernel_boot_flags)
    lw $k1, 0($k0)
    ori $k1, $k1, 0x8000
    beq $zero, $zero, .Lreturn
    sw $k1, 0($k0)
.Lget_boot_flags:
    lui $k0, %hi(kernel_boot_flags)
    daddiu $k0, $k0, %lo(kernel_boot_flags)
    beq $zero, $zero, .Lreturn
    lwu $v0, 0($k0)
.Linstalled_syscall:
    addiu $sp, $sp, -48
    sq $ra, 32($sp)
    jalr $k0
    sll $zero, $zero, 0
    lq $ra, 32($sp)
    beq $zero, $zero, .Lreturn
    addiu $sp, $sp, 48
.Lcallback_return:
    lui $k0, %hi(kernel_callback_frame)
    daddiu $k0, $k0, %lo(kernel_callback_frame)
    lw $k0, 0($k0)
    beq $k0, $zero, .Lsema_error
    sll $zero, $zero, 0
    beq $zero, $zero, kernel_resume_callback
    or $sp, $k0, $zero
.Lalarm_return:
    // The alarm epilogue restores the interrupt stack and return address.
    lui $k0, %hi(kernel_syscall_table)
    daddiu $k0, $k0, %lo(kernel_syscall_table)
    lw $k0, 8 * 4($k0)
    beq $k0, $zero, kernel_stop
    sll $zero, $zero, 0
    jr $k0
    sll $zero, $zero, 0
.Lset_syscall:
    sltiu $k0, $a0, 256
    beq $k0, $zero, .Lset_interrupt_entry
    sll $k0, $a0, 2
    lui $k1, %hi(kernel_syscall_table)
    daddiu $k1, $k1, %lo(kernel_syscall_table)
    addu $k0, $k0, $k1
    sw $a1, 0($k0)
    beq $zero, $zero, .Lreturn
    or $v0, $zero, $zero
.Lset_interrupt_entry:
    // The stock SetSyscall table also exposes the interrupt dispatch entries.
    addiu $k0, $zero, 0x159
    beq $a0, $k0, .Lset_callback_trampoline
    sll $zero, $zero, 0
    addiu $k0, $a0, -0x110
    sltiu $k1, $k0, 8
    bne $k1, $zero, .Lset_cpu_interrupt_override
    sll $k0, $k0, 2
    addiu $k0, $a0, -0x120
    sltiu $k1, $k0, 16
    beq $k1, $zero, .Lset_dmac_entry
    sll $k0, $k0, 2
    lui $k1, %hi(kernel_intc_entries)
    daddiu $k1, $k1, %lo(kernel_intc_entries)
    addu $k0, $k0, $k1
    sw $a1, 0($k0)
    addiu $k0, $zero, 0x12c
    bne $a0, $k0, .Lreturn
    or $v0, $zero, $zero
    beq $a1, $zero, .Lreturn
    sll $zero, $zero, 0
    // Timer 3 is the free-running alarm clock used by the installed handler.
    lui $k0, 0xb000
    ori $k0, $k0, 0x1800
    addiu $k1, $zero, 0x0c83
    sw $k1, 0x10($k0)
    sw $zero, 0($k0)
    ori $k1, $zero, 0xffff
    sw $k1, 0x20($k0)
    lui $k0, 0xb000
    ori $k0, $k0, 0xf010
    lw $k1, 0($k0)
    andi $k1, $k1, 0x1000
    bne $k1, $zero, .Lintc_entry_enable
    addiu $k1, $zero, 0x1000
    sw $k1, 0($k0)
.Lintc_entry_enable:
    mfc0 $k0, $12
    ori $k0, $k0, EE_COP0_STATUS_INTC_ENABLE
    mtc0 $k0, $12
    sync.p
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.Lset_dmac_entry:
    addiu $k0, $a0, -0x130
    sltiu $k1, $k0, 16
    beq $k1, $zero, .Lsema_error
    sll $k0, $k0, 2
    lui $k1, %hi(kernel_dmac_entries)
    daddiu $k1, $k1, %lo(kernel_dmac_entries)
    addu $k0, $k0, $k1
    sw $a1, 0($k0)
    beq $zero, $zero, .Lreturn
    or $v0, $zero, $zero
.Lset_cpu_interrupt_override:
    lui $k1, %hi(kernel_cpu_interrupt_entries)
    daddiu $k1, $k1, %lo(kernel_cpu_interrupt_entries)
    addu $k0, $k0, $k1
    sw $a1, 0($k0)
    beq $zero, $zero, .Lreturn
    or $v0, $zero, $zero
.Lset_callback_trampoline:
    lui $k0, %hi(kernel_callback_trampoline)
    daddiu $k0, $k0, %lo(kernel_callback_trampoline)
    beq $zero, $zero, .Lreturn
    sw $a1, 0($k0)
.Lset_intc_15:
    lui $k0, %hi(kernel_intc_entries)
    daddiu $k0, $k0, %lo(kernel_intc_entries)
    beq $zero, $zero, .Lreturn
    sw $a0, 15 * 4($k0)
.Lget_thread_id:
    lui $k0, %hi(kernel_running_thread)
    daddiu $k0, $k0, %lo(kernel_running_thread)
    beq $zero, $zero, .Lreturn
    lw $v0, 0($k0)
.Lget_osd_device_status:
    // The OSD device is absent in the emulator configuration.
    beq $zero, $zero, .Lreturn
    or $v0, $zero, $zero
.Lget_crt_offsets:
    lui $k0, %hi(kernel_get_crt_offsets)
    daddiu $k0, $k0, %lo(kernel_get_crt_offsets)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lget_osd_capabilities:
    lui $k0, %hi(kernel_get_osd_capabilities)
    daddiu $k0, $k0, %lo(kernel_get_osd_capabilities)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lreset_ee:
    lui $k0, %hi(kernel_reset_ee)
    daddiu $k0, $k0, %lo(kernel_reset_ee)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lset_osd_output:
    lui $k0, %hi(kernel_set_osd_output)
    daddiu $k0, $k0, %lo(kernel_set_osd_output)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lset_osd_device_mode:
    lui $k0, %hi(kernel_set_osd_device_mode)
    daddiu $k0, $k0, %lo(kernel_set_osd_device_mode)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lget_crt_mode_offsets:
    lui $k0, %hi(kernel_get_crt_mode_offsets)
    daddiu $k0, $k0, %lo(kernel_get_crt_mode_offsets)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lset_osd_config:
    lui $k0, %hi(kernel_osd_config)
    daddiu $k0, $k0, %lo(kernel_osd_config)
    lw $k1, 0($a0)
    beq $zero, $zero, .Lreturn
    sw $k1, 0($k0)
.Lget_osd_config:
    lui $k0, %hi(kernel_osd_config)
    daddiu $k0, $k0, %lo(kernel_osd_config)
    lw $k1, 0($k0)
    beq $zero, $zero, .Lreturn
    sw $k1, 0($a0)
.Losd_config2:
    // Arguments are buffer, byte count, and byte offset.
    sltiu $k0, $a2, 128
    beq $k0, $zero, .Losd_config2_done
    addiu $k1, $zero, 128
    subu $k1, $k1, $a2
    sltu $k0, $k1, $a1
    movn $a1, $k1, $k0
    beq $a1, $zero, .Losd_config2_done
    sll $zero, $zero, 0
    lui $k0, %hi(kernel_osd_config2)
    daddiu $k0, $k0, %lo(kernel_osd_config2)
    addu $k0, $k0, $a2
    xori $k1, $v1, EE_SYSCALL_SET_OSD_CONFIG2
    bne $k1, $zero, .Losd_config2_read
    sll $zero, $zero, 0
.Losd_config2_write:
    lbu $k1, 0($a0)
    sb $k1, 0($k0)
    addiu $a0, $a0, 1
    addiu $a1, $a1, -1
    bne $a1, $zero, .Losd_config2_write
    addiu $k0, $k0, 1
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.Losd_config2_read:
    lbu $k1, 0($k0)
    sb $k1, 0($a0)
    addiu $a0, $a0, 1
    addiu $a1, $a1, -1
    bne $a1, $zero, .Losd_config2_read
    addiu $k0, $k0, 1
.Losd_config2_done:
    // There is no physical OSD configuration device in this build.
    xori $k1, $v1, EE_SYSCALL_GET_OSD_CONFIG2
    movz $v0, $zero, $k1
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.Lcreate_thread:
    lui $k0, %hi(kernel_create_thread)
    daddiu $k0, $k0, %lo(kernel_create_thread)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lsema_error:
    beq $zero, $zero, .Lreturn
    addiu $v0, $zero, -1
.Lgs_get_imr:
    lui $k0, %hi(kernel_gs_imr)
    daddiu $k0, $k0, %lo(kernel_gs_imr)
    beq $zero, $zero, .Lreturn
    ld $v0, 0($k0)
.Lgs_put_imr:
    lui $k0, 0xb200
    ori $k0, $k0, 0x1010
    sd $a0, 0($k0)
    lui $k0, %hi(kernel_gs_imr)
    daddiu $k0, $k0, %lo(kernel_gs_imr)
    sd $a0, 0($k0)
    beq $zero, $zero, .Lreturn
    or $v0, $a0, $zero
.Lset_vsync_flag:
    lui $k0, %hi(kernel_vsync_flag)
    daddiu $k0, $k0, %lo(kernel_vsync_flag)
    sw $a0, 0($k0)
    sw $a1, 4($k0)
    beq $a0, $zero, .Lreturn
    or $v0, $zero, $zero
    lui $k0, 0xb000
    ori $k0, $k0, 0xf010
    lw $k1, 0($k0)
    andi $k1, $k1, 4
    bne $k1, $zero, .Lvsync_cpu_mask
    addiu $k1, $zero, 4
    sw $k1, 0($k0)
.Lvsync_cpu_mask:
    mfc0 $k0, $12
    ori $k0, $k0, EE_COP0_STATUS_INTC_ENABLE
    mtc0 $k0, $12
    sync.p
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.Lintc_add:
    lui $k0, %hi(kernel_intc_add)
    daddiu $k0, $k0, %lo(kernel_intc_add)
    beq $zero, $zero, .Linstalled_syscall
    or $t0, $gp, $zero
.Lintc_remove:
    lui $k0, %hi(kernel_intc_remove)
    daddiu $k0, $k0, %lo(kernel_intc_remove)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Linterrupt_enable_handler:
    beq $zero, $zero, .Linterrupt_set_handler
    addiu $a1, $zero, 1
.Linterrupt_disable_handler:
    or $a1, $zero, $zero
.Linterrupt_set_handler:
    lui $k0, %hi(kernel_interrupt_set_enabled)
    daddiu $k0, $k0, %lo(kernel_interrupt_set_enabled)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lintc_mask:
    sltiu $k0, $a0, 15
    beq $k0, $zero, .Lsema_error
    addiu $k1, $zero, 1
    sllv $k1, $k1, $a0
    lui $k0, 0xb000
    ori $k0, $k0, 0xf010
    lw $v0, 0($k0)
    and $v0, $v0, $k1
    xori $k0, $v1, EE_SYSCALL_ENABLE_INTC
    beq $k0, $zero, .Lintc_enable
    sll $zero, $zero, 0
    addiu $k0, $v1, EE_SYSCALL_I_ENABLE_INTC
    beq $k0, $zero, .Lintc_enable_mask
    sll $zero, $zero, 0
    xori $k0, $v1, EE_SYSCALL_I_ENABLE_INTC
    beq $k0, $zero, .Lintc_enable_mask
    sll $zero, $zero, 0
    beq $v0, $zero, .Lreturn
    sll $zero, $zero, 0
    beq $zero, $zero, .Lintc_toggle
    sll $zero, $zero, 0
.Lintc_enable:
    mfc0 $k0, $12
    ori $k0, $k0, EE_COP0_STATUS_INTC_ENABLE
    mtc0 $k0, $12
    sync.p
.Lintc_enable_mask:
    bne $v0, $zero, .Lreturn
    or $v0, $zero, $zero
.Lintc_toggle:
    lui $k0, 0xb000
    ori $k0, $k0, 0xf010
    sw $k1, 0($k0)
    beq $zero, $zero, .Lreturn
    addiu $v0, $zero, 1
.Lsetup_thread:
    lui $k0, %hi(kernel_setup_thread)
    daddiu $k0, $k0, %lo(kernel_setup_thread)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lsetup_heap:
    lui $k0, %hi(kernel_setup_heap)
    daddiu $k0, $k0, %lo(kernel_setup_heap)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lend_of_heap:
    lui $k0, %hi(kernel_end_of_heap)
    daddiu $k0, $k0, %lo(kernel_end_of_heap)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0

.Lboot_browser:
    addiu $a0, $zero, 1
    lui $a1, %hi(kernel_boot_browser_args)
    daddiu $a1, $a1, %lo(kernel_boot_browser_args)
.Lload_osdsys:
    or $a2, $a1, $zero
    or $a1, $a0, $zero
    lui $a0, %hi(kernel_osdsys_path)
    daddiu $a0, $a0, %lo(kernel_osdsys_path)
.Lload_exec:
    // EELOAD receives its own name, the executable path, then caller argv.
    sltiu $k0, $a1, 15
    beq $k0, $zero, .Lload_exec_error
    sll $zero, $zero, 0
    beq $a0, $zero, .Lload_exec_error
    sll $zero, $zero, 0
    or $k0, $sp, $zero
    addiu $sp, $sp, -96
    addiu $k1, $zero, -16
    and $sp, $sp, $k1
    sd $k0, 80($sp)
    sq $t0, 0($sp)
    sq $t1, 16($sp)
    sq $t2, 32($sp)
    sq $t3, 48($sp)
    lui $t1, %hi(kernel_exec_args)
    daddiu $t1, $t1, %lo(kernel_exec_args)
    addiu $t2, $a1, 2
    sw $t2, 0($t1)
    lui $k0, %hi(kernel_eeload_name)
    daddiu $k0, $k0, %lo(kernel_eeload_name)
    sw $k0, 4($t1)
    addiu $t1, $t1, 8
    addiu $t2, $a1, 1
    or $t3, $a2, $zero
    or $k0, $a0, $zero
    lui $v0, %hi(kernel_load_exec_strings)
    daddiu $v0, $v0, %lo(kernel_load_exec_strings)
    addiu $t0, $zero, 1024
.Lload_exec_argument:
    sw $v0, 0($t1)
.Lload_exec_copy:
    beq $t0, $zero, .Lload_exec_restore_error
    sll $zero, $zero, 0
    lbu $k1, 0($k0)
    sb $k1, 0($v0)
    addiu $k0, $k0, 1
    addiu $v0, $v0, 1
    bne $k1, $zero, .Lload_exec_copy
    addiu $t0, $t0, -1
    addiu $t2, $t2, -1
    beq $t2, $zero, .Lload_exec_ready
    addiu $t1, $t1, 4
    beq $t3, $zero, .Lload_exec_restore_error
    sll $zero, $zero, 0
    lw $k0, 0($t3)
    beq $k0, $zero, .Lload_exec_restore_error
    addiu $t3, $t3, 4
    beq $zero, $zero, .Lload_exec_argument
    sll $zero, $zero, 0
.Lload_exec_ready:
    sw $zero, 0($t1)
    // Acknowledge OSDSYS's pending SIF0 transfer before entering EELOAD.
    lui $k0, 0xb000
    ori $k0, $k0, 0xe010
    lw $k1, 0($k0)
    lui $t0, 0x20
    and $k1, $k1, $t0
    ori $k1, $k1, 0x20
    sw $k1, 0($k0)
    sd $ra, 64($sp)
    lui $a0, 0x8
    ori $a0, $a0, 0x2000
    jal .Lexec_cleanup
    or $a1, $zero, $zero
    ld $ra, 64($sp)
    lq $t0, 0($sp)
    lq $t1, 16($sp)
    lq $t2, 32($sp)
    lq $t3, 48($sp)
    ld $sp, 80($sp)
    // Jonny Moseley Mad Trix reads a DLL table header outside its ELF
    // segments. DobieStation showed stale data there on TealBios and a zero
    // record count on SCPH-39001, which clears user RAM from 0x00082000.
    // The old user stack is no longer needed. Clear user RAM before
    // reloading EELOAD, including the gaps between the next ELF's segments.
    jal kernel_writeback_data_cache
    sll $zero, $zero, 0
    jal kernel_invalidate_data_cache
    sll $zero, $zero, 0
    lui $t0, 0xa008
    ori $t0, $t0, 0x2000
    lui $t1, 0xa200
.Lclear_load_exec_memory:
    sq $zero, 0($t0)
    addiu $t0, $t0, 16
    bne $t0, $t1, .Lclear_load_exec_memory
    sll $zero, $zero, 0
    sync
    jal .Lcopy_eeload
    sll $zero, $zero, 0
    lui $a0, 0x8
    ori $a0, $a0, 0x2000
    beq $zero, $zero, .Lexec_enter
    sll $zero, $zero, 0
.Lload_exec_restore_error:
    lui $k0, %hi(kernel_exec_args)
    daddiu $k0, $k0, %lo(kernel_exec_args)
    sw $zero, 0($k0)
    sw $zero, 4($k0)
    lq $t0, 0($sp)
    lq $t1, 16($sp)
    lq $t2, 32($sp)
    lq $t3, 48($sp)
    ld $sp, 80($sp)
.Lload_exec_error:
    beq $zero, $zero, .Lreturn
    addiu $v1, $zero, -1

.Lexec:
    // The caller's stack can be eight-byte aligned. Align the quadword
    // saves so nested calls cannot overwrite them below the frame.
    or $k0, $sp, $zero
    addiu $sp, $sp, -96
    addiu $k1, $zero, -16
    and $sp, $sp, $k1
    sd $k0, 80($sp)
    sq $a0, 0($sp)
    sq $a1, 16($sp)
    sq $ra, 32($sp)
    sq $a2, 48($sp)
    sq $a3, 64($sp)
    or $a0, $a2, $zero
    jal kernel_stage_exec_arguments
    or $a1, $a3, $zero
    lq $a0, 0($sp)
    lq $a1, 16($sp)
    bne $v0, $zero, .Lexec_failed
    sll $zero, $zero, 0
    jal .Lexec_cleanup
    sll $zero, $zero, 0
    jal kernel_restart_gs
    sll $zero, $zero, 0
    // Theme Park Roller Coaster showed block artifacts without the IPU reset.
    // Midnight Club 3 uses VIF0 UNPACK without setting STCYCL first. Paired
    // DobieStation traces showed identical DMA data, but SCPH-39001 leaves
    // CL=WL=4 while the previous handoff left both at zero.
    // Reset the EE units selected by the stock executable restart.
    jal kernel_reset_ee
    addiu $a0, $zero, EE_RESET_DMAC | EE_RESET_VU1 | EE_RESET_VIF1 | EE_RESET_GIF | EE_RESET_VU0 | EE_RESET_IPU
    lq $a0, 0($sp)
    lq $a1, 16($sp)
    lq $a2, 48($sp)
    lq $a3, 64($sp)
    lq $ra, 32($sp)
    ld $sp, 80($sp)
    beq $zero, $zero, .Lexec_enter
    addiu $v1, $zero, EE_SYSCALL_EXEC * 4
.Lexec_failed:
    lq $ra, 32($sp)
    beq $zero, $zero, .Lreturn
    ld $sp, 80($sp)
.Lexec_cleanup:
    addiu $sp, $sp, -48
    sq $a0, 0($sp)
    sq $a1, 16($sp)
    sq $ra, 32($sp)
    jal kernel_prepare_exec
    sll $zero, $zero, 0
    jal kernel_interrupt_reset
    sll $zero, $zero, 0
    jal kernel_alarm_reset
    sll $zero, $zero, 0
    lq $a0, 0($sp)
    lq $a1, 16($sp)
    lq $ra, 32($sp)
    jr $ra
    addiu $sp, $sp, 48
.Lexec_enter:
    sync
    or $k0, $zero, $zero
.Lexec_icache:
    cache 0x07, 0($k0)
    cache 0x07, 1($k0)
    addiu $k0, $k0, 64
    sltiu $k1, $k0, 8192
    bne $k1, $zero, .Lexec_icache
    sll $zero, $zero, 0
    // The requested GP lives in the thread record. Startup sets the live GP.
    or $v0, $a0, $zero
    mtc0 $a0, $14
    sync.p
    eret
    sll $zero, $zero, 0
.Ldmac_add:
    lui $k0, %hi(kernel_dmac_add)
    daddiu $k0, $k0, %lo(kernel_dmac_add)
    beq $zero, $zero, .Linstalled_syscall
    or $t0, $gp, $zero
.Ldmac_remove:
    lui $k0, %hi(kernel_dmac_remove)
    daddiu $k0, $k0, %lo(kernel_dmac_remove)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Ldmac_mask:
    sltiu $k0, $a0, 16
    beq $k0, $zero, .Ldmac_error
    lui $k1, 1
    sllv $k1, $k1, $a0
    lui $k0, 0xb000
    ori $k0, $k0, 0xe010
    lw $v0, 0($k0)
    and $v0, $v0, $k1
    // D_STAT mask bits toggle on write. Leave pending status bits intact.
    xori $k0, $v1, EE_SYSCALL_ENABLE_DMAC
    beq $k0, $zero, .Ldmac_enable
    sll $zero, $zero, 0
    addiu $k0, $v1, EE_SYSCALL_I_ENABLE_DMAC
    beq $k0, $zero, .Ldmac_enable
    sll $zero, $zero, 0
    xori $k0, $v1, EE_SYSCALL_I_ENABLE_DMAC
    beq $k0, $zero, .Ldmac_enable
    sll $zero, $zero, 0
    beq $v0, $zero, .Lreturn
    sll $zero, $zero, 0
    beq $zero, $zero, .Ldmac_toggle
    sll $zero, $zero, 0
.Ldmac_enable:
    bne $v0, $zero, .Lreturn
    or $v0, $zero, $zero
.Ldmac_toggle:
    lui $k0, 0xb000
    ori $k0, $k0, 0xe010
    sw $k1, 0($k0)
    beq $zero, $zero, .Lreturn
    addiu $v0, $zero, 1
.Ldmac_error:
    beq $zero, $zero, .Lreturn
    addiu $v0, $zero, -1
.Lconsole_print:
    beq $a0, $zero, .Lreturn
    or $v0, $zero, $zero
    or $k0, $a0, $zero
    lui $v0, 0xb000
    ori $v0, $v0, 0xf180
.Lconsole_byte:
    lbu $k1, 0($k0)
    beq $k1, $zero, .Lconsole_done
    addiu $k0, $k0, 1
    beq $zero, $zero, .Lconsole_byte
    sb $k1, 0($v0)
.Lconsole_done:
    beq $zero, $zero, .Lreturn
    or $v0, $zero, $zero
.Ldeci2_call:
    // The probe has a serial console but no DECI2 host transport.
    addiu $k0, $zero, 16
    bne $a0, $k0, .Lreturn
    addiu $v0, $zero, -1
    beq $a1, $zero, .Lreturn
    sll $zero, $zero, 0
    beq $zero, $zero, .Lconsole_print
    lw $a0, 0($a1)
.Lread_cp0:
    sltiu $k0, $a0, 32
    beq $k0, $zero, .Lsema_error
    sll $k0, $a0, 3
    lui $k1, %hi(.Lcp0_read_slots)
    daddiu $k1, $k1, %lo(.Lcp0_read_slots)
    addu $k0, $k0, $k1
    jr $k0
    sll $zero, $zero, 0

.macro cp0_read_slot reg
    beq $zero, $zero, .Lreturn
    mfc0 $v0, \reg
.endm
.macro cp0_empty_slot
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.endm
.Lcp0_read_slots:
    cp0_read_slot $0
    cp0_read_slot $1
    cp0_read_slot $2
    cp0_read_slot $3
    cp0_read_slot $4
    cp0_read_slot $5
    cp0_read_slot $6
    cp0_empty_slot
    cp0_read_slot $8
    cp0_read_slot $9
    cp0_read_slot $10
    cp0_read_slot $11
    cp0_read_slot $12
    cp0_read_slot $13
    cp0_read_slot $14
    cp0_read_slot $15
    cp0_read_slot $16
    .rept 6
    cp0_empty_slot
    .endr
    cp0_read_slot $23
    cp0_read_slot $24
    cp0_read_slot $25
    cp0_empty_slot
    cp0_empty_slot
    cp0_read_slot $28
    cp0_read_slot $29
    cp0_read_slot $30
    cp0_empty_slot
.purgem cp0_read_slot
.purgem cp0_empty_slot

.Lsync_data_cache:
    // Compare the resident line addresses to the inclusive range, with
    // both endpoints rounded down to the start of their cache lines.
    addiu $t0, $zero, -64
    and $a0, $a0, $t0
    and $a1, $a1, $t0
    or $v0, $zero, $zero
.Lsync_data_cache_way:
    sync
    cache 0x10, 0($v0)
    sync
    mfc0 $t1, $28
    and $t2, $v0, $t0
    addu $t1, $t1, $t2
    sltu $t2, $t1, $a0
    sltu $t3, $a1, $t1
    or $t2, $t2, $t3
    bne $t2, $zero, .Lsync_data_cache_next_way
    sll $zero, $zero, 0
    sync
    cache 0x14, 0($v0)
    sync
.Lsync_data_cache_next_way:
    andi $t1, $v0, 1
    beq $t1, $zero, .Lsync_data_cache_way
    addiu $v0, $v0, 1
    addiu $v0, $v0, 62
    sltiu $t1, $v0, 4096
    bne $t1, $zero, .Lsync_data_cache_way
    sll $zero, $zero, 0
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0

.Lcontrol_cache:
    sltiu $k0, $a0, 6
    beq $k0, $zero, .Lsema_error
    sll $k0, $a0, 2
    lui $k1, %hi(.Lcache_config_masks)
    daddiu $k1, $k1, %lo(.Lcache_config_masks)
    addu $k0, $k0, $k1
    lw $k0, 0($k0)
    mfc0 $v0, $16
    sltiu $k1, $a0, 3
    bne $k1, $zero, .Lcache_config_enable
    sll $zero, $zero, 0
    nor $k0, $k0, $zero
    beq $zero, $zero, .Lcache_config_write
    and $k0, $v0, $k0
.Lcache_config_enable:
    or $k0, $v0, $k0
.Lcache_config_write:
    sync
    mtc0 $k0, $16
    sync.p
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.Lcache_config_masks:
    .word 0x40000, 0x2000, 0x1000
    .word 0x40000, 0x2000, 0x1000

.Lset_segment_cache_mode:
    // The retail entry clears Config with an AND of disjoint masks.
    mtc0 $zero, $16
    sync.p
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.Lset_cache_enable:
    lui $k0, %hi(kernel_set_cache_enable)
    daddiu $k0, $k0, %lo(kernel_set_cache_enable)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
kernel_set_cache_enable:
    or $t0, $ra, $zero
    mfc0 $t1, $16
    srl $t2, $t1, 16
    addiu $t3, $v1, -EE_SYSCALL_ENABLE_CACHE
    // Enabling invalidates disabled caches. Disabling writes back any
    // enabled data cache and invalidates any enabled instruction cache.
    sll $t4, $t3, 1
    or $t4, $t4, $t3
    xor $t2, $t2, $t4
    andi $t4, $t2, 1
    bne $t4, $zero, .Lcache_toggle_instruction
    sll $zero, $zero, 0
    bne $t3, $zero, .Lcache_toggle_writeback
    sll $zero, $zero, 0
    bgezal $zero, kernel_invalidate_data_cache
    sll $zero, $zero, 0
    beq $zero, $zero, .Lcache_toggle_instruction
    sll $zero, $zero, 0
.Lcache_toggle_writeback:
    bgezal $zero, kernel_writeback_data_cache
    sll $zero, $zero, 0
.Lcache_toggle_instruction:
    andi $t4, $t2, 2
    bne $t4, $zero, .Lcache_toggle_config
    sll $zero, $zero, 0
    bgezal $zero, kernel_invalidate_instruction_cache
    sll $zero, $zero, 0
.Lcache_toggle_config:
    andi $t2, $a0, 3
    sll $t2, $t2, 16
    beq $t3, $zero, .Lcache_toggle_enable
    sll $zero, $zero, 0
    nor $t2, $t2, $zero
    beq $zero, $zero, .Lcache_toggle_store
    and $t1, $t1, $t2
.Lcache_toggle_enable:
    or $t1, $t1, $t2
.Lcache_toggle_store:
    sync
    mtc0 $t1, $16
    sync.p
    jr $t0
    sll $zero, $zero, 0

.Lflush_cache:
    lui $k0, %hi(kernel_flush_cache)
    daddiu $k0, $k0, %lo(kernel_flush_cache)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
kernel_flush_cache:
    or $t0, $ra, $zero
    beq $a0, $zero, .Lwriteback_data
    addiu $k1, $zero, 2
    beq $a0, $k1, .Linvalidate_instruction
    sll $zero, $zero, 0
.Linvalidate_data:
    bgezal $zero, kernel_invalidate_data_cache
    sll $zero, $zero, 0
    addiu $k1, $zero, 1
    beq $a0, $k1, .Lflush_cache_done
    or $v0, $zero, $zero
    beq $zero, $zero, .Linvalidate_instruction
    sll $zero, $zero, 0
.Lwriteback_data:
    bgezal $zero, kernel_writeback_data_cache
    sll $zero, $zero, 0
    beq $zero, $zero, .Lflush_cache_done
    sll $zero, $zero, 0
.Linvalidate_instruction:
    bgezal $zero, kernel_invalidate_instruction_cache
    sll $zero, $zero, 0
    cache 0x0c, 0($zero)
    sync.p
.Lflush_cache_done:
    // Hasbro keeps its render-buffer cursor in k1 across FlushCache.
    // SCPH-39001 preserves it, and the next draw uses it as a buffer offset.
    or $v0, $zero, $zero
    lui $k1, %hi(kernel_entry_k1)
    jr $t0
    lq $k1, %lo(kernel_entry_k1)($k1)

kernel_invalidate_data_cache:
    or $k0, $zero, $zero
1:
    sync
    cache 0x16, 0($k0)
    cache 0x16, 1($k0)
    sync
    addiu $k0, $k0, 64
    sltiu $k1, $k0, 4096
    bne $k1, $zero, 1b
    sll $zero, $zero, 0
    jr $ra
    sll $zero, $zero, 0
kernel_writeback_data_cache:
    or $k0, $zero, $zero
1:
    sync
    cache 0x14, 0($k0)
    sync
    cache 0x14, 1($k0)
    sync
    addiu $k0, $k0, 64
    sltiu $k1, $k0, 4096
    bne $k1, $zero, 1b
    sll $zero, $zero, 0
    jr $ra
    sll $zero, $zero, 0
kernel_invalidate_instruction_cache:
    or $k0, $zero, $zero
1:
    sync.p
    cache 0x07, 0($k0)
    cache 0x07, 1($k0)
    sync.p
    addiu $k0, $k0, 64
    sltiu $k1, $k0, 8192
    bne $k1, $zero, 1b
    sll $zero, $zero, 0
    jr $ra
    sll $zero, $zero, 0
.Lsif_interrupt_add:
    lui $k0, %hi(kernel_sif_interrupt_add)
    daddiu $k0, $k0, %lo(kernel_sif_interrupt_add)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lsif_interrupt_remove:
    lui $k0, %hi(kernel_sif_interrupt_remove)
    daddiu $k0, $k0, %lo(kernel_sif_interrupt_remove)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lsif_interrupt_send:
    sltiu $k0, $a0, 16
    beq $k0, $zero, .Lsema_error
    addiu $k1, $zero, 1
    sllv $k1, $k1, $a0
    lui $k0, 0xb000
    ori $k0, $k0, 0xf220
    sw $k1, 0($k0)
    addiu $k1, $zero, 0x100
    .rept 9
    sw $k1, 0x20($k0)
    .endr
    lui $k1, 0x4
    ori $k1, $k1, 0x100
    sw $k1, 0x20($k0)
    beq $zero, $zero, .Lreturn
    or $v0, $a0, $zero
.Lset_timer_handler:
    lui $k0, %hi(kernel_cpu_timer_handler)
    daddiu $k0, $k0, %lo(kernel_cpu_timer_handler)
    beq $zero, $zero, .Lreturn
    sw $a0, 0($k0)
.Lset_cpu_timer:
    bgtz $a0, .Lcpu_timer_set_period
    sll $zero, $zero, 0
    mfc0 $k0, $12
    bltz $a0, .Lcpu_timer_enable
    lui $k1, 0xffff
    ori $k1, $k1, 0x7fff
    and $k0, $k0, $k1
    mfc0 $v0, $11
    mtc0 $k0, $12
    sync.p
    beq $zero, $zero, .Lcpu_timer_reset
    or $a0, $v0, $zero
.Lcpu_timer_enable:
    lui $v0, 0x1
    ori $v0, $v0, 0x8001
    or $k0, $k0, $v0
    mtc0 $k0, $12
    sync.p
    mtc0 $zero, $9
    sync.p
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.Lcpu_timer_set_period:
.Lcpu_timer_reset:
    mtc0 $zero, $9
    sync.p
    mtc0 $a0, $11
    sync.p
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.Lsif_stop_receive:
    lui $k0, 0xb000
    ori $k0, $k0, 0xc000
    sw $zero, 0($k0)
    sw $zero, 0x20($k0)
    beq $zero, $zero, .Lreturn
    lw $v0, 0x20($k0)
.Lsif_receive:
    lui $k0, 0xb000
    ori $k0, $k0, 0xc000
    sw $zero, 0($k0)
    sw $zero, 0x20($k0)
    addiu $k1, $zero, 0x184
    sw $k1, 0($k0)
    sync
    beq $zero, $zero, .Lreturn
    or $v0, $zero, $zero
.Lsif_dma_status:
    lui $k0, %hi(kernel_sif_dma_status)
    daddiu $k0, $k0, %lo(kernel_sif_dma_status)
    beq $zero, $zero, .Linstalled_syscall
    sll $zero, $zero, 0
.Lsif_dma_submit:
    addiu $sp, $sp, -224
    sq $t0, 0($sp)
    sq $t1, 16($sp)
    sq $t2, 32($sp)
    sq $t3, 48($sp)
    sq $t4, 64($sp)
    sq $t5, 80($sp)
    sq $t6, 96($sp)
    sq $t7, 112($sp)
    sq $a0, 128($sp)
    sq $a1, 144($sp)
    sq $a2, 160($sp)
    sq $a3, 176($sp)
    sq $ra, 192($sp)
    or $a0, $a1, $zero
    jal kernel_sif_begin
    addiu $a1, $sp, 208
    sd $v0, 216($sp)
    or $t0, $v0, $zero
    lq $a0, 128($sp)
    lq $a1, 144($sp)
    beq $t0, $zero, .Lsif_dma_restore
    or $v0, $zero, $zero
    beq $a0, $zero, .Lsif_dma_restore
    sll $zero, $zero, 0
    or $t4, $a0, $zero
    addiu $t5, $a1, -1
    or $t7, $a1, $zero
.Lsif_dma_descriptor:
    or $t6, $zero, $zero
    lw $t2, 12($t4)
    andi $t3, $t2, SIF1_EE_IRQ | SIF1_IOP_IRQ | SIF1_SOURCE_HEADER | SIF1_IOP_END
    bne $t2, $t3, .Lsif_dma_restore
    sll $zero, $zero, 0
    lw $k1, 8($t4)
    andi $t3, $t2, SIF1_SOURCE_HEADER
    bne $t3, $zero, .Lsif_dma_source_header
    addiu $k0, $k1, -1
    beq $k1, $zero, .Lsif_dma_size_valid
    sll $zero, $zero, 0
    // The IOP tag and the first seven payload quadwords live in the
    // staged packet. Larger transfers reference the remaining quadwords.
    sltiu $t3, $k0, 112
    bne $t3, $zero, .Lsif_dma_size_valid
    sll $zero, $zero, 0
    lui $t3, 0xf
    ori $t3, $t3, 0xfff0
    sltu $t3, $k0, $t3
    beq $t3, $zero, .Lsif_dma_restore
    sll $zero, $zero, 0
    addiu $t6, $k1, 15
    srl $t6, $t6, 4
    addiu $t6, $t6, -7
.Lsif_dma_size_valid:
    beq $t6, $zero, .Lsif_dma_source
    sll $zero, $zero, 0
    addiu $t7, $t7, 1
    lw $k0, 208($sp)
    sltu $k0, $k0, $t7
    bne $k0, $zero, .Lsif_dma_restore
    sll $zero, $zero, 0
.Lsif_dma_source:
    lw $k0, 0($t4)
    beq $k1, $zero, .Lsif_dma_tag
    sll $zero, $zero, 0
    beq $k0, $zero, .Lsif_dma_restore
    sll $zero, $zero, 0

.Lsif_dma_tag:
    addiu $t1, $k1, 15
    srl $t1, $t1, 4
    addiu $t2, $t1, 1
    addiu $t3, $zero, 8
    movn $t2, $t3, $t6
    // CNT continues into the command descriptor. END closes the chain.
    lui $t3, 0x7000
    lui $k0, 0x1000
    movn $t3, $k0, $t5
    movn $t3, $k0, $t6
    or $t3, $t3, $t2
    // A split descriptor interrupts on its REF tag after all data moves.
    bne $t6, $zero, .Lsif_dma_inline_tag
    sll $zero, $zero, 0
    sif_ee_irq $t3
.Lsif_dma_inline_tag:
    sq $zero, 0($t0)
    sw $t3, 0($t0)
    sq $zero, 16($t0)
    sif_iop_destination
    sw $t2, 16($t0)
    sll $t2, $t1, 2
    sw $t2, 20($t0)

    lw $t2, 0($t4)
    addiu $t3, $t0, 32
    // EE LQ and the SIF1 DMA engine both use quadword-aligned addresses.
    srl $t2, $t2, 4
    sll $t2, $t2, 4
    addiu $k0, $zero, 7
    movn $t1, $k0, $t6
    beq $t1, $zero, .Lsif_dma_next
    sll $zero, $zero, 0
.Lsif_dma_copy:
    lq $k0, 0($t2)
    sq $k0, 0($t3)
    addiu $t2, $t2, 16
    addiu $t1, $t1, -1
    bne $t1, $zero, .Lsif_dma_copy
    addiu $t3, $t3, 16
.Lsif_dma_next:
    beq $t6, $zero, .Lsif_dma_chain_next
    sll $zero, $zero, 0
    // REFE ends the EE chain for a standalone transfer. REF continues it.
    lui $t1, 0x3000
    movz $t1, $zero, $t5
    or $t1, $t1, $t6
    sif_ee_irq $t1
    sq $zero, 0($t3)
    sw $t1, 0($t3)
    sll $t2, $t2, 7
    srl $t2, $t2, 7
    sw $t2, 4($t3)
    addiu $t3, $t3, 16
    beq $zero, $zero, .Lsif_dma_chain_next
    sll $zero, $zero, 0
.Lsif_dma_source_header:
    // The source includes a writable IOP tag in its first quadword.
    sltiu $t3, $k1, 16
    bne $t3, $zero, .Lsif_dma_restore
    sll $zero, $zero, 0
    lui $t3, 0xf
    ori $t3, $t3, 0xfff0
    sltu $t3, $k0, $t3
    beq $t3, $zero, .Lsif_dma_restore
    sll $zero, $zero, 0
    lw $k0, 0($t4)
    beq $k0, $zero, .Lsif_dma_restore
    andi $t3, $k0, 15
    bne $t3, $zero, .Lsif_dma_restore
    sll $zero, $zero, 0
    addiu $t1, $k1, 15
    srl $t1, $t1, 4
    sll $k0, $k0, 3
    srl $k0, $k0, 3
    sq $zero, 0($t0)
    sw $k0, 4($t0)
    lui $t3, 0x3000
    movz $t3, $zero, $t5
    or $t3, $t3, $t1
    sif_ee_irq $t3
    sw $t3, 0($t0)
    sif_iop_destination
    lw $k0, 4($t0)
    lui $t3, 0xa000
    or $k0, $k0, $t3
    sw $t2, 0($k0)
    addiu $t1, $t1, -1
    sll $t1, $t1, 2
    sw $t1, 4($k0)
    addiu $t3, $t0, 16
.Lsif_dma_chain_next:
    beq $t5, $zero, .Lsif_dma_start
    or $t0, $t3, $zero
    addiu $t4, $t4, 16
    beq $zero, $zero, .Lsif_dma_descriptor
    addiu $t5, $t5, -1
.Lsif_dma_start:
    ld $a0, 216($sp)
    or $a1, $t0, $zero
    jal kernel_sif_commit
    or $a2, $t7, $zero
.Lsif_dma_restore:
    lq $t0, 0($sp)
    lq $t1, 16($sp)
    lq $t2, 32($sp)
    lq $t3, 48($sp)
    lq $t4, 64($sp)
    lq $t5, 80($sp)
    lq $t6, 96($sp)
    lq $t7, 112($sp)
    lq $a0, 128($sp)
    lq $a1, 144($sp)
    lq $a2, 160($sp)
    lq $a3, 176($sp)
    lq $ra, 192($sp)
    beq $zero, $zero, .Lreturn
    addiu $sp, $sp, 224
.Lsif_get:
    bltz $a0, .Lsif_software_get
    addiu $k0, $a0, -1
    sltiu $k1, $k0, 4
    beq $k1, $zero, .Lreturn
    sll $k0, $k0, 4
    lui $k1, 0xb000
    ori $k1, $k1, 0xf200
    addu $k0, $k0, $k1
    sltiu $k1, $a0, 3
    beq $k1, $zero, .Lsif_read_flags
    sll $zero, $zero, 0
    beq $zero, $zero, .Lreturn
    lw $v0, 0($k0)
.Lsif_set:
    bltz $a0, .Lsif_software_set
    addiu $k0, $a0, -1
    // The sub-address register is written by the IOP.
    addiu $k1, $zero, 1
    beq $k0, $k1, .Lreturn
    sltiu $k1, $k0, 4
    beq $k1, $zero, .Lreturn
    sll $k0, $k0, 4
    lui $k1, 0xb000
    ori $k1, $k1, 0xf200
    addu $k0, $k0, $k1
    sw $a1, 0($k0)
    sync
    sltiu $k1, $a0, 3
    beq $k1, $zero, .Lsif_read_flags
    sll $zero, $zero, 0
    beq $zero, $zero, .Lreturn
    lw $v0, 0($k0)
.Lsif_read_flags:
    // The stock kernel samples each flag register until two reads agree.
    lw $v0, 0($k0)
.Lsif_check_flags:
    addiu $k1, $zero, 8
.Lsif_flag_delay:
    bne $k1, $zero, .Lsif_flag_delay
    addiu $k1, $k1, -1
    lw $k1, 0($k0)
    bnel $v0, $k1, .Lsif_check_flags
    or $v0, $k1, $zero
    beq $zero, $zero, .Lreturn
    sll $zero, $zero, 0
.Lsif_software_get:
    sll $k0, $a0, 1
    srl $k0, $k0, 1
    sltiu $k1, $k0, 32
    beq $k1, $zero, .Lreturn
    sll $k0, $k0, 2
    lui $k1, %hi(kernel_sif_registers)
    daddiu $k1, $k1, %lo(kernel_sif_registers)
    addu $k0, $k0, $k1
    beq $zero, $zero, .Lreturn
    lw $v0, 0($k0)
.Lsif_software_set:
    sll $k0, $a0, 1
    srl $k0, $k0, 1
    sltiu $k1, $k0, 32
    beq $k1, $zero, .Lreturn
    sll $k0, $k0, 2
    lui $k1, %hi(kernel_sif_registers)
    daddiu $k1, $k1, %lo(kernel_sif_registers)
    addu $k0, $k0, $k1
    beq $zero, $zero, .Lreturn
    sw $a1, 0($k0)
.Lreturn:
    mfc0 $k0, $14
    addiu $k0, $k0, 4
    mtc0 $k0, $14
    sync.p
    eret
    sll $zero, $zero, 0

.globl kernel_dispatch_interrupt
kernel_dispatch_interrupt:
    addiu $sp, $sp, -48
    sq $ra, 32($sp)
    mfc0 $t2, $13
    mfc0 $t3, $12
    and $t2, $t2, $t3
    andi $t2, $t2, 0x8000
    bne $t2, $zero, .Lcpu_timer_interrupt
    sll $zero, $zero, 0
    lui $t2, 0xb000
    ori $t2, $t2, 0xe010
    lw $t3, 0($t2)
    andi $t4, $t3, 0xffff
    srl $t3, $t3, 16
    // The bus error status has no corresponding D_STAT mask bit.
    ori $t3, $t3, 0x8000
    and $t3, $t4, $t3
    beq $t3, $zero, .Lintc_interrupt
    or $a0, $zero, $zero
    // Dispatch the highest pending source first.
    plzcw $t5, $t3
    addiu $a0, $zero, 30
    subu $a0, $a0, $t5
    addiu $t4, $zero, 1
    sllv $t4, $t4, $a0
    sw $t4, 0($t2)
    addiu $t5, $zero, 6
    bne $a0, $t5, .Ldmac_dispatch_handler
    sll $zero, $zero, 0
    jal kernel_sif_dma_interrupt
    sll $zero, $zero, 0
    beq $v0, $zero, .Lirq_restore
    addiu $a0, $zero, 6
.Ldmac_dispatch_handler:
    sll $t5, $a0, 2
    lui $t2, %hi(kernel_dmac_entries)
    daddiu $t2, $t2, %lo(kernel_dmac_entries)
    addu $t2, $t2, $t5
    lw $k1, 0($t2)
    bne $k1, $zero, .Lirq_call
    sll $zero, $zero, 0
    jal kernel_dmac_dispatch
    mfc0 $a1, $14
    beq $zero, $zero, .Lirq_restore
    sll $zero, $zero, 0
.Lintc_interrupt:
    lui $t2, 0xb000
    ori $t2, $t2, 0xf000
    lw $t3, 0($t2)
    lw $t4, 0x10($t2)
    and $t3, $t3, $t4
    beq $t3, $zero, .Lirq_restore
    or $a0, $zero, $zero
    addiu $t4, $zero, 1
.Lintc_channel:
    and $t5, $t3, $t4
    bne $t5, $zero, .Lintc_ack
    sll $zero, $zero, 0
    addiu $a0, $a0, 1
    beq $zero, $zero, .Lintc_channel
    sll $t4, $t4, 1
.Lintc_ack:
    sw $t4, 0($t2)
    addiu $t5, $zero, 2
    bne $a0, $t5, .Lintc_callback
    sll $zero, $zero, 0
    // The stock VBlank-start notification consumes the registered pointers.
    lui $t2, %hi(kernel_vsync_flag)
    daddiu $t2, $t2, %lo(kernel_vsync_flag)
    lw $t3, 0($t2)
    beq $t3, $zero, .Lintc_callback
    addiu $t4, $zero, 1
    sw $t4, 0($t3)
    lw $t3, 4($t2)
    sw $zero, 0($t2)
    sw $zero, 4($t2)
    beq $t3, $zero, .Lintc_callback
    sll $zero, $zero, 0
    lui $t4, 0xb200
    ori $t4, $t4, 0x1000
    ld $t4, 0($t4)
    sd $t4, 0($t3)
.Lintc_callback:
    sltiu $t5, $a0, 16
    beq $t5, $zero, .Lirq_restore
    sll $t5, $a0, 2
    lui $t2, %hi(kernel_intc_entries)
    daddiu $t2, $t2, %lo(kernel_intc_entries)
    addu $t2, $t2, $t5
    lw $k1, 0($t2)
    bne $k1, $zero, .Lirq_call
    sltiu $t5, $a0, 15
    beq $t5, $zero, .Lirq_restore
    sll $zero, $zero, 0
    addiu $t5, $zero, 1
    beq $a0, $t5, .Lsif_interrupt_dispatch
    addiu $t5, $zero, 12
    beq $a0, $t5, .Lalarm_dispatch
    sll $zero, $zero, 0
    jal kernel_intc_dispatch
    mfc0 $a1, $14
    beq $zero, $zero, .Lirq_restore
    sll $zero, $zero, 0
.Lalarm_dispatch:
    jal kernel_alarm_dispatch
    sll $zero, $zero, 0
    beq $zero, $zero, .Lirq_restore
    sll $zero, $zero, 0
.Lsif_interrupt_dispatch:
    mfc0 $a0, $14
    jal kernel_sif_interrupt_dispatch
    or $a1, $gp, $zero
    beq $zero, $zero, .Lirq_restore
    sll $zero, $zero, 0
.Lirq_call:
    beq $k1, $zero, .Lirq_restore
    sll $zero, $zero, 0
    or $t9, $k1, $zero
    jalr $t9
    sll $zero, $zero, 0
    beq $zero, $zero, .Lirq_restore
    sll $zero, $zero, 0
.Lcpu_timer_interrupt:
    mfc0 $t2, $11
    mtc0 $zero, $9
    sync.p
    mtc0 $t2, $11
    sync.p
    lui $t2, %hi(kernel_cpu_timer_handler)
    daddiu $t2, $t2, %lo(kernel_cpu_timer_handler)
    beq $zero, $zero, .Lirq_call
    lw $k1, 0($t2)
.Lirq_restore:
    lq $ra, 32($sp)
    jr $ra
    addiu $sp, $sp, 48
.section .text.start, "ax"
.globl _start
_start:
    lui $t0, (RESET_BASE) >> 16
    lw $t1, 0x1f8($t0)
    lui $t0, %hi(kernel_boot_flags)
    daddiu $t0, $t0, %lo(kernel_boot_flags)
    sw $t1, 0($t0)

    lui $t0, %hi(kernel_thread_state_start)
    daddiu $t0, $t0, %lo(kernel_thread_state_start)
    lui $t1, %hi(kernel_thread_state_end)
    daddiu $t1, $t1, %lo(kernel_thread_state_end)
.Lclear_thread_state:
    sq $zero, 0($t0)
    addiu $t0, $t0, 16
    bne $t0, $t1, .Lclear_thread_state
    sll $zero, $zero, 0
    lui $t0, %hi(kernel_threads)
    daddiu $t0, $t0, %lo(kernel_threads)
    addiu $t1, $zero, 1
    sw $t1, (1 << KERNEL_THREAD_RECORD_SHIFT)($t0)

    jal kernel_reset_tlb
    sll $zero, $zero, 0

    lui $t2, 0x554e  // EENU
    ori $t2, $t2, 0x4545
    addiu $t3, $zero, 0x4c4c      // LL
    lui $t6, (0xa0000000 | EE_NULL_ADDRESS) >> 16
    jal .Lcopy_boot_module
    addiu $t7, $zero, EE_NULL_SIZE

    jal .Lcopy_eeload
    sll $zero, $zero, 0

    // Arm SIF0 before publishing EE readiness to the IOP.
    lui $t0, 0xb000
    ori $t0, $t0, 0xe000
    addiu $t1, $zero, 1
    sw $t1, 0($t0)
    lui $t0, 0xb000
    ori $t0, $t0, 0xf240
    addiu $t1, $zero, 0x100
    sw $t1, 0($t0)
    lui $t0, 0xb000
    ori $t0, $t0, 0xc000
    sw $zero, 0($t0)
    sw $zero, 0x400($t0)
    sw $zero, 0x20($t0)
    sw $zero, 0x420($t0)
    addiu $t1, $zero, 0x184
    sw $t1, 0($t0)
    sync
    lui $t0, 0xb000
    ori $t0, $t0, 0xf220
    lui $t1, 1
    sw $t1, 0($t0)
    lui $t0, 0xa009
    ori $t0, $t0, 0x3280
    sw $zero, 0($t0)
    sync
    lui $t0, 0x8
    ori $t0, $t0, 0x2000
    mtc0 $t0, $14
    // Enable the DMA interrupt line. D_STAT selects the channel.
    lui $t0, 0x2001
    ori $t0, $t0, 0x803
    mtc0 $t0, $12
    sync.p
    eret
    sll $zero, $zero, 0

.Lcopy_eeload:
    lui $t2, 0x4f4c  // EELO
    ori $t2, $t2, 0x4545
    addiu $t3, $zero, 0x4441      // AD
    lui $t6, 0xa008
    ori $t6, $t6, 0x2000
    or $t7, $zero, $zero

// t2/t3: ROMDIR name, t6: uncached destination, t7: required size or zero.
.Lcopy_boot_module:
    lui $t0, (RESET_BASE + RESET_SIZE) >> 16
    ori $t0, $t0, (RESET_BASE + RESET_SIZE) & 0xffff
    lui $t1, (RESET_BASE) >> 16
.Lfind:
    lw $t4, 0($t0)
    beq $t4, $zero, kernel_stop
    lw $t5, 12($t0)
    bne $t4, $t2, .Lnext
    lw $t4, 4($t0)
    beq $t4, $t3, .Lcopy_validate
    sll $zero, $zero, 0
.Lnext:
    addiu $t5, $t5, 15
    addiu $t4, $zero, -16
    and $t5, $t5, $t4
    addu $t1, $t1, $t5
    beq $zero, $zero, .Lfind
    addiu $t0, $t0, 16
.Lcopy_validate:
    beq $t7, $zero, .Lcopy
    sll $zero, $zero, 0
    bne $t5, $t7, kernel_stop
    sll $zero, $zero, 0
.Lcopy:
    beq $t5, $zero, .Lcopy_done
    sll $zero, $zero, 0
    lbu $t4, 0($t1)
    addiu $t1, $t1, 1
    sb $t4, 0($t6)
    addiu $t5, $t5, -1
    beq $zero, $zero, .Lcopy
    addiu $t6, $t6, 1
.Lcopy_done:
    jr $ra
    sll $zero, $zero, 0

kernel_reset_tlb:
    // Leave entry zero intact for the scratchpad.
    mtc0 $zero, $6
    mtc0 $zero, $5
    mtc0 $zero, $2
    mtc0 $zero, $3
    lui $t0, 0xe000
    addiu $v0, $zero, 1
.Lclear_tlb_entry:
    mtc0 $v0, $0
    mtc0 $t0, $10
    sync.p
    tlbwi
    sync.p
    addiu $v0, $v0, 1
    sltiu $t1, $v0, 48
    bne $t1, $zero, .Lclear_tlb_entry
    addiu $t0, $t0, 8192

    lui $t0, %hi(kernel_boot_tlb)
    daddiu $t0, $t0, %lo(kernel_boot_tlb)
    lui $t1, %hi(kernel_boot_tlb_end)
    daddiu $t1, $t1, %lo(kernel_boot_tlb_end)
    lui $a0, %hi(kernel_extended_tlb)
    daddiu $a0, $a0, %lo(kernel_extended_tlb)
    addiu $v0, $zero, 1
.Linstall_tlb_entry:
    bne $t0, $a0, .Lwrite_tlb_entry
    sll $zero, $zero, 0
    mtc0 $v0, $6
    sync.p
.Lwrite_tlb_entry:
    lw $t2, 0($t0)
    lw $t3, 4($t0)
    lw $t4, 8($t0)
    lw $t5, 12($t0)
    mtc0 $v0, $0
    mtc0 $t2, $10
    mtc0 $t3, $5
    mtc0 $t4, $2
    mtc0 $t5, $3
    sync.p
    tlbwi
    sync.p
    addiu $t0, $t0, 16
    bne $t0, $t1, .Linstall_tlb_entry
    addiu $v0, $v0, 1
    jr $ra
    sll $zero, $zero, 0

.globl kernel_stop
kernel_stop:
    beq $zero, $zero, kernel_stop
    sll $zero, $zero, 0

.balign 16
kernel_sif_registers:
    .space 32 * 4
.globl kernel_exec_args
kernel_exec_args:
    .space 18 * 4
.balign 16
.globl kernel_exec_strings
kernel_exec_strings:
    .space 1024
kernel_load_exec_strings:
    .space 1024
kernel_eeload_name:
    .asciz "EELOAD"
kernel_osdsys_path:
    .asciz "rom0:OSDSYS"
kernel_boot_browser_name:
    .asciz "BootBrowser"
.balign 4
kernel_boot_browser_args:
    .word kernel_boot_browser_name
.pushsection .kernel_dma_buffer, "aw", @nobits
.balign 16
.globl kernel_sif1_packet
kernel_sif1_packet:
    .space SIF1_BUFFER_BYTES
.popsection
.balign 8
.balign 16
kernel_syscall_table:
    .space 256 * 4
.globl kernel_semas
kernel_semas:
    .space 256 * 20
.globl kernel_running_thread
kernel_running_thread:
    .word 1
.globl kernel_ready_order
kernel_ready_order:
    .word 0
.globl kernel_osd_config
kernel_osd_config:
    .word 0
kernel_osd_config2:
    .space 128
kernel_vsync_flag:
    .word 0, 0
kernel_boot_flags:
    .word 0
.balign 16
.globl kernel_entry_k1
kernel_entry_k1:
    .space 16
.balign 8
kernel_gs_imr:
    .dword 0
.balign 16
.globl kernel_interrupt_handlers
kernel_interrupt_handlers:
    .space 129 * 20
.globl kernel_intc_heads
kernel_intc_heads:
    .space 15 * 4
.globl kernel_dmac_heads
kernel_dmac_heads:
    .space 16 * 4
.globl kernel_intc_entries
kernel_intc_entries:
    .space 16 * 4
.globl kernel_dmac_entries
kernel_dmac_entries:
    .space 16 * 4
kernel_exception_entries:
    .space 32 * 4
kernel_cpu_interrupt_entries:
    .space 8 * 4
kernel_cpu_timer_handler:
    .word 0
.globl kernel_callback_trampoline
kernel_callback_trampoline:
    .word 0
.globl kernel_callback_frame
kernel_callback_frame:
    .word 0
.pushsection .kernel_thread_state, "aw", @nobits
.balign 16
.globl kernel_threads
kernel_threads:
    .space KERNEL_THREAD_COUNT << KERNEL_THREAD_RECORD_SHIFT
.popsection

.balign 16
.globl kernel_idle_stack
kernel_idle_stack:
    .space 2048

.balign 16
kernel_boot_tlb:
    // Columns: EntryHi, PageMask, EntryLo0, EntryLo1.
    // Cached kernel alias and EE device windows
    .word 0xffff8000, 0x00006000, 0x00001e1f, 0x00001f1f
    .word 0x10000000, 0x00000000, 0x00400017, 0x00400053
    .word 0x10002000, 0x00000000, 0x00400097, 0x004000d7
    .word 0x10004000, 0x00000000, 0x00400117, 0x00400157
    .word 0x10006000, 0x00000000, 0x00400197, 0x004001d7
    .word 0x10008000, 0x00000000, 0x00400217, 0x00400257
    .word 0x1000a000, 0x00000000, 0x00400297, 0x004002d7
    .word 0x1000c000, 0x00000000, 0x00400313, 0x00400357
    .word 0x1000e000, 0x00000000, 0x00400397, 0x004003d7
    .word 0x11000000, 0x0001e000, 0x00440017, 0x00440415
    .word 0x12000000, 0x0001e000, 0x00480017, 0x00480415
    .word 0x1e000000, 0x01ffe000, 0x00780017, 0x007c0017
    // Cached user RAM
    .word 0x00080000, 0x0007e000, 0x0000201f, 0x0000301f
    .word 0x00100000, 0x0007e000, 0x0000401f, 0x0000501f
    .word 0x00180000, 0x0007e000, 0x0000601f, 0x0000701f
    .word 0x00200000, 0x001fe000, 0x0000801f, 0x0000c01f
    .word 0x00400000, 0x001fe000, 0x0001001f, 0x0001401f
    .word 0x00600000, 0x001fe000, 0x0001801f, 0x0001c01f
    .word 0x00800000, 0x007fe000, 0x0002001f, 0x0003001f
    .word 0x01000000, 0x007fe000, 0x0004001f, 0x0005001f
    .word 0x01800000, 0x007fe000, 0x0006001f, 0x0007001f
    // Uncached user RAM
    .word 0x20080000, 0x0007e000, 0x00002017, 0x00003017
    .word 0x20100000, 0x0007e000, 0x00004017, 0x00005017
    .word 0x20180000, 0x0007e000, 0x00006017, 0x00007017
    .word 0x20200000, 0x001fe000, 0x00008017, 0x0000c017
    .word 0x20400000, 0x001fe000, 0x00010017, 0x00014017
    .word 0x20600000, 0x001fe000, 0x00018017, 0x0001c017
    .word 0x20800000, 0x007fe000, 0x00020017, 0x00030017
    .word 0x21000000, 0x007fe000, 0x00040017, 0x00050017
    .word 0x21800000, 0x007fe000, 0x00060017, 0x00070017
kernel_extended_tlb:
    // Uncached accelerated user RAM
    .word 0x30100000, 0x0007e000, 0x0000403f, 0x0000503f
    .word 0x30180000, 0x0007e000, 0x0000603f, 0x0000703f
    .word 0x30200000, 0x001fe000, 0x0000803f, 0x0000c03f
    .word 0x30400000, 0x001fe000, 0x0001003f, 0x0001403f
    .word 0x30600000, 0x001fe000, 0x0001803f, 0x0001c03f
    .word 0x30800000, 0x007fe000, 0x0002003f, 0x0003003f
    .word 0x31000000, 0x007fe000, 0x0004003f, 0x0005003f
    .word 0x31800000, 0x007fe000, 0x0006003f, 0x0007003f
kernel_boot_tlb_end:

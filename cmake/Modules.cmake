# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# Every module the processor sub-builds produce, in ROM boot order. The root
# build stages each one into modules/ and gives it a target named after it in
# lower case; the sub-builds add each directory. A new module also needs its
# place in res/manifest.yml and, for an IOP module, its imports and exports in
# src/iop/abi.json.
#
# An entry is <directory>/<output file>, staged under the output file's name.
# Write <staged name>=<directory>/<output file> to stage it under another name.
# Data modules such as IOPBTCONF are generated from YAML rather than compiled;
# see cmake/GeneratedModule.cmake.

set(TEALBIOS_IOP_MODULES
    sysmem/SYSMEM.irx
    loadcore/LOADCORE.irx
    excepman/EXCEPMAN.irx
    intrman/INTRMANP.irx
    intrman/INTRMANI.irx
    dmacman/DMACMAN.irx
    ioman/IOMAN.irx
    modload/MODLOAD.irx
    igreeting/IGREETING.irx
    eeconf/EECONF.irx
    eesync/EESYNC.irx
    sifinit/SIFINIT.irx
    sifman/SIFMAN.irx
    sifcmd/SIFCMD.irx
    secrman/SECRMAN.irx
    ssbusc/SSBUSC.irx
    timeman/TIMEMANP.irx
    timeman/TIMEMANI.irx
    romdrv/ROMDRV.irx
    stdio/STDIO.irx
    sysclib/SYSCLIB.irx
    heaplib/HEAPLIB.irx
    threadman/THREADMAN.irx
    vblank/VBLANK.irx
    adddrv/ADDDRV.irx
    cdvdfsv/CDVDFSV.irx
    cdvdman/CDVDMAN.irx
    sio2man/SIO2MAN.irx
    padman/PADMAN.irx
    osdpad/OSDPAD.irx
    osdcdvd/OSDCDVD.irx
    osdaudio/OSDAUDIO.irx
    osdmc/OSDMC.irx
    mcman/MCMAN.irx
    mcserv/MCSERV.irx
    fileio/FILEIO.irx
    loadfile/LOADFILE.irx
    reboot/REBOOT.irx
    udnl/UDNL.irx
    iopboot/IOPBOOT.bin
    iopbtconf/IOPBTCONF
    iopbtconf/IOPBTCON2
)

set(TEALBIOS_EE_MODULES
    OSDSYS=osdsys/OSDSYS.elf
    OSDSYS-HEADLESS=osdsys/OSDSYS-HEADLESS.elf
    FONTM=osdsys/fonts/osd_font.bin
    eeload/EELOAD
    kernel/KERNEL
    rdram/RDRAM
    eenull/EENULL
    eeloadcnf/EELOADCNF
    osdcnf/OSDCNF
    ps2logo/PS2LOGO.elf
)

# Splits an entry into its staged name and its path in the sub-build.
function(tealbios_module_entry entry out_name out_path)
    if(entry MATCHES "^([^=]+)=(.+)$")
        set(name "${CMAKE_MATCH_1}")
        set(path "${CMAKE_MATCH_2}")
    else()
        get_filename_component(name "${entry}" NAME)
        set(path "${entry}")
    endif()

    set(${out_name} "${name}" PARENT_SCOPE)
    set(${out_path} "${path}" PARENT_SCOPE)
endfunction()

# Lists each source directory once, in the order the modules appear.
function(tealbios_module_directories modules out_directories)
    set(directories "")

    foreach(entry IN LISTS ${modules})
        tealbios_module_entry("${entry}" name path)
        string(REGEX REPLACE "/.*$" "" directory "${path}")
        list(APPEND directories "${directory}")
    endforeach()

    list(REMOVE_DUPLICATES directories)
    set(${out_directories} "${directories}" PARENT_SCOPE)
endfunction()

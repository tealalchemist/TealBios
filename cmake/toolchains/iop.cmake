# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR mipsel)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(PS2DEV_ROOT "/usr/local/ps2dev" CACHE PATH
    "Root of the PS2DEV toolchain installation")

set(IOP_TOOL_PREFIX "${PS2DEV_ROOT}/iop/bin/mipsel-none-elf")

set(CMAKE_C_COMPILER "${IOP_TOOL_PREFIX}-gcc")
set(CMAKE_CXX_COMPILER "${IOP_TOOL_PREFIX}-g++")
set(CMAKE_ASM_COMPILER "${IOP_TOOL_PREFIX}-gcc")

set(CMAKE_AR "${IOP_TOOL_PREFIX}-ar" CACHE FILEPATH "" FORCE)
set(CMAKE_RANLIB "${IOP_TOOL_PREFIX}-ranlib" CACHE FILEPATH "" FORCE)
set(CMAKE_NM "${IOP_TOOL_PREFIX}-nm" CACHE FILEPATH "" FORCE)
set(CMAKE_OBJCOPY "${IOP_TOOL_PREFIX}-objcopy" CACHE FILEPATH "" FORCE)
set(CMAKE_OBJDUMP "${IOP_TOOL_PREFIX}-objdump" CACHE FILEPATH "" FORCE)
set(CMAKE_SIZE "${IOP_TOOL_PREFIX}-size" CACHE FILEPATH "" FORCE)

set(IOP_COMMON_FLAGS "-march=r3000 -mabi=32 -G0 -mno-abicalls -fno-pic")
set(CMAKE_C_FLAGS_INIT "${IOP_COMMON_FLAGS} -ffreestanding -fno-builtin")
set(CMAKE_CXX_FLAGS_INIT "${IOP_COMMON_FLAGS} -ffreestanding -fno-builtin -fno-exceptions -fno-rtti")
set(CMAKE_ASM_FLAGS_INIT "${IOP_COMMON_FLAGS}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-nostdlib")

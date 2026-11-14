# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR mips64r5900el)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(PS2DEV_ROOT "/usr/local/ps2dev" CACHE PATH
    "Root of the PS2DEV toolchain installation")

set(EE_TOOL_PREFIX "${PS2DEV_ROOT}/ee/bin/mips64r5900el-ps2-elf")

set(CMAKE_C_COMPILER "${EE_TOOL_PREFIX}-gcc")
set(CMAKE_CXX_COMPILER "${EE_TOOL_PREFIX}-g++")
set(CMAKE_ASM_COMPILER "${EE_TOOL_PREFIX}-gcc")

set(CMAKE_AR "${EE_TOOL_PREFIX}-ar" CACHE FILEPATH "" FORCE)
set(CMAKE_RANLIB "${EE_TOOL_PREFIX}-ranlib" CACHE FILEPATH "" FORCE)
set(CMAKE_NM "${EE_TOOL_PREFIX}-nm" CACHE FILEPATH "" FORCE)
set(CMAKE_OBJCOPY "${EE_TOOL_PREFIX}-objcopy" CACHE FILEPATH "" FORCE)
set(CMAKE_OBJDUMP "${EE_TOOL_PREFIX}-objdump" CACHE FILEPATH "" FORCE)
set(CMAKE_SIZE "${EE_TOOL_PREFIX}-size" CACHE FILEPATH "" FORCE)

set(EE_COMMON_FLAGS "-march=r5900 -G0 -mno-abicalls -fno-pic")
set(CMAKE_C_FLAGS_INIT "${EE_COMMON_FLAGS} -ffreestanding -fno-builtin")
set(CMAKE_CXX_FLAGS_INIT "${EE_COMMON_FLAGS} -ffreestanding -fno-builtin -fno-exceptions -fno-rtti")
set(CMAKE_ASM_FLAGS_INIT "${EE_COMMON_FLAGS}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-nostdlib")

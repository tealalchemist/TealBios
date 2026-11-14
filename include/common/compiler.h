// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#define ALIGN(bytes) __attribute__((aligned(bytes)))
#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))
#define NORETURN __attribute__((noreturn))
#define OFFSETOF(type, member) __builtin_offsetof(type, member)
#define PACKED __attribute__((packed))
#define SECTION(name) __attribute__((section(name)))
#define MAYBE_UNUSED [[maybe_unused]]

#ifdef __cplusplus
#define STATIC_ASSERT(condition, message) static_assert(condition, message)
#define ALIGNOF(type) alignof(type)
#define EXTERN_C_BEGIN extern "C" {
#define EXTERN_C_END }
#else
#define STATIC_ASSERT(condition, message) _Static_assert(condition, message)
#define ALIGNOF(type) _Alignof(type)
#define EXTERN_C_BEGIN
#define EXTERN_C_END
#endif

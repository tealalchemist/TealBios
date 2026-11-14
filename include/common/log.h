// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>

#if defined(EE) == defined(IOP)
#error "Exactly one of EE or IOP must be defined"
#endif

#define LOG_LEVEL_TRACE 0
#define LOG_LEVEL_DEBUG 1
#define LOG_LEVEL_INFO 2
#define LOG_LEVEL_WARNING 3
#define LOG_LEVEL_ERROR 4

#ifndef LOG_MIN_LEVEL
#define LOG_MIN_LEVEL LOG_LEVEL_INFO
#endif

EXTERN_C_BEGIN

#if defined(IOP)
void log_prefix(int level, const char *component);
int iop_kernel_printf(const char *format, ...);
#else
void log_write(int level, const char *component, const char *format, ...);
#endif

EXTERN_C_END

#if defined(IOP)
#define log_emit(level, ...) \
do \
{ \
    log_prefix(level, LOG_COMPONENT); \
    iop_kernel_printf(__VA_ARGS__); \
    iop_kernel_printf("\n"); \
} while (0)
#else
#define log_emit(level, ...) log_write(level, LOG_COMPONENT, __VA_ARGS__)
#endif

#if LOG_MIN_LEVEL <= LOG_LEVEL_TRACE
#define log_trace(...) log_emit(LOG_LEVEL_TRACE, __VA_ARGS__)
#else
#define log_trace(...) ((void)0)
#endif

#if LOG_MIN_LEVEL <= LOG_LEVEL_DEBUG
#define log_debug(...) log_emit(LOG_LEVEL_DEBUG, __VA_ARGS__)
#else
#define log_debug(...) ((void)0)
#endif

#if LOG_MIN_LEVEL <= LOG_LEVEL_INFO
#define log_info(...) log_emit(LOG_LEVEL_INFO, __VA_ARGS__)
#else
#define log_info(...) ((void)0)
#endif

#if LOG_MIN_LEVEL <= LOG_LEVEL_WARNING
#define log_warning(...) log_emit(LOG_LEVEL_WARNING, __VA_ARGS__)
#else
#define log_warning(...) ((void)0)
#endif

#define log_error(...) log_emit(LOG_LEVEL_ERROR, __VA_ARGS__)

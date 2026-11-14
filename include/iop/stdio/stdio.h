// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

extern int printf(const char *format, ...);
extern int getchar();
extern int putchar(int character);
extern int puts(const char *text);
extern char *gets(char *buffer);
extern int fdprintf(int descriptor, const char *format, ...);
extern int fdgetc(int descriptor);
extern int fdputc(int character, int descriptor);
extern int fdputs(const char *text, int descriptor);
extern char *fdgets(char *buffer, int descriptor);

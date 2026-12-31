// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

int iop_ssbusc_initialize();
int iop_ssbusc_set_port_delay(int port, unsigned int value);
int iop_ssbusc_get_port_delay(int port);
int iop_ssbusc_set_port_base(int port, unsigned int value);
int iop_ssbusc_get_port_base(int port);
int iop_ssbusc_set_delay0(unsigned int value);
unsigned int iop_ssbusc_get_delay0();
int iop_ssbusc_set_delay1(unsigned int value);
unsigned int iop_ssbusc_get_delay1();
int iop_ssbusc_set_delay2(unsigned int value);
unsigned int iop_ssbusc_get_delay2();
int iop_ssbusc_set_delay3(unsigned int value);
unsigned int iop_ssbusc_get_delay3();
int iop_ssbusc_set_delay_control(unsigned int value);
unsigned int iop_ssbusc_get_delay_control();

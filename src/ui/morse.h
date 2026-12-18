// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

const char *morse_alnum(char symbol);
int cwb_wait(uint32_t ms);
int cwb_key(const char *text);
void cwb_expand(char *out, int max, const char *text);

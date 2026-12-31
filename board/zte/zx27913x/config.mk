# SPDX-License-Identifier: GPL-2.0+
PLATFORM_CPPFLAGS += -fno-ipa-cp -fno-unwind-tables -fno-asynchronous-unwind-tables
PLATFORM_CPPFLAGS += $(call cc-option,-flto-partition=one)
LDFLAGS_FINAL += --fix-cortex-a53-843419=adr

#!/usr/bin/make -f
# Thumpsten (DPF) - see ../build.sh
# Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later

NAME = thumpsten

FILES_DSP = ThumpstenPlugin.cpp
FILES_UI  = ThumpstenUI.cpp

DPF_PATH       = ../dpf
DPF_TARGET_DIR ?= ../bin
DPF_BUILD_DIR  = ../build

include ../dpf/Makefile.plugins.mk

TARGETS += vst3 clap jack   # jack: standalone program (Windows: WASAPI audio, WinMM MIDI; Linux: JACK)
ifneq ($(MACOS_OR_WINDOWS),true)
TARGETS += lv2_sep
endif

all: $(TARGETS)

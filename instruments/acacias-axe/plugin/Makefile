#!/usr/bin/make -f
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Acacia's Axe, the AX-80 plugin.  DPF is the repository's submodule third_party/dpf, our
# fork Helge666/DPF; the core and the voice model are built by ../tools/build_core.sh into a
# static library.
#
#   make          Linux: VST3, CLAP, standalone (JACK)
#   make win      Windows, cross-compiled with mingw-w64: VST3, CLAP, standalone

NAME = AcaciasAxe

FILES_DSP = AxePlugin.cpp MidiInput.cpp
FILES_UI  = AxeUI.cpp DialogWatch.cpp

DPF_PATH       ?= ../../../third_party/dpf
DPF_BUILD_DIR  ?= $(CURDIR)/build/$(NAME)
DPF_TARGET_DIR ?= $(CURDIR)/bin
include $(DPF_PATH)/Makefile.plugins.mk

CORE_BUILD ?= $(CURDIR)/build/core
CORE_LIB   ?= $(CORE_BUILD)/libax80core.a

BUILD_CXX_FLAGS := -I. -I../core -I../voice $(BUILD_CXX_FLAGS) -std=c++20
LINK_FLAGS      += $(abspath $(CORE_LIB))

ifeq ($(WINDOWS),true)
EXTRA_LIBS      += -lpthread -lwinmm
endif

TARGETS = vst3 clap jack

all:
	@OUT=$(CORE_BUILD) LIB_ONLY=1 bash ../tools/build_core.sh
	@for f in bin/$(NAME).clap bin/$(NAME) bin/$(NAME).vst3/Contents/x86_64-linux/$(NAME).so; do \
		if [ -e "$$f" ] && [ "$(CORE_LIB)" -nt "$$f" ]; then rm -f "$$f"; fi; done
	@$(MAKE) --no-print-directory $(TARGETS)

CROSS_PREFIX ?= x86_64-w64-mingw32-
WIN_BUILD    = $(CURDIR)/build-win
WIN_BIN      = $(CURDIR)/bin-win
WIN_PRODUCTS = $(WIN_BIN)/$(NAME).clap \
               $(WIN_BIN)/$(NAME).vst3/Contents/x86_64-win/$(NAME).vst3 \
               $(WIN_BIN)/$(NAME).exe

win:
	@OUT=$(WIN_BUILD)/core LIB_ONLY=1 CXX=$(CROSS_PREFIX)g++ AR=$(CROSS_PREFIX)ar \
		bash ../tools/build_core.sh
	@for f in $(WIN_PRODUCTS); do \
		if [ -e "$$f" ] && [ "$(WIN_BUILD)/core/libax80core.a" -nt "$$f" ]; then rm -f "$$f"; fi; done
	@$(MAKE) --no-print-directory clap vst3 jack \
		CC=$(CROSS_PREFIX)gcc CXX=$(CROSS_PREFIX)g++ AR=$(CROSS_PREFIX)ar \
		BUILD_DIR_SUFFIX=-win \
		DPF_BUILD_DIR=$(WIN_BUILD)/$(NAME) \
		DPF_TARGET_DIR=$(WIN_BIN) \
		CORE_BUILD=$(WIN_BUILD)/core
	@file $(WIN_PRODUCTS)

.PHONY: all win

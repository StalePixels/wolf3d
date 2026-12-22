# Makefile for wolf3d. This file is yours to edit; sp.py never changes it.
# sp.py keeps banks.mk: the framework's path and the banks with their build rules.
# gitinit2gameshit 0.2.0: the framework version of this project (tools/sp_upgrade.py).

NAME := wolf3d
BUILD_DIR := build

# What the build needs. make stops when a tool is missing, and gets the rest
# itself: the submodules here, the Docker image and the game data below.
# This comes first, because the file lists need the framework.
ifneq ($(MAKECMDGOALS),clean)
TOOLS := git docker python3 curl unzip shasum
MISSING := $(strip $(foreach t,$(TOOLS),$(if $(shell command -v $(t) 2>/dev/null),,$(t))))
ifneq ($(MISSING),)
$(error Install these first: $(MISSING))
endif
SUBMODULE_FILES := lib/gitinit2gameshit/AGENTS.md lib/id-wolf3d/WOLFSRC/OBJ/GAMEPAL.OBJ
sp_absent = $(strip $(foreach f,$(SUBMODULE_FILES),$(shell test -f $(f) || echo $(f))))
ifneq ($(sp_absent),)
$(info   GET   submodules)
$(shell git submodule update --init >&2)
ifneq ($(sp_absent),)
$(error Cannot get the submodules: $(sp_absent) is missing)
endif
endif
endif

# Each build type, debug or release, has its own folder in build/, with its
# objects and the link's files in tmp/. A change of type never needs make clean:
# each type builds only what changed in its own folder. make release sets it.
BUILD_TYPE ?= debug
ifeq ($(filter debug release,$(BUILD_TYPE)),)
$(error BUILD_TYPE is debug or release, not $(BUILD_TYPE))
endif
OUT_DIR := $(BUILD_DIR)/$(BUILD_TYPE)
TMP_DIR := $(OUT_DIR)/tmp

# File lists. A .lst names one file per line, with its path relative to the
# .lst. A line @other.lst takes in another list, with its path relative to the
# list that names it. The framework has a list for each library function: its
# file and the lists of everything it calls. A list called NAME_main.lst holds
# code that must link in main memory: main memory takes every one that any
# list reaches. A bank or page leaves out every file that main memory has, and
# calls the copy in main memory.
# Defined before banks.mk: make expands a rule's prerequisites when it reads the rule.
#   sp_lst_read:   the lines of a list, read once; make stops when it is missing.
#   sp_lst_expand: the files of a list and of the lists it takes in, as absolute paths.
#   sp_lst_lists:  a list and every list it takes in, as absolute paths.
#   sp_lst_srcs:   the files of a list, each once, relative to the project when inside it.
#   sp_lst_files:  what a list's object depends on: its lists and its files.
sp_lst_cat = $(if $(wildcard $(1)),$(shell cat $(1)),$(error the file list $(1) is missing))
sp_lst_read = $(if $(filter undefined,$(origin sp_lst_cache_$(abspath $(1)))),$(eval sp_lst_cache_$(abspath $(1)) := $(call sp_lst_cat,$(1))))$(sp_lst_cache_$(abspath $(1)))
sp_lst_expand = $(foreach l,$(call sp_lst_read,$(1)),$(if $(filter @%,$(l)),$(call sp_lst_expand,$(dir $(1))$(patsubst @%,%,$(l))),$(abspath $(dir $(1))$(l))))
sp_lst_lists = $(abspath $(1)) $(foreach l,$(call sp_lst_read,$(1)),$(if $(filter @%,$(l)),$(call sp_lst_lists,$(dir $(1))$(patsubst @%,%,$(l)))))
sp_uniq = $(if $(1),$(firstword $(1)) $(call sp_uniq,$(filter-out $(firstword $(1)),$(1))))
sp_rel = $(patsubst $(CURDIR)/%,%,$(1))
sp_lst_srcs = $(call sp_rel,$(call sp_uniq,$(call sp_lst_expand,$(1))))
sp_lst_files = $(call sp_rel,$(call sp_lst_lists,$(1))) $(call sp_lst_srcs,$(1))

# A change to a header (the project's or the framework's), the pragmas or the build
# files compiles everything again. SP_LIB is set in banks.mk, so DEPS uses =, not :=.
DEPS = $(wildcard src/*.h src/*/*.h $(SP_LIB)/src/*/*.h) zpragma.inc banks.mk Makefile

# banks.mk has rules of its own, so name the default target first.
.DEFAULT_GOAL := all
include banks.mk

# The files that each list compiles: SP_SRCS_main, and SP_SRCS_NAME for each
# bank and page. Main memory has src/main.lst and every *_main.lst that any
# list reaches. A file can be in one bank or page only: in two, the link finds
# it twice, and code in a bank cannot call into another bank.
SP_LIST_NAMES := main $(SP_BANK_NAMES) $(SP_PAGE_NAMES)
sp_lst_of = $(if $(filter main,$(1)),src/main.lst,src/$(1)/$(1).lst)
SP_MAIN_LISTS := $(filter %_main.lst,$(call sp_uniq,$(foreach n,$(SP_LIST_NAMES),$(call sp_lst_lists,$(call sp_lst_of,$(n))))))
SP_SRCS_main := $(call sp_rel,$(call sp_uniq,$(call sp_lst_expand,src/main.lst) $(foreach m,$(SP_MAIN_LISTS),$(call sp_lst_expand,$(m)))))
$(foreach n,$(SP_BANK_NAMES) $(SP_PAGE_NAMES),$(eval SP_SRCS_$(n) := $(filter-out $(SP_SRCS_main),$(call sp_lst_srcs,$(call sp_lst_of,$(n))))))
sp_dup = $(firstword $(filter $(SP_SRCS_$(1)),$(SP_SRCS_$(2))))
$(foreach a,$(SP_BANK_NAMES) $(SP_PAGE_NAMES),$(foreach b,$(SP_BANK_NAMES) $(SP_PAGE_NAMES),$(if $(filter-out $(a),$(b)),$(if $(call sp_dup,$(a),$(b)),$(error $(call sp_dup,$(a),$(b)) is in two lists, $(call sp_lst_of,$(a)) and $(call sp_lst_of,$(b)), directly or through their @ lines. Code in one bank or page cannot call into another. Put the function that brings it in main memory, or put both functions in the same bank or page)))))

# z88dk runs in its Docker image. The project, and the framework when it is
# outside the project, are mounted at the same paths as on the host.
Z88DK_IMAGE ?= z88dk/z88dk:latest
SP_LIB_ABS := $(abspath $(SP_LIB))
SP_LIB_MOUNT := $(if $(filter $(CURDIR)/%,$(SP_LIB_ABS)),,-v $(SP_LIB_ABS):$(SP_LIB_ABS))
Z88DK_RUN = docker run --rm --user $(shell id -u):$(shell id -g) -e HOME=/tmp \
	-v $(CURDIR):$(CURDIR) $(SP_LIB_MOUNT) -w $(1) $(Z88DK_IMAGE)

# make prints one short line per step; make V=1 prints the full commands.
ifeq ($(V),1)
Q :=
SAY := @true
else
Q := @
SAY := @echo
endif

CC = $(call Z88DK_RUN,$(CURDIR)) zcc
# The release build sets the deeper register allocator search. That search makes
# compiling much slower.
OPT_FLAGS := $(if $(filter release,$(BUILD_TYPE)),--max-allocs-per-node200000)
CFLAGS = +zxn -vn -startup=31 -clib=sdcc_iy -SO3 --opt-code-size $(OPT_FLAGS) \
	-I$(SP_LIB_ABS)/src -pragma-include:$(CURDIR)/zpragma.inc $(SP_PRAGMAS)


# id's palette, from the submodule of id's source release.
GAMEPAL := lib/id-wolf3d/WOLFSRC/OBJ/GAMEPAL.OBJ

# The game data: the .WL1 files of the v1.4 shareware release, downloaded into
# data/. make gets the missing ones first; no code depends on them. make clean
# keeps them. The program reads them on the SD card, from the folder of the NEX.
DATA_URL := https://archive.org/download/wolf3dsw/wolf3dsw.zip
DATA_SHA256 := 76ee5e73e7d6341aefff620989bb5f828e9d295982afd5415b62dee7fe54eb64
DATA_DIR := data
DATA_ZIP := $(DATA_DIR)/wolf3dsw.zip
DATA_FILES := $(addprefix $(DATA_DIR)/,AUDIOHED.WL1 AUDIOT.WL1 GAMEMAPS.WL1 \
	MAPHEAD.WL1 VGADICT.WL1 VGAGRAPH.WL1 VGAHEAD.WL1 VSWAP.WL1)

$(DATA_ZIP):
	$(SAY) "  GET   $(DATA_URL)"
	$(Q)mkdir -p $(DATA_DIR)
	$(Q)curl -fsSL --retry 3 -o $@.part $(DATA_URL)
	$(Q)echo "$(DATA_SHA256)  $@.part" | shasum -a 256 -c - >/dev/null
	$(Q)mv $@.part $@

$(DATA_FILES): $(DATA_ZIP)
	$(SAY) "  DATA  $@"
	$(Q)unzip -q -o -j $(DATA_ZIP) $(notdir $@) -d $(DATA_DIR)
	$(Q)touch $@

.PHONY: data
data: $(DATA_FILES)

# Files made by the tools in tools/, into build/gen.
GEN_DIR := $(BUILD_DIR)/gen

$(GEN_DIR)/gamepal.c: tools/gamepal.py $(GAMEPAL)
	$(SAY) "  GEN   $@"
	$(Q)mkdir -p $(GEN_DIR)
	$(Q)python3 -I tools/gamepal.py $(GAMEPAL) $@

$(GEN_DIR)/sintab.c: tools/sintab.py
	$(SAY) "  GEN   $@"
	$(Q)mkdir -p $(GEN_DIR)
	$(Q)python3 -I tools/sintab.py $@

.PHONY: all release dirs clean
all: data $(OUT_DIR)/$(NAME).nex

release:
	$(Q)$(MAKE) all BUILD_TYPE=release

dirs:
	$(Q)mkdir -p $(TMP_DIR)
	$(Q)docker image inspect $(Z88DK_IMAGE) >/dev/null 2>&1 || docker pull $(Z88DK_IMAGE)

$(TMP_DIR)/main.o: $(call sp_lst_files,src/main.lst) $(call sp_rel,$(SP_MAIN_LISTS)) $(SP_SRCS_main) $(SP_ASSETS_main) $(DEPS) | dirs
	$(SAY) "  CC    main memory (src/main.lst)"
	$(Q)$(CC) $(CFLAGS) -c $(SP_SRCS_main) -o$@

# The link runs inside TMP_DIR, where appmake writes the NEX and the bank files.
$(OUT_DIR)/$(NAME).nex: $(TMP_DIR)/main.o $(SP_BANK_OBJS)
	$(SAY) "  LINK  $@"
	$(Q)rm -f $(TMP_DIR)/$(NAME)_*.bin
	$(Q)$(call Z88DK_RUN,$(abspath $(TMP_DIR))) zcc $(CFLAGS) -m main.o $(notdir $(SP_BANK_OBJS)) \
		-o$(NAME) -create-app -subtype=nex -Cz"--clean --fullsize --main-fence 0xC000 --nex-2mb"
	$(Q)mv $(TMP_DIR)/$(NAME).nex $@

clean:
	rm -rf $(BUILD_DIR) zcc_opt.def

.DELETE_ON_ERROR:

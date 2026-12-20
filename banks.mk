# banks.mk: written by sp.py. Do not edit it by hand; run sp.py to change it.

# The bank rules use the file list code of the Makefile that sp.py new writes.
ifndef sp_lst_srcs
$(error banks.mk needs the Makefile of framework 0.2.0 or later. Run tools/sp_upgrade.py of the framework in this folder)
endif

SP_TYPE := nex
SP_LIB := lib/gitinit2gameshit
SP_CORE := 3.03.03
SP_BANK_NAMES := load render game hud
SP_BANK_load := 18
SP_BANK_render := 19
SP_BANK_game := 20
SP_BANK_hud := 21
SP_PAGE_NAMES := 

SP_PRAGMAS := -DSP_CORE_REQUIRED=0x030303 -pragma-define:CRT_CORE_VERSION=303003

# Output settings for the bank rules; the Makefile sets them (make V=1 prints full commands).
Q ?= @
SAY ?= @echo

# Data files placed by sp.py asset add: a change to one compiles its list again.
SP_ASSETS_main := 
SP_ASSETS_load := 
SP_ASSETS_render := 
SP_ASSETS_game := 
SP_ASSETS_hud := 

# A bank is compiled only when its list has a file that main memory does not.
# SP_SRCS_NAME is set in the Makefile, after it includes banks.mk.
SP_BANK_OBJS =

# Bank load: 16K bank 18, at 0xC000 when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_load)),$(TMP_DIR)/bank_load.o)
$(TMP_DIR)/bank_load.o: $(call sp_lst_files,src/load/load.lst) $(SP_ASSETS_load) $(DEPS) | dirs
	$(SAY) "  CC    bank load (src/load/load.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_18 --constsegBANK_18 \
		--datasegBANK_18 --bsssegBANK_18 \
		$(SP_SRCS_load) -o$@

# Bank render: 16K bank 19, at 0xC000 when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_render)),$(TMP_DIR)/bank_render.o)
$(TMP_DIR)/bank_render.o: $(call sp_lst_files,src/render/render.lst) $(SP_ASSETS_render) $(DEPS) | dirs
	$(SAY) "  CC    bank render (src/render/render.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_19 --constsegBANK_19 \
		--datasegBANK_19 --bsssegBANK_19 \
		$(SP_SRCS_render) -o$@

# Bank game: 16K bank 20, at 0xC000 when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_game)),$(TMP_DIR)/bank_game.o)
$(TMP_DIR)/bank_game.o: $(call sp_lst_files,src/game/game.lst) $(SP_ASSETS_game) $(DEPS) | dirs
	$(SAY) "  CC    bank game (src/game/game.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_20 --constsegBANK_20 \
		--datasegBANK_20 --bsssegBANK_20 \
		$(SP_SRCS_game) -o$@

# Bank hud: 16K bank 21, at 0xC000 when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_hud)),$(TMP_DIR)/bank_hud.o)
$(TMP_DIR)/bank_hud.o: $(call sp_lst_files,src/hud/hud.lst) $(SP_ASSETS_hud) $(DEPS) | dirs
	$(SAY) "  CC    bank hud (src/hud/hud.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_21 --constsegBANK_21 \
		--datasegBANK_21 --bsssegBANK_21 \
		$(SP_SRCS_hud) -o$@

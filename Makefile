.DEFAULT_GOAL := all
SRC_DIR := $(CURDIR)
ROOT_DIR ?= $(abspath ../..)
include $(ROOT_DIR)/mk/toolchain.mk
# KERNEL_TREE — дерево ядра. Обычно это ROOT_DIR, но когда нас собирает Test-DIST,
# ROOT_DIR = дистрибутив (там vim/tcc/curl/pkg), а ядро лежит в PUREC_ROOT.
KERNEL_TREE := $(or $(PUREC_ROOT),$(ROOT_DIR))
CPPFLAGS += -I$(KERNEL_TREE)/src

OBJ_DIR := $(BIN_DIR)/obj/programs
PROGRAM_DIR := $(BIN_DIR)/programs
LIB_DIR := $(BIN_DIR)/lib
LIBPUREC := $(LIB_DIR)/libpurec.a
LIBPUREFS := $(LIB_DIR)/libpurefs.a
LIBPUREAUDIO := $(LIB_DIR)/libpureaudio.a
LIBPURECRYPT := $(LIB_DIR)/libpurecrypt.a
CRYPT_DIR := $(KERNEL_TREE)/libxcrypt
# Куда libxcrypt кладёт свои объекты (дистрибутив уводит их в свой bin/).
CRYPT_BUILD ?= $(CRYPT_DIR)/build
LINKER_SCRIPT := $(KERNEL_TREE)/linker-userspace.ld

PLAIN_SOURCES := \
	init/main.c \
	initctl/main.c \
	installer/main.c \
	getty/main.c \
	system/main.c \
	system/commands.c \
	system/filesystem.c \
	system/system.c \
	system/path.c
LUA_SOURCES := \
	lua/lapi.c \
	lua/lcode.c \
	lua/lctype.c \
	lua/ldebug.c \
	lua/ldo.c \
	lua/ldump.c \
	lua/lfunc.c \
	lua/lgc.c \
	lua/linit-purec.c \
	lua/llex.c \
	lua/lmem.c \
	lua/lobject.c \
	lua/lopcodes.c \
	lua/lparser.c \
	lua/lstate.c \
	lua/lstring.c \
	lua/ltable.c \
	lua/ltm.c \
	lua/lundump.c \
	lua/lvm.c \
	lua/lzio.c \
	lua/lauxlib.c \
	lua/lbaselib.c \
	lua/lcorolib.c \
	lua/ldblib.c \
	lua/liolib.c \
	lua/loslib.c \
	lua/lstrlib.c \
	lua/ltablib.c \
	lua/lutf8lib.c \
	lua/loadlib.c \
	lua/lua.c \
	lua/purec_lua_readline.c
GENERAL_SOURCES := \
	accounts/accounts.c \
	accounts/accounts_core.c \
  	fputest/main.c \
	utils/mkfs/mkfs.c \
 	battery/battery.c \
 	burn/main.c \
 	utils/test/eat/main.c \
 	cpuinfo/main.c \
 	hddcheck/main.c
GENERAL_CPP_SOURCES := 
UTILS := ls cat cp mv rm mkdir rmdir touch chmod stat find tree du df install realpath basename dirname \
	grep head tail wc sort uniq cut tr tee cmp diff nl rev seq yes xargs xxd \
	echo pwd env uname whoami id hostname date uptime sleep true false kill ps free which \
	clear reboot ping man less help cd ip host ss chvt tty fdisk iwxctl blkid mkinitcpio sync ldd ldconfig ln readlink unshare nsenter mount umount pci
UTIL_LIB_OBJECTS := $(OBJ_DIR)/utils/lib/common.o $(OBJ_DIR)/utils/lib/pager.o $(OBJ_DIR)/utils/lib/fileops.o
UTIL_OBJECTS := $(foreach u,$(UTILS),$(OBJ_DIR)/utils/$(u)/$(u).o) $(UTIL_LIB_OBJECTS) $(OBJ_DIR)/utils/trace/trace.o
TRACELIB_OBJ := $(OBJ_DIR)/tracelib/sysnames.o
UTIL_TARGETS := $(UTILS:%=$(PROGRAM_DIR)/%)
PLAIN_OBJECTS := $(PLAIN_SOURCES:%.c=$(OBJ_DIR)/%.o)
GENERAL_OBJECTS := $(GENERAL_SOURCES:%.c=$(OBJ_DIR)/%.o)
GENERAL_CPP_OBJECTS := $(GENERAL_CPP_SOURCES:%.cpp=$(OBJ_DIR)/%.o)
LUA_OBJECTS := $(LUA_SOURCES:%.c=$(OBJ_DIR)/%.o)
TARGETS := \
	$(PROGRAM_DIR)/init \
	$(PROGRAM_DIR)/initctl \
	$(PROGRAM_DIR)/getty \
	$(PROGRAM_DIR)/system \
  	$(PROGRAM_DIR)/sh \
  	$(PROGRAM_DIR)/netd \
  	$(PROGRAM_DIR)/resolved \
  	$(PROGRAM_DIR)/ntpd \
  	$(PROGRAM_DIR)/dhcpc \
  	$(PROGRAM_DIR)/journalctl \
	$(PROGRAM_DIR)/mkfs \
 	$(PROGRAM_DIR)/battery \
 	$(PROGRAM_DIR)/cpuinfo \
 	$(PROGRAM_DIR)/hddcheck \
	$(PROGRAM_DIR)/trace \
	$(UTIL_TARGETS) \
	$(PROGRAM_DIR)/sudo \
	$(PROGRAM_DIR)/visudo \
	$(PROGRAM_DIR)/emergency

EXTRA_TARGETS := $(PROGRAM_DIR)/installer $(PROGRAM_DIR)/httpsget $(PROGRAM_DIR)/monitor $(PROGRAM_DIR)/strace \
	$(PROGRAM_DIR)/hello $(PROGRAM_DIR)/forktest $(PROGRAM_DIR)/proctest $(PROGRAM_DIR)/thrtest $(PROGRAM_DIR)/posixtest $(PROGRAM_DIR)/fbtest $(PROGRAM_DIR)/udptest $(PROGRAM_DIR)/memhog $(PROGRAM_DIR)/memtest $(PROGRAM_DIR)/httpget $(PROGRAM_DIR)/fputest $(PROGRAM_DIR)/burn $(PROGRAM_DIR)/eat

PORT_TARGETS := $(PROGRAM_DIR)/lua
	
TCC_PRESENT := $(wildcard $(ROOT_DIR)/tcc/libtcc.c)
ifneq ($(TCC_PRESENT),)
PORT_TARGETS += $(PROGRAM_DIR)/tcc
endif

VIM_DIR := $(ROOT_DIR)/vim/src
VIM_PRESENT := $(wildcard $(VIM_DIR)/vim.h)
ifneq ($(VIM_PRESENT),)
VIM_SOURCES := alloc arabic arglist autocmd beval blob blowfish buffer change \
	charset cindent clientserver clipboard cmdexpand cmdhist crypt crypt_zip \
	debugger dict diff digraph drawline drawscreen edit eval evalbuffer \
	evalfunc evalvars evalwindow ex_cmds ex_cmds2 ex_docmd ex_eval ex_getln \
	fileio filepath findfile float fold fuzzy getchar gc hardcopy \
	hardcopy_postscript hashtab help highlight if_cscope indent insexpand json \
	linematch list locale logfile main map mark match mbyte memfile memline \
	menu message misc1 misc2 mouse move normal ops option optionstr os_unix \
	popupmenu popupwin profiler pty quickfix regexp register screen scriptfile \
	search session sha256 sign spell spellfile spellsuggest strings syntax \
	tabpanel tag term terminal testing textformat textobject textprop time \
	tuple typval ui undo usercmd userfunc version vim9class vim9cmds \
	vim9compile vim9execute vim9expr vim9generics vim9instr vim9script \
	vim9type viminfo window bufwrite
VIM_OBJECTS := $(VIM_SOURCES:%=$(OBJ_DIR)/vim/%.o) $(OBJ_DIR)/vim/pathdef.o \
	$(OBJ_DIR)/vim/purec_compat.o
VIM_CFLAGS := -I$(VIM_DIR) -I$(VIM_DIR)/proto -I$(ROOT_DIR)/mk/vim \
	-I$(LIBC_DIR)/include/hosted -DHAVE_CONFIG_H -w
PORT_TARGETS += $(PROGRAM_DIR)/vim
-include $(VIM_OBJECTS:.o=.d)
endif

VERSION := $(shell cat $(SRC_DIR)/VERSION)
PKGREL ?= 1
REPO_DIR ?= $(BIN_DIR)/core-repo
SIGN_KEY ?= $(HOME)/.config/purec-pkg/signing.pem
PKG_DIR := $(ROOT_DIR)/programs/purec-os-pkg

.NOTPARALLEL:
.PHONY: all ports extra packages FORCE
FORCE:

$(PROGRAM_DIR)/monitor: FORCE
	$(MAKE) -C $(SRC_DIR)/monitor ROOT_DIR=$(ROOT_DIR)

all: $(TARGETS)

packages: all
	@if test -f $(PKG_DIR)/Makefile; then $(MAKE) -C $(PKG_DIR) package; fi
	python3 $(SRC_DIR)/mkpackages.py --root $(KERNEL_TREE) --dist $(ROOT_DIR) --programs $(PROGRAM_DIR) --conf $(SRC_DIR)/packages.conf --bin $(BIN_DIR) \
		--version $(VERSION) --pkgrel $(PKGREL) --out $(REPO_DIR) --sign-key $(SIGN_KEY)
	@if test -d $(BIN_DIR)/repo; then cp $(BIN_DIR)/repo/pkg-*.pkg.tar.gz* $(REPO_DIR)/ 2>/dev/null || true; fi
	@ls $(REPO_DIR)

ports: $(PORT_TARGETS)

extra: $(EXTRA_TARGETS)

-include $(PLAIN_OBJECTS:.o=.d) $(GENERAL_OBJECTS:.o=.d) $(GENERAL_CPP_OBJECTS:.o=.d) $(LUA_OBJECTS:.o=.d) $(OBJ_DIR)/tcc/tcc.d

$(GENERAL_OBJECTS): PRIVATE_CFLAGS :=
$(GENERAL_CPP_OBJECTS): PRIVATE_CXXFLAGS := -std=c++20 -fno-exceptions -fno-rtti
$(LUA_OBJECTS): PRIVATE_CFLAGS := -DLUA_ANSI -I$(LIBC_DIR)/include/hosted -include $(SRC_DIR)/lua/purec_lua_readline.h

$(LIBPUREC):
	$(MAKE) -C $(LIBC_DIR)

$(LIB_DIR)/libpurec.so $(LIB_DIR)/ld-purec.so.1 $(DYN_LD_STUB):
	$(MAKE) -C $(LIBC_DIR)

PIE_LD_SCRIPT := $(KERNEL_TREE)/linker-userspace-pie.ld
PIE_INTERP_SCRIPT := $(KERNEL_TREE)/linker-userspace-pie-interp.ld
DYN_TARGETS := $(PROGRAM_DIR)/echo-dyn $(PROGRAM_DIR)/dltest-dyn $(LIB_DIR)/libdltest.so $(LIB_DIR)/libdltest2.so
EXTRA_TARGETS += $(DYN_TARGETS)
extra: $(DYN_TARGETS)
CRYPT_SO_REAL := $(LIB_DIR)/libpurecrypt.so.$(LIBPURECRYPT_SOVER)
CRYPT_SO_TARGETS := $(CRYPT_SO_REAL) $(LIB_DIR)/libpurecrypt.so.$(LIBPURECRYPT_SOMAJOR) $(LIB_DIR)/libpurecrypt.so
all: $(CRYPT_SO_TARGETS)

$(CRYPT_SO_REAL):
	$(MAKE) -C $(CRYPT_DIR) shared SOMAJOR=$(LIBPURECRYPT_SOMAJOR) SOVER=$(LIBPURECRYPT_SOVER) CROSS=$(CROSS) BUILD=$(CRYPT_BUILD)
	@mkdir -p $(@D)
	cp $(CRYPT_BUILD)/libpurecrypt.so.$(LIBPURECRYPT_SOVER) $@

$(LIB_DIR)/libpurecrypt.so.$(LIBPURECRYPT_SOMAJOR): $(CRYPT_SO_REAL)
	ln -sf $(notdir $<) $@

$(LIB_DIR)/libpurecrypt.so: $(LIB_DIR)/libpurecrypt.so.$(LIBPURECRYPT_SOMAJOR)
	ln -sf $(notdir $<) $@

DYN_DEPS := $(LIB_DIR)/libpurec.so $(LIB_DIR)/ld-purec.so.1 $(LIB_DIR)/crt0-pic.o

$(LIB_DIR)/crt0-pic.o:
	$(MAKE) -C $(LIBC_DIR)

$(PROGRAM_DIR)/echo-dyn: $(OBJ_DIR)/echo/echo-pic.o $(DYN_DEPS) $(PIE_INTERP_SCRIPT)
	@mkdir -p $(@D)
	$(LD) $(DYN_EXE_LDFLAGS) -o $@ $(OBJ_DIR)/echo/echo-pic.o $(DYN_LIBPUREC)

$(OBJ_DIR)/echo/echo-pic.o: $(SRC_DIR)/utils/test/echo_dyn/echo.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(DYN_CFLAGS) -c $< -o $@

$(OBJ_DIR)/dltest/%-pic.o: $(SRC_DIR)/dltest/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(DYN_CFLAGS) -c $< -o $@

$(LIB_DIR)/libdltest.so: $(OBJ_DIR)/dltest/libdltest-pic.o $(LIB_DIR)/libpurec.so
	@mkdir -p $(@D)
	$(LD) $(SHLIB_LDFLAGS) $(call SHLIB_SONAME,libdltest.so) -L$(DYN_LIB_DIR) -o $@ $(OBJ_DIR)/dltest/libdltest-pic.o $(DYN_LIBPUREC)

$(LIB_DIR)/libdltest2.so: $(OBJ_DIR)/dltest/libdltest2-pic.o $(LIB_DIR)/libdltest.so
	@mkdir -p $(@D)
	$(LD) $(SHLIB_LDFLAGS) $(call SHLIB_SONAME,libdltest2.so) -o $@ $(OBJ_DIR)/dltest/libdltest2-pic.o $(LIB_DIR)/libdltest.so

$(PROGRAM_DIR)/dltest-dyn: $(OBJ_DIR)/dltest/main-pic.o $(DYN_DEPS) $(PIE_INTERP_SCRIPT)
	@mkdir -p $(@D)
	$(LD) $(DYN_EXE_LDFLAGS) -o $@ $(DYN_CRT0) $(OBJ_DIR)/dltest/main-pic.o $(DYN_LIBPUREC)

-include $(UTIL_OBJECTS:.o=.d)

$(UTIL_OBJECTS): $(OBJ_DIR)/utils/%.o: $(SRC_DIR)/utils/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

EMERGENCY_APPLETS := ls cat mount umount blkid fdisk mkinitcpio reboot
EMERGENCY_APPLET_OBJECTS := $(EMERGENCY_APPLETS:%=$(OBJ_DIR)/emergency/applet-%.o)
EMERGENCY_OBJECTS := $(OBJ_DIR)/emergency/main.o $(EMERGENCY_APPLET_OBJECTS)

$(OBJ_DIR)/emergency/main.o: $(SRC_DIR)/emergency/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

define EMERGENCY_APPLET_RULE
$(OBJ_DIR)/emergency/applet-$(1).o: $(SRC_DIR)/utils/$(1)/$(1).c
	@mkdir -p $$(@D)
	$$(CC) $$(CPPFLAGS) -I$$(LIBC_DIR)/include/hosted -Dmain=$(1)_main $$(DEPFLAGS) $$(USER_CFLAGS) -c $$< -o $$@
endef
$(foreach a,$(EMERGENCY_APPLETS),$(eval $(call EMERGENCY_APPLET_RULE,$(a))))

-include $(EMERGENCY_OBJECTS:.o=.d)

$(PROGRAM_DIR)/emergency: $(EMERGENCY_OBJECTS) $(UTIL_LIB_OBJECTS) $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -S -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(EMERGENCY_OBJECTS) $(UTIL_LIB_OBJECTS) $(LIBPUREFS) $(LIBPUREC)

SUDO_OBJECTS := $(OBJ_DIR)/utils/sudo/sudo.o $(OBJ_DIR)/utils/sudo/sudoers.o
VISUDO_OBJECTS := $(OBJ_DIR)/utils/visudo/visudo.o $(OBJ_DIR)/utils/sudo/sudoers.o

$(SUDO_OBJECTS) $(VISUDO_OBJECTS): $(OBJ_DIR)/utils/%.o: $(SRC_DIR)/utils/%.c $(SRC_DIR)/utils/sudo/sudoers.h
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted -I$(CRYPT_DIR)/include $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/sudo: $(SUDO_OBJECTS) $(LIB_DIR)/crt0.o $(LIBPURECRYPT) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -S -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(SUDO_OBJECTS) $(LIBPURECRYPT) $(LIBPUREC)

$(PROGRAM_DIR)/visudo: $(VISUDO_OBJECTS) $(LIB_DIR)/crt0.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -S -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(VISUDO_OBJECTS) $(LIBPUREC)

define UTIL_RULE
$(PROGRAM_DIR)/$(1): $(OBJ_DIR)/utils/$(1)/$(1).o $(UTIL_LIB_OBJECTS) $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $$(@D)
	$(LD) -S -T $(LINKER_SCRIPT) -o $$@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/utils/$(1)/$(1).o $(UTIL_LIB_OBJECTS) $(LIBPUREFS) $(LIBPUREC)
endef
$(foreach u,$(UTILS),$(eval $(call UTIL_RULE,$(u))))

-include $(TRACELIB_OBJ:.o=.d)

$(TRACELIB_OBJ): $(SRC_DIR)/tracelib/sysnames.c $(SRC_DIR)/tracelib/sysnames_table.inc
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/trace: $(OBJ_DIR)/utils/trace/trace.o $(TRACELIB_OBJ) $(UTIL_LIB_OBJECTS) $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -S -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/utils/trace/trace.o $(TRACELIB_OBJ) $(UTIL_LIB_OBJECTS) $(LIBPUREFS) $(LIBPUREC)

$(PROGRAM_DIR)/strace: FORCE $(TRACELIB_OBJ)
	$(MAKE) -C $(SRC_DIR)/strace ROOT_DIR=$(ROOT_DIR) TRACELIB_OBJ=$(TRACELIB_OBJ)

$(LIBPUREFS):
	$(MAKE) -C $(KERNEL_TREE)/src/libfs

$(OBJ_DIR)/accounts/install_accounts.o: $(KERNEL_TREE)/src/kernel/install/install_accounts.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(LIBPURECRYPT):
	$(MAKE) -C $(CRYPT_DIR) BUILD=$(CRYPT_BUILD)
	@mkdir -p $(LIB_DIR)
	cp $(CRYPT_BUILD)/libpurecrypt.a $@

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(CRYPT_DIR)/include  $(DEPFLAGS) $(USER_CFLAGS) $(PRIVATE_CFLAGS) -c $< -o $@

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS)  $(DEPFLAGS) $(USER_CFLAGS) $(PRIVATE_CXXFLAGS) -c $< -o $@

KERNEL_TREE := $(or $(PUREC_ROOT),$(ROOT_DIR))
$(OBJ_DIR)/init/bugcheck_codes.o: $(KERNEL_TREE)/src/kernel/postmortem/bugcheck_codes.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

INIT_OBJECTS := $(OBJ_DIR)/init/main.o $(OBJ_DIR)/init/crash.o $(OBJ_DIR)/init/bugcheck_codes.o

$(PROGRAM_DIR)/init: $(INIT_OBJECTS) $(LIB_DIR)/crt0.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(INIT_OBJECTS) $(LIBPUREC)

$(PROGRAM_DIR)/initctl: $(OBJ_DIR)/initctl/main.o $(LIB_DIR)/crt0.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/initctl/main.o $(LIBPUREC)

$(PROGRAM_DIR)/installer: $(OBJ_DIR)/installer/main.o $(OBJ_DIR)/accounts/accounts.o $(OBJ_DIR)/accounts/accounts_core.o $(LIB_DIR)/crt0.o $(LIBPURECRYPT) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/installer/main.o $(OBJ_DIR)/accounts/accounts.o $(OBJ_DIR)/accounts/accounts_core.o $(LIBPURECRYPT) $(LIBPUREC)

$(PROGRAM_DIR)/getty: $(OBJ_DIR)/getty/main.o $(OBJ_DIR)/accounts/accounts.o $(OBJ_DIR)/accounts/accounts_core.o $(LIB_DIR)/crt0.o $(LIBPURECRYPT) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/getty/main.o $(OBJ_DIR)/accounts/accounts.o $(OBJ_DIR)/accounts/accounts_core.o $(LIBPURECRYPT) $(LIBPUREC)

$(PROGRAM_DIR)/system: $(OBJ_DIR)/system/main.o $(OBJ_DIR)/system/commands.o $(OBJ_DIR)/system/filesystem.o $(OBJ_DIR)/system/system.o $(OBJ_DIR)/system/path.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(filter-out $(LINKER_SCRIPT),$^)

$(PROGRAM_DIR)/fputest: $(OBJ_DIR)/fputest/main.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(filter-out $(LINKER_SCRIPT),$^)

$(PROGRAM_DIR)/burn: $(OBJ_DIR)/burn/main.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(filter-out $(LINKER_SCRIPT),$^)

$(PROGRAM_DIR)/eat: $(OBJ_DIR)/utils/test/eat/main.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(filter-out $(LINKER_SCRIPT),$^)

$(PROGRAM_DIR)/mkfs: $(OBJ_DIR)/utils/mkfs/mkfs.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(filter-out $(LINKER_SCRIPT),$^)

$(PROGRAM_DIR)/battery: $(OBJ_DIR)/battery/battery.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(filter-out $(LINKER_SCRIPT),$^)

$(PROGRAM_DIR)/cpuinfo: $(OBJ_DIR)/cpuinfo/main.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(filter-out $(LINKER_SCRIPT),$^)

$(PROGRAM_DIR)/hddcheck: $(OBJ_DIR)/hddcheck/main.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(filter-out $(LINKER_SCRIPT),$^)

ifneq ($(TCC_PRESENT),)
TCC_PATCH_MARK := TCC_TARGET_PUREC
$(OBJ_DIR)/tcc/.patched: $(ROOT_DIR)/mk/tcc/purec-target.patch
	@mkdir -p $(@D)
	if ! grep -q "$(TCC_PATCH_MARK)" $(ROOT_DIR)/tcc/tccelf.c 2>/dev/null; then \
		patch -N --forward -p1 -d $(ROOT_DIR)/tcc < $(ROOT_DIR)/mk/tcc/purec-target.patch; \
	fi
	@touch $@

TCC_STATIC_MARK := TCC_PUREC_STATIC_DEFAULT
$(OBJ_DIR)/tcc/.patched-static: $(ROOT_DIR)/mk/tcc/purec-static.patch $(OBJ_DIR)/tcc/.patched
	@mkdir -p $(@D)
	if ! grep -qF "$(TCC_STATIC_MARK)" $(ROOT_DIR)/tcc/libtcc.c 2>/dev/null; then \
		patch --forward -p1 -d $(ROOT_DIR)/tcc < $(ROOT_DIR)/mk/tcc/purec-static.patch; \
	fi
	@touch $@

$(OBJ_DIR)/tcc/tcc.o: $(ROOT_DIR)/tcc/tcc.c $(ROOT_DIR)/mk/tcc/config.h $(OBJ_DIR)/tcc/.patched $(OBJ_DIR)/tcc/.patched-static
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(ROOT_DIR)/tcc -I$(ROOT_DIR)/mk/tcc -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -DTCC_TARGET_X86_64 -DTCC_TARGET_PUREC -c $< -o $@

$(PROGRAM_DIR)/tcc: $(OBJ_DIR)/tcc/tcc.o $(LIB_DIR)/crt0.o $(LIBPUREC) $(LIB_DIR)/tcc/libtcc1.a $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/tcc/tcc.o $(LIBPUREC)

TCCRT_DIR := $(ROOT_DIR)/tcc/lib
TCCRT_OBJ_DIR := $(OBJ_DIR)/tcc/rt
TCCRT_LIB := $(LIB_DIR)/tcc/libtcc1.a
TCCRT_OBJECTS := $(TCCRT_OBJ_DIR)/libtcc1.o $(TCCRT_OBJ_DIR)/alloca.o \
	$(TCCRT_OBJ_DIR)/alloca-bt.o $(TCCRT_OBJ_DIR)/stdatomic.o \
	$(TCCRT_OBJ_DIR)/atomic.o $(TCCRT_OBJ_DIR)/builtin.o \
	$(TCCRT_OBJ_DIR)/va_list.o

-include $(TCCRT_OBJECTS:.o=.d)

$(TCCRT_OBJ_DIR)/%.o: $(TCCRT_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(ROOT_DIR)/tcc -I$(ROOT_DIR)/mk/tcc $(DEPFLAGS) $(USER_CFLAGS) -DTCC_TARGET_X86_64 -c $< -o $@

$(TCCRT_OBJ_DIR)/%.o: $(TCCRT_DIR)/%.S
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(ROOT_DIR)/tcc -I$(ROOT_DIR)/mk/tcc $(DEPFLAGS) $(USER_CFLAGS) -DTCC_TARGET_X86_64 -c $< -o $@

$(TCCRT_LIB): $(TCCRT_OBJECTS)
	@mkdir -p $(@D)
	$(AR) rcs $@ $^
endif

$(OBJ_DIR)/utils/test/hello/main.o: $(SRC_DIR)/utils/test/hello/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/hello: $(OBJ_DIR)/utils/test/hello/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/utils/test/hello/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/forktest/main.o: $(SRC_DIR)/forktest/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/forktest: $(OBJ_DIR)/forktest/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/forktest/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/init/main.o $(OBJ_DIR)/initctl/main.o $(OBJ_DIR)/installer/main.o $(OBJ_DIR)/getty/main.o: $(OBJ_DIR)/%/main.o: $(SRC_DIR)/%/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(OBJ_DIR)/init/crash.o: $(SRC_DIR)/init/crash.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(OBJ_DIR)/sh/main.o: $(SRC_DIR)/sh/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/sh: $(OBJ_DIR)/sh/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/sh/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/journalctl/main.o: $(SRC_DIR)/journalctl/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/journalctl: $(OBJ_DIR)/journalctl/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/journalctl/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/utils/test/httpget/main.o: $(SRC_DIR)/utils/test/httpget/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/httpget: $(OBJ_DIR)/utils/test/httpget/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/utils/test/httpget/main.o $(LIBPUREFS) $(LIBPUREC)

LIBWOLF := $(LIB_DIR)/libwolf.a

$(LIBWOLF):
	$(MAKE) -C $(ROOT_DIR)/wolfssl lib

$(OBJ_DIR)/utils/test/httpsget/main.o: $(SRC_DIR)/utils/test/httpsget/main.c $(LIBWOLF)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted -I$(ROOT_DIR)/wolfssl -I$(ROOT_DIR)/wolfssl/purec -DWOLFSSL_USER_SETTINGS -DWOLF_PUREC_TLS $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/httpsget: $(OBJ_DIR)/utils/test/httpsget/main.o $(LIB_DIR)/crt0.o $(LIBWOLF) $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/utils/test/httpsget/main.o $(LIBWOLF) $(LIBPUREFS) $(LIBPUREC)


CURL_DIR := $(ROOT_DIR)/curl
OPENSSL_STAGE := $(BIN_DIR)/ns-stage
LIBSSL := $(OPENSSL_STAGE)/lib/libssl.a
LIBCRYPTO := $(OPENSSL_STAGE)/lib/libcrypto.a
CURL_PRESENT := $(wildcard $(CURL_DIR)/lib/curl_setup.h)
ifneq ($(CURL_PRESENT),)
CURL_LIB_EXCLUDE := schannel sspi amigaos rustls mbedtls gtls vtls/apple wolfssl winapi multibyte \
	version_win32 gsasl krb5 spnego asyn-ares ngtcp2 quiche vquic-tls capsule vssh/libssh rtsp \
	win32_threads bearssl sectransp
CURL_LIB_ALL := $(sort $(shell cd $(CURL_DIR)/lib && $(MAKE) -s -f $(ROOT_DIR)/mk/curl/list.mk VAR=CSOURCES 2>/dev/null))
CURL_LIB_SOURCES := $(foreach f,$(filter %.c,$(CURL_LIB_ALL)),$(if $(strip $(foreach x,$(CURL_LIB_EXCLUDE),$(findstring $(x),$(f)))),,$(f)))
CURL_TOOL_SOURCES := $(filter %.c,$(shell cd $(CURL_DIR)/src && $(MAKE) -s -f $(ROOT_DIR)/mk/curl/list.mk VAR=CURL_CFILES 2>/dev/null))
CURL_OBJ_DIR := $(BIN_DIR)/obj/curl
CURL_OBJECTS := $(CURL_LIB_SOURCES:%.c=$(CURL_OBJ_DIR)/lib/%.o) $(CURL_TOOL_SOURCES:%.c=$(CURL_OBJ_DIR)/src/%.o)
CURL_CFLAGS := -I$(ROOT_DIR)/mk/curl -I$(CURL_DIR)/include -I$(CURL_DIR)/lib -I$(CURL_DIR)/src \
	-I$(LIBC_DIR)/include/hosted -I$(OPENSSL_STAGE)/include \
	-DHAVE_CONFIG_H -DBUILDING_LIBCURL -DCURL_STATICLIB \
	-include sys/select.h -w
ifneq ($(wildcard $(ROOT_DIR)/netsurf-libs/zlib/zlib.h),)
CURL_CFLAGS += -DHAVE_LIBZ -DCURL_HAVE_ZLIB -DHAVE_ZLIB_H -I$(ROOT_DIR)/netsurf-libs/zlib
CURL_ZLIB := $(LIB_DIR)/libz.a

$(LIB_DIR)/libz.a:
	$(MAKE) -C $(ROOT_DIR)/mk/netsurf zlib
endif
LIBGCC := $(shell $(CC) -print-libgcc-file-name)
PORT_TARGETS += $(PROGRAM_DIR)/curl
ports: $(PROGRAM_DIR)/curl
-include $(CURL_OBJECTS:.o=.d)

$(LIBSSL) $(LIBCRYPTO):
	$(MAKE) -C $(ROOT_DIR)/mk/openssl

$(CURL_OBJ_DIR)/lib/%.o: $(CURL_DIR)/lib/%.c $(LIBSSL)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CURL_CFLAGS) $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(CURL_OBJ_DIR)/src/%.o: $(CURL_DIR)/src/%.c $(LIBSSL)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CURL_CFLAGS) $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/curl: $(CURL_OBJECTS) $(LIB_DIR)/crt0.o $(LIBSSL) $(LIBCRYPTO) $(CURL_ZLIB) $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(CURL_OBJECTS) $(LIBSSL) $(LIBCRYPTO) $(CURL_ZLIB) $(LIBPUREFS) $(LIBPUREC) $(LIBGCC)
endif

$(OBJ_DIR)/proctest/main.o: $(SRC_DIR)/proctest/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/proctest: $(OBJ_DIR)/proctest/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/proctest/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/thrtest/main.o: $(SRC_DIR)/thrtest/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/thrtest: $(OBJ_DIR)/thrtest/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/thrtest/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/resolved/main.o: $(SRC_DIR)/resolved/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/resolved: $(OBJ_DIR)/resolved/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/resolved/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/ntpd/main.o: $(SRC_DIR)/ntpd/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/ntpd: $(OBJ_DIR)/ntpd/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/ntpd/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/netd/main.o: $(SRC_DIR)/netd/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/netd: $(OBJ_DIR)/netd/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/netd/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/dhcpc/main.o: $(SRC_DIR)/dhcpc/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/dhcpc: $(OBJ_DIR)/dhcpc/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/dhcpc/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/udptest/main.o: $(SRC_DIR)/udptest/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/udptest: $(OBJ_DIR)/udptest/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/udptest/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/fbtest/main.o: $(SRC_DIR)/fbtest/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/fbtest: $(OBJ_DIR)/fbtest/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/fbtest/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/posixtest/main.o: $(SRC_DIR)/posixtest/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/posixtest: $(OBJ_DIR)/posixtest/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/posixtest/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/memhog/main.o: $(SRC_DIR)/memhog/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/memhog: $(OBJ_DIR)/memhog/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/memhog/main.o $(LIBPUREFS) $(LIBPUREC)

$(OBJ_DIR)/memtest/main.o: $(SRC_DIR)/memtest/main.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(LIBC_DIR)/include/hosted $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(PROGRAM_DIR)/memtest: $(OBJ_DIR)/memtest/main.o $(LIB_DIR)/crt0.o $(LIBPUREFS) $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(OBJ_DIR)/memtest/main.o $(LIBPUREFS) $(LIBPUREC)

$(PROGRAM_DIR)/lua: $(LUA_OBJECTS) $(LIB_DIR)/crt0.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(LUA_OBJECTS) $(LIBPUREC)

ifneq ($(VIM_PRESENT),)
$(OBJ_DIR)/vim/pathdef.o: $(ROOT_DIR)/mk/vim/auto/pathdef.c $(ROOT_DIR)/mk/vim/auto/config.h
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(VIM_CFLAGS) $(DEPFLAGS) $(filter-out -g,$(USER_CFLAGS)) -c $< -o $@

$(OBJ_DIR)/vim/purec_compat.o: $(ROOT_DIR)/mk/vim/purec_compat.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(OBJ_DIR)/vim/%.o: $(VIM_DIR)/%.c $(ROOT_DIR)/mk/vim/auto/config.h
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(VIM_CFLAGS) $(DEPFLAGS) $(filter-out -g,$(USER_CFLAGS)) -c $< -o $@

$(PROGRAM_DIR)/vim: $(VIM_OBJECTS) $(LIB_DIR)/crt0.o $(LIBPUREC) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	$(LD) -T $(LINKER_SCRIPT) -o $@ $(LIB_DIR)/crt0.o $(VIM_OBJECTS) $(LIBPUREC)
endif
CC      := clang++
LD      := ld.lld
FSELF   := $(OO_PS4_TOOLCHAIN)/bin/linux/create-fself
PKGTOOL := $(OO_PS4_TOOLCHAIN)/bin/linux/PkgTool.Core
GP4TOOL := $(OO_PS4_TOOLCHAIN)/bin/linux/create-gp4

CONTENT_ID := IV0000-BGFT00001_00-BGFTPHASE1TEST00
TITLE_ID   := BGFT00001
TITLE_NAME := BGFT Phase 1 Test
PKG_OUT    := BGFT_Phase1_Test.pkg

CXXFLAGS := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O2 -Wall \
            -I$(OO_PS4_TOOLCHAIN)/include -I$(OO_PS4_TOOLCHAIN)/include/c++/v1
LDFLAGS  := -m elf_x86_64 -pie --script $(OO_PS4_TOOLCHAIN)/link.x --eh-frame-hdr \
            -L$(OO_PS4_TOOLCHAIN)/lib
LIBS     := -lSceBgft -lSceAppInstUtil -lSceUserService -lSceSystemService -lkernel -lc++ -lc

.PHONY: all clean

all: $(PKG_OUT)

main.o: main.cpp
	$(CC) $(CXXFLAGS) -c $< -o $@

eboot.elf: main.o
	$(LD) $(LDFLAGS) -o $@ $(OO_PS4_TOOLCHAIN)/lib/crt1.o $< $(LIBS)

eboot.bin: eboot.elf
	$(FSELF) -in=$< --out=eboot.oelf --eboot=$@ --paid 0x3800000000000011

sce_sys/param.sfo:
	mkdir -p sce_sys
	$(PKGTOOL) sfo_new $@
	$(PKGTOOL) sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(PKGTOOL) sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value "01.00"
	$(PKGTOOL) sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(PKGTOOL) sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value "gd"
	$(PKGTOOL) sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value "$(CONTENT_ID)"
	$(PKGTOOL) sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(PKGTOOL) sfo_setentry $@ FORMAT --type Utf8 --maxsize 8 --value "obs"
	$(PKGTOOL) sfo_setentry $@ PUBTOOLINFO --type Utf8 --maxsize 512 --value "c_date=20260101,sdk_ver=05050000"
	$(PKGTOOL) sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(PKGTOOL) sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value "$(TITLE_NAME)"
	$(PKGTOOL) sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value "$(TITLE_ID)"
	$(PKGTOOL) sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value "01.00"

pkg.gp4: eboot.bin sce_sys/param.sfo
	$(GP4TOOL) -out $@ --content-id=$(CONTENT_ID) --files "eboot.bin sce_sys/param.sfo"

$(PKG_OUT): pkg.gp4
	$(PKGTOOL) pkg_build $< .
	mv $(CONTENT_ID).pkg $(PKG_OUT)

clean:
	rm -rf main.o eboot.elf eboot.oelf eboot.bin pkg.gp4 sce_sys $(CONTENT_ID).pkg $(PKG_OUT)

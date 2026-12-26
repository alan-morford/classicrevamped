# Classic for the HP TouchPad (webOS 3.x): MotionApps' Palm OS engine in a
# native PDK card. See README.md.

TC      ?= $(HOME)/toolchains/gcc-linaro-7.5.0-2019.12-x86_64_arm-linux-gnueabi
CC      := $(TC)/bin/arm-linux-gnueabi-gcc
PDK     ?= $(HOME)/ns/webOS-SDK-Redux-0.5.2-Release/pdk
ENGINE  ?= third_party/classic-engine
OUT     := build
DEVROOT := $(OUT)/devroot/lib

CFLAGS  := -std=gnu11 -O2 -mcpu=cortex-a8 -mfpu=neon -mfloat-abi=softfp -marm \
           -Wall -Wextra -Wno-unused-parameter -fvisibility=hidden \
           -U_FORTIFY_SOURCE -fno-stack-protector \
           -I$(PDK)/include -I$(PDK)/include/SDL
# -rdynamic: engine.c's open(), shmget(), LSCall()... must come before the
# C library's for the engine's libraries. RPATH (not RUNPATH) so the libraries
# the engine dlopen()s find each other in engine/lib.
LDFLAGS := -rdynamic -L$(DEVROOT) -Wl,-rpath-link=$(DEVROOT) -Wl,--hash-style=sysv \
           -Wl,--disable-new-dtags -Wl,-rpath,'$$ORIGIN/engine/lib' -Wl,--allow-shlib-undefined
LIBS    := -lSDL -lpdl -ldl -lpthread -lm

SRC := src/host.c src/classic_util.c src/update.c src/release.c
HDR := src/engine.h src/classic_util.h src/update.h src/release.h

APP_ID  := $(shell sed -n 's/.*"id": *"\([^"]*\)".*/\1/p' appinfo.json)
APP_VER := $(shell sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' appinfo.json)
IPK     := $(OUT)/$(APP_ID)_$(APP_VER)_all.ipk

all: $(IPK)

$(DEVROOT)/libc.so:
	tools/fetch-devroot.sh $(OUT)/devroot

# engine.c's functions run inside Palm OS's tasks, and some call into it:
# Palm OS's native code keeps its globals in r9, which they must not touch.
$(OUT)/engine.o: src/engine.c $(HDR) | $(DEVROOT)/libc.so
	$(CC) $(CFLAGS) -ffixed-r9 -c -o $@ src/engine.c

$(OUT)/classic: $(SRC) $(OUT)/engine.o $(HDR) $(DEVROOT)/libc.so
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC) $(OUT)/engine.o $(LIBS)
	@# the TouchPad's glibc is 2.8: nothing newer may be asked for
	@if $(TC)/bin/arm-linux-gnueabi-readelf -V $@ | grep -oE 'GLIBC_2\.([9]|[1-9][0-9])\b' | sort -u | grep .; then \
	    echo "$@ needs a glibc newer than the TouchPad's" >&2; rm -f $@; exit 1; fi

$(IPK): $(OUT)/classic appinfo.json assets/icon.png LICENSE $(wildcard $(ENGINE)/lib/* $(ENGINE)/palmos/rom0/*)
	@for f in lib/libMA_PalmosLinuxDal.so palmos/rom0/ROM.bin; do \
	    test -f $(ENGINE)/$$f || { echo "$(ENGINE)/$$f is missing: git clone https://github.com/webOS-ports/classic-engine $(ENGINE)" >&2; exit 1; }; done
	rm -rf $(OUT)/ipk $@
	mkdir -p $(OUT)/ipk/data/usr/palm/applications/$(APP_ID)/engine $(OUT)/ipk/control
	cp appinfo.json assets/icon.png LICENSE $(OUT)/ipk/data/usr/palm/applications/$(APP_ID)/
	cp -r $(ENGINE)/lib $(ENGINE)/palmos $(OUT)/ipk/data/usr/palm/applications/$(APP_ID)/engine/
	cp $(OUT)/classic $(OUT)/ipk/data/usr/palm/applications/$(APP_ID)/classic
	printf 'Package: %s\nVersion: %s\nArchitecture: all\nMaintainer: webOS Ports\nDescription: Palm OS applications on the TouchPad\nSection: misc\nPriority: optional\n' \
	    $(APP_ID) $(APP_VER) > $(OUT)/ipk/control/control
	echo 2.0 > $(OUT)/ipk/debian-binary
	tar --owner=0 --group=0 --mode='u+rwX,go+rX,go-w' -czf $(OUT)/ipk/control.tar.gz -C $(OUT)/ipk/control ./control
	tar --owner=0 --group=0 --mode='u+rwX,go+rX,go-w' -czf $(OUT)/ipk/data.tar.gz -C $(OUT)/ipk/data ./usr
	cd $(OUT)/ipk && ar rc $(abspath $@) debian-binary control.tar.gz data.tar.gz
	@ls -l $@

install: $(IPK)
	tools/install.sh $(IPK)

# on the build machine: the scaler and layout code, without SDL or the engine
test: $(OUT)/test_scale $(OUT)/test_controls $(OUT)/test_release
	$(OUT)/test_scale
	$(OUT)/test_controls
	$(OUT)/test_release
$(OUT)/test_%: tests/test_%.c src/classic_util.c src/release.c $(HDR)
	@mkdir -p $(OUT)
	gcc -O2 -Wall -Wextra -o $@ $< src/classic_util.c src/release.c

clean:
	rm -rf $(OUT)/classic $(OUT)/ipk $(OUT)/*.ipk $(OUT)/test_scale $(OUT)/test_controls $(OUT)/test_release

.PHONY: all install clean test

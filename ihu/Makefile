# SPDX-License-Identifier: GPL-3.0-or-later
# Sensus TV for the head unit, built with sensus-kit (kit/, pinned). The page is app/qml of this repository and the
# catalog sources/sources.json: both are copied in at every make, so that qml/ here is never edited by hand.
#
#   make            build/pkg, the app folder as it lands on the unit
#   make test       the program in the kit's simulator, and the page in the PC's Qt 6
#   make vbf        build/car/SensusTV_v<version>.vbf, for Homebrew's "Install from USB"; LETTERS=TB by default
KIT ?= kit
LETTERS ?= TB
$(shell rm -rf qml && mkdir -p qml/certs && cp -r ../app/qml/. qml/ && cp ../sources/sources.json qml/sources.json && cp third_party/cacert.pem qml/certs/cacert.pem)
# BearSSL (MIT) for HTTPS, built as Senstream builds it: no system randomness or time of its own, no unaligned access
BR := third_party/bearssl
BR_SRC := $(shell find $(BR)/src -name '*.c' | sort)
BR_FLAGS := -w -DBR_USE_WIN32_RAND=0 -DBR_USE_WIN32_TIME=0 -DBR_USE_UNIX_TIME=0 -DBR_USE_URANDOM=0 -DBR_USE_GETENTROPY=0 -DBR_LE_UNALIGNED=0 -DBR_BE_UNALIGNED=0
OWN_OBJ := $(patsubst $(BR)/src/%.c,build/br/%.o,$(BR_SRC))
OWN_CFLAGS := -I$(BR)/inc -Ihost/libc -Ithird_party/minimp3 -Ithird_party/kjmp2
OWN_OBJ += build/kjmp2.o
TEST_WITH := --with cryptography
include $(KIT)/app.mk

build/kjmp2.o: third_party/kjmp2/kjmp2.c third_party/kjmp2/kjmp2.h | build
	@mkdir -p $(dir $@)
	$(CC) $(IHU_CFLAGS) $(OWN_CFLAGS) -w -c $< -o $@

build/br/%.o: $(BR)/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(IHU_CFLAGS) $(BR_FLAGS) -Ihost/libc -I$(BR)/inc -I$(BR)/src -c $< -o $@

build/lzss: ../tools/vbf/lzss.c | build
	cc -O2 -w -o $@ $<
vbf: pkg build/lzss
	rm -rf build/car
	python3 ../tools/vbf/deploy-vbf.py pack $(PKG) build/car --lzss build/lzss --sw-version $(LETTERS) --app-version $(VERSION)
	python3 ../tools/vbf/deploy-vbf.py info build/car/*.vbf
.PHONY: vbf

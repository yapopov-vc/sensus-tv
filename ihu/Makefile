# SPDX-License-Identifier: GPL-3.0-or-later
# Sensus TV for the head unit, built with sensus-kit (kit/, pinned). The page is app/qml of this repository and the
# catalog sources/sources.json: both are copied in at every make, so that qml/ here is never edited by hand.
#
#   make            build/pkg, the app folder as it lands on the unit
#   make test       the program in the kit's simulator, and the page in the PC's Qt 6
#   make vbf        build/car/SensusTV_v<version>.vbf, for Homebrew's "Install from USB"; LETTERS=TA by default
KIT ?= kit
LETTERS ?= TA
$(shell rm -rf qml && mkdir -p qml && cp -r ../app/qml/. qml/ && cp ../sources/sources.json qml/sources.json)
include $(KIT)/app.mk

build/lzss: ../tools/vbf/lzss.c | build
	cc -O2 -w -o $@ $<
vbf: pkg build/lzss
	rm -rf build/car
	python3 ../tools/vbf/deploy-vbf.py pack $(PKG) build/car --lzss build/lzss --sw-version $(LETTERS) --app-version $(VERSION)
	python3 ../tools/vbf/deploy-vbf.py info build/car/*.vbf
.PHONY: vbf

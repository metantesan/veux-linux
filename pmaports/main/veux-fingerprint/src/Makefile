# SPDX-License-Identifier: GPL-2.0-only
CC ?= cc
OUT ?= build
CFLAGS ?= -O2 -Wall -Wextra
CPPFLAGS += -D_GNU_SOURCE

FPC := fpc/fpc_build_info.c fpc/fpc1542_power.c
QCBOR := third-party/QCBOR
GATEKEEPER := fpc/qsee_gatekeeper.c $(addprefix $(QCBOR)/src/,qcbor_encode.c qcbor_decode.c UsefulBuf.c ieee754.c)
RPMB := $(addprefix supplicant/src/,rpmb_main.c rpmb.c rpmb_ufs.c transport_qseecom.c fs.c gpfs.c handle_db.c path.c services.c)

.PHONY: all
all: $(addprefix $(OUT)/,fpc1542-client qsee-gatekeeper qsee-supplicant-rpmb veux-vibrate)

$(OUT):
	mkdir -p "$@"

$(OUT)/fpc1542-client: $(FPC) fpc/fpc1542_power.h | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $(FPC) -o "$@"

$(OUT)/qsee-gatekeeper: $(GATEKEEPER) | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -I$(QCBOR)/inc $(GATEKEEPER) -o "$@" -lm

$(OUT)/qsee-supplicant-rpmb: $(RPMB) $(wildcard supplicant/include/*.h) | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Isupplicant/include $(RPMB) -o "$@" -pthread

$(OUT)/veux-vibrate: fpc/fpc_vibrate.c | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) "$<" -o "$@"

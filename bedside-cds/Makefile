# Makefile - builds the bedside programs.
#
#   make mac     build for your Mac (or Linux), for testing      -> build/mac/
#   make qnx     build for QNX 8.0 x86_64 (run in WSL after      -> build/qnx/
#                `source ~/qnx800/qnxsdp-env.sh`)
#   make test    build and run all unit tests on this computer
#   make clean   delete the build folders

# gnu11 = C11 plus the usual system extensions (sockets, clocks, QNX calls).
CFLAGS = -std=gnu11 -O2 -Wall -Wextra

MAC_CC   ?= cc
MAC_LIBS  =
QNX_CC   ?= qcc -Vgcc_ntox86_64
QNX_LIBS  = -lsocket          # on QNX, socket functions live in libsocket

# What each program is made of
TRANSPORT = common/transport.c
SAFETY    = safety/safety.c
CDS       = cds/http.c cds/fhir.c cds/cards.c cds/json.c

SRC_monitor     = monitor/monitor.c $(TRANSPORT)
SRC_gateway     = gateway/gateway.c gateway/advice.c $(SAFETY) $(CDS) $(TRANSPORT)
SRC_cqlcall     = tools/cqlcall.c $(CDS)
SRC_test_safety = tests/test_safety.c $(SAFETY)
SRC_test_cards  = tests/test_cards.c cds/cards.c cds/json.c
SRC_test_fhir   = tests/test_fhir.c cds/fhir.c cds/json.c

PROGRAMS = monitor gateway cqlcall test_safety test_cards test_fhir
TESTS    = test_safety test_cards test_fhir
HEADERS  = $(wildcard common/*.h safety/*.h cds/*.h gateway/*.h)

.PHONY: all mac qnx test clean

all: mac

mac: $(addprefix build/mac/,$(PROGRAMS))
qnx: $(addprefix build/qnx/,$(PROGRAMS))

# One rule per platform; $* is the program name, $(SRC_$*) its source files.
.SECONDEXPANSION:
build/mac/%: $$(SRC_$$*) $(HEADERS) | build/mac
	$(MAC_CC) $(CFLAGS) -o $@ $(SRC_$*) $(MAC_LIBS)

build/qnx/%: $$(SRC_$$*) $(HEADERS) | build/qnx
	$(QNX_CC) $(CFLAGS) -o $@ $(SRC_$*) $(QNX_LIBS)

test: $(addprefix build/mac/,$(TESTS))
	@for t in $(TESTS); do echo "== $$t"; ./build/mac/$$t || exit 1; echo; done

build/mac build/qnx:
	mkdir -p $@

clean:
	rm -rf build

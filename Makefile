# ---------------------------------------------------------------------------
# h64poly - piano polifonico Wersiboard/CMK49 per Commodore 64
#
# Uso:
#   make        -> compila hubbard64poly.prg (cfg di DEFAULT di cc65)
#   make clean  -> rimuove i file generati
#
# Requisiti: cc65 (cl65, ca65) - es: sudo apt install cc65
# ---------------------------------------------------------------------------

CL65      ?= cl65
CA65      ?= ca65
BUILD     := build

.PHONY: all poly clean

all: poly

poly: hubbard64poly.prg

$(BUILD)/h64poly.o: h64poly.s | $(BUILD)
	$(CA65) -t c64 -o $@ $<

hubbard64poly.prg: hubbard64poly.c $(BUILD)/h64poly.o
	$(CL65) -t c64 -O -I. hubbard64poly.c $(BUILD)/h64poly.o -o $@

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD) hubbard64poly.prg *.o

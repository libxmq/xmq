# Run all the command line examples with the locally built xmq.
# Run make in the root of the xmq source tree first.

EXAMPLES = $(patsubst %/Makefile,%,$(wildcard */Makefile))

all: run

build:

run:
	@for e in $(EXAMPLES); do echo "== $$e"; $(MAKE) -s -C $$e run || exit 1; done

clean:

.PHONY: all build run clean

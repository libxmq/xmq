# Build and run all the TypeScript examples against the locally built libxmq for javascript.
# Run make libxmq_js in the root of the xmq source tree first.

EXAMPLES = $(patsubst %/Makefile,%,$(wildcard */Makefile))

all: run

build:
	@for e in $(EXAMPLES); do $(MAKE) -s -C $$e || exit 1; done

run:
	@for e in $(EXAMPLES); do echo "== $$e"; $(MAKE) -s -C $$e run || exit 1; done

clean:
	@for e in $(EXAMPLES); do $(MAKE) -s -C $$e clean; done

.PHONY: all build run clean

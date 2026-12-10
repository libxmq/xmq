# Build and run all the examples of the wasm libxmq (the npm package libxmq) against the
# locally built package. Run make libxmq_wasm, and make libxmq_lite for the TypeScript
# compiler, in the root of the xmq source tree first. run skips the browser example, build
# it and open it with make -C browser serve.

EXAMPLES = $(patsubst %/Makefile,%,$(wildcard */Makefile))

all: run

build:
	@for e in $(EXAMPLES); do $(MAKE) -s -C $$e || exit 1; done

run:
	@for e in $(filter-out browser,$(EXAMPLES)); do echo "== $$e"; $(MAKE) -s -C $$e run || exit 1; done

clean:
	@for e in $(EXAMPLES); do $(MAKE) -s -C $$e clean; done

.PHONY: all build run clean

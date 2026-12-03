# Run all the examples of the wasm libxmq (the npm package libxmq) against the locally
# built package. Run make libxmq_wasm in the root of the xmq source tree first.

XMQ_ROOT ?= ../..
PKG ?= $(XMQ_ROOT)/build/libxmq_wasm/package

EXAMPLES = $(patsubst %/,%,$(sort $(dir $(wildcard */*.mjs))))

all: run

# The package is found as node_modules/libxmq.
node_modules/libxmq:
	mkdir -p node_modules
	ln -sfn $(abspath $(PKG)) node_modules/libxmq

run: node_modules/libxmq
	@for e in $(EXAMPLES); do echo "== $$e"; (cd $$e && node $$e.mjs) || exit 1; done

clean:
	rm -rf node_modules

.PHONY: all run clean

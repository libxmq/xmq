# Build the example against the locally built wasm libxmq (the npm package libxmq).
# Run make libxmq_wasm, and make libxmq_lite for the TypeScript compiler, in the root of
# the xmq source tree first.

XMQ_ROOT ?= ../../..
PKG ?= $(XMQ_ROOT)/build/libxmq_wasm/package
TOOLS ?= $(XMQ_ROOT)/build/libxmq_lite/tools/node_modules

PROG = SelectionIterator

# The package is found as node_modules/libxmq. ../package.json makes the output an es
# module, so the example can await xmqInit at the top level.
out/$(PROG).js: $(PROG).ts ../package.json node_modules/libxmq
	$(TOOLS)/.bin/tsc --strict --target es2022 --lib es2022 --types node \
	    --module nodenext --moduleResolution nodenext --typeRoots $(TOOLS)/@types --outDir out $(PROG).ts

node_modules/libxmq:
	mkdir -p node_modules
	ln -sfn $(abspath $(PKG)) node_modules/libxmq

run: out/$(PROG).js
	node out/$(PROG).js

clean:
	rm -rf out node_modules

.PHONY: run clean

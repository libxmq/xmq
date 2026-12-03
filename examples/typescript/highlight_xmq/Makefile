# Build the example against the locally built libxmq-lite.
# Run make libxmq_lite in the root of the xmq source tree first.

XMQ_ROOT ?= ../../..
PKG ?= $(XMQ_ROOT)/build/libxmq_lite/package
TOOLS ?= $(XMQ_ROOT)/build/libxmq_lite/tools/node_modules

PROG = HighlightXmq

# The package is found as node_modules/libxmq-lite.
out/$(PROG).js: $(PROG).ts node_modules/libxmq-lite
	$(TOOLS)/.bin/tsc --strict --target es2020 --lib es2020 --types node \
	    --module nodenext --moduleResolution nodenext --typeRoots $(TOOLS)/@types --outDir out $(PROG).ts

node_modules/libxmq-lite:
	mkdir -p node_modules
	ln -sfn $(abspath $(PKG)) node_modules/libxmq-lite

run: out/$(PROG).js
	node out/$(PROG).js

clean:
	rm -rf out node_modules

.PHONY: run clean

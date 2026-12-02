# Build the example against the locally built libxmq for javascript.
# Run make libxmq_js in the root of the xmq source tree first.

XMQ_ROOT ?= ../../..
PKG ?= $(XMQ_ROOT)/build/libxmq_js/package
TOOLS ?= $(XMQ_ROOT)/build/libxmq_js/tools/node_modules

PROG = NamespacePrefixes

# The package and @xmldom/xmldom (the DOM in node) are found as node_modules.
out/$(PROG).js: $(PROG).ts node_modules/libxmq
	$(TOOLS)/.bin/tsc --strict --target es2020 --lib es2020,dom --types node \
	    --module nodenext --moduleResolution nodenext --typeRoots $(TOOLS)/@types --outDir out $(PROG).ts

node_modules/libxmq:
	mkdir -p node_modules
	ln -sfn $(abspath $(TOOLS))/@xmldom node_modules/@xmldom
	ln -sfn $(abspath $(PKG)) node_modules/libxmq

run: out/$(PROG).js
	node out/$(PROG).js

clean:
	rm -rf out node_modules

.PHONY: run clean

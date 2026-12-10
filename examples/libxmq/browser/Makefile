# Build the browser example against the locally built wasm libxmq (the npm package libxmq).
# Run make libxmq_wasm, and make libxmq_lite for the TypeScript compiler, in the root of
# the xmq source tree first. Then make serve and open http://localhost:8000/

XMQ_ROOT ?= ../../..
PKG ?= $(XMQ_ROOT)/build/libxmq_wasm/package
TOOLS ?= $(XMQ_ROOT)/build/libxmq_lite/tools/node_modules

PROG = Convert

# The script runs in the browser, so it is compiled with the dom and without the node
# types; the types of the package use Symbol.dispose, which needs esnext.disposable then.
out/$(PROG).js: $(PROG).ts ../package.json node_modules/libxmq
	$(TOOLS)/.bin/tsc --strict --target es2022 --lib es2022,dom,esnext.disposable --types "" \
	    --module nodenext --moduleResolution nodenext --outDir out $(PROG).ts

node_modules/libxmq:
	mkdir -p node_modules
	ln -sfn $(abspath $(PKG)) node_modules/libxmq

# Any static http server will do, the page cannot be opened as a file (es modules and wasm).
serve: out/$(PROG).js
	python3 -m http.server 8000

clean:
	rm -rf out node_modules

.PHONY: serve clean

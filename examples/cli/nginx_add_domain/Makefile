# Run the example with the locally built xmq, build/xmq uses the library of the source tree.
# Run make in the root of the xmq source tree first.

XMQ_ROOT ?= ../../..
XMQ ?= $(XMQ_ROOT)/build/xmq

run:
	./nginx_add_domain.sh $(XMQ)

clean:

.PHONY: run clean


# The rail preprocessor, built by 3rdparty/fetch_and_build.sh rail, otherwise from PATH.
RAIL ?= $(firstword $(wildcard ../3rdparty/rail/rail) rail)

xmq.pdf: xmq.tex
	xelatex --halt-on-error xmq.tex
	$(RAIL) xmq
	xelatex --halt-on-error xmq.tex

view_doc:
	man -l xq.1

clean:
	rm -f  xmq.rai xmq.rao xmq.aux xmq.log xmq.pdf

example: example.c xmq.c xmq.h
	gcc -g -O0 -o example example.c xmq.c -lm

examplecc: example.c xmq.c xmq.h
	g++ -o examplecc example.c xmq.c -lm

# C++ code that throws inside a loop over an XMQSelection, xmq.c is compiled as C. Built
# with AddressSanitizer, so a selection that is not freed during the exception is a leak.
example_selection: example_selection.cc xmq.c xmq.h
	gcc -g -O0 -fsanitize=address -c -o example_selection_xmq.o xmq.c
	g++ -g -O0 -fsanitize=address -o example_selection example_selection.cc example_selection_xmq.o -lm

example_libso: example.c
	gcc -g -O0 -Wl,-rpath=/usr/local/lib -o example_libso example.c -lxmq -lm

example_liba: example.c
	gcc -g -O0 -o example_liba example.c /usr/local/lib/libxmq.a -lm

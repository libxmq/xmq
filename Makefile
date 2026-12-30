# Copyright (C) 2017-2026 Fredrik Öhrström
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.
#

$(shell mkdir -p build)

define DQUOTE
"
endef

#" make editor quote matching happy.

HAS_GIT=$(shell git rev-parse --is-inside-work-tree >/dev/null 2>&1 ; echo $$?)

ifneq ($(HAS_GIT), 0)
# We have no git used manually set version number.
VERSION:=$(shell cat dist/VERSION)
COMMIT_HASH:=
else
# We have git, extract information from it.
    SUPRE=
	SUPOST=

	ifneq ($(SUDO_USER),)
        # Git has a security check to prevent the wrong user from running inside the git repository.
        # When we run "sudo make install" this will create problems since git is running as root instead.
        # Use SUPRE/SUPOST to use su to switch back to the user for the git commands.
        SUPRE=su -c $(DQUOTE)
        SUPOST=$(DQUOTE) $(SUDO_USER)
    endif

    COMMIT_HASH?=$(shell $(SUPRE) git log --pretty=format:'%H' -n 1 $(SUPOST))
    TAG?=$(shell $(SUPRE) git describe --tags 2>/dev/null $(SUPOST))
    BRANCH?=$(shell $(SUPRE) git rev-parse --abbrev-ref HEAD $(SUPOST))
    CHANGES?=$(shell $(SUPRE) git status -s | grep -v '?? ' $(SUPOST))

    ifeq ($(COMMIT),$(TAG_COMMIT))
        # Exactly on the tagged commit. The version is the tag!
        VERSION:=$(TAG)
    else
        VERSION:=$(TAG)++
    endif

    ifneq ($(strip $(CHANGES)),)
        # There are changes, signify that with a +changes
        VERSION:=$(VERSION) with uncommitted changes
        COMMIT_HASH:=$(COMMIT_HASH) but with uncommitted changes
    endif

endif

ifeq (RC,$(findstring RC,$(VERSION)))
    # RC found we are making a relase.
    DIST_VERSION:=$(VERSION)
else
    DIST_VERSION:=$(shell echo "$(VERSION)" | sed 's/-.*/-modified/')
endif

ifneq (,$(VERBOSE))
$(info Building $(VERSION) (dist version $(DIST_VERSION)))
endif

$(shell echo "$(VERSION)" > build/VERSION)

# A plain make builds the release, make all builds everything.
.DEFAULT_GOAL:=release

# make test RUN=name runs the tests in build/name with a copy of the tests and the binaries, see
# scripts/run_tests_in_copy.sh. A plain make RUN=name is make test RUN=name.
ifneq ($(RUN),)
    .DEFAULT_GOAL:=test
    RUN_GOALS:=test test_release testd test_debug testa test_asan linux64 arm32 osx64
    ifneq ($(filter-out $(RUN_GOALS),$(MAKECMDGOALS)),)
        $(error RUN=$(RUN) works only for test, testd and testa)
    endif
endif

# make test CATEGORY="yaml json" FILTER=foo BINARY=asan, see tests/run_tests.sh.
BINARY?=release
ifneq ($(CATEGORY),)
    .DEFAULT_GOAL:=test
endif

# Everything that can be built, one after the other since they share build/ (with -j the
# prerequisites would run at the same time): the C release (xmq, libxmq.a, libxmq.so,
# testinternals), the amalgamation dist/ (libxmq_wasm compiles dist/xmq.c), the Java xmqj
# with its maven package, xmqjs with its node package, the wasm libxmq package and the
# libxmq-lite package. The documentation is built with make all_doc.
#i:build Everything, one after the other: release, dist, xmqj, the node, wasm and lite packages.
all:
	@$(MAKE) --no-print-directory release
	@$(MAKE) --no-print-directory dist
	@$(MAKE) --no-print-directory xmqj
	@$(MAKE) --no-print-directory xmq_node_package
	@$(MAKE) --no-print-directory libxmq_wasm
	@$(MAKE) --no-print-directory libxmq_lite_package

# All the documentation, also one after the other. The doxygen and web targets run the
# release xmq (WEBXMQ).
all_doc:
	@$(MAKE) --no-print-directory release
	@$(MAKE) --no-print-directory javadoc
	@$(MAKE) --no-print-directory doxygen
	@$(MAKE) --no-print-directory web

# Keep this list in sync when a target is added or removed. A target name is a line
# that starts with two spaces and a lower case letter, it is printed in bold green
# when stdout is a terminal.
define HELP_TEXT
Usage: make [target] [linux64|winapi64|arm32|filc] [VAR=value...]
  linux64, winapi64, arm32, filc
                      Added after a target, use only the build for that host. E.g. make debug winapi64
                      Without a host, all configured builds (build/*/spec.mk) are used.

Build:
  release             Build the release xmq, libxmq.a, libxmq.so and testinternals (the default).
  xmq                 Build only the release command line xmq.
  libxmq              Build only the release library libxmq.a and libxmq.so.
  all                 Build everything, one after the other: release, dist, xmqj (and the maven
                      package), xmqjs and xmq_node_package, libxmq_wasm and libxmq_lite_package
                      (needs emcc, npm and maven). Not the documentation.
  all_doc             Build all the documentation, one after the other: javadoc, doxygen and web
                      (needs maven and doxygen).
  debug               Build the debug version.
  asan                Build with AddressSanitizer.
  dist                Regenerate the amalgamation dist/xmq.c and dist/xmq.h, build the dist examples.
  build/xmq           Script that runs the latest built xmq with the library of the source tree.
  xmqj                Build the Java command line build/xmqj.
  xmqjc               Build build/xmqjc with javac directly instead of maven.
  xmqjs               Build build/xmqjs, the xmq command line in wasm for node (needs emcc).
  test_xmqjs          The test suite with xmqjs as xmq (node). FILTER=pattern selects tests.
  libxmq_lite         Build libxmq-lite (typescript) into build/libxmq_lite/package (needs npm).
  test_libxmq_lite    The tests of libxmq-lite (node, and firefox if installed).
  libxmq_lite_package Pack libxmq-lite into build/libxmq_lite/libxmq-lite-<version>.tgz.
  libxmq_wasm         Build the C libxmq (dist/xmq.c) to wasm, and the npm package libxmq with the
                      wrapper of xmq.h, in build/libxmq_wasm/package (needs emcc, npm and xmq).
  test_libxmq_wasm    The tests of the wasm build and the wrapper of libxmq, and the wasm libxmq
                      against the C libxmq on the test suites (node, and firefox if installed).
  xmq_node_package    Pack xmqjs and the grammar library into build/xmq_node_package/xmqjs-<version>.tgz.
  java                mvn package (unsigned).
  java_sign           mvn package, signed.
  java_install        mvn install (unsigned).
  java_install_sign   mvn install, signed.
  javadoc             Generate the javadoc of the public api.
  javadoc_imp         Generate the javadoc of the implementation.
  doxygen             Generate the C api documentation in build/doxygen.
  web                 Build the web site in build/web.
  generate_parsers    Regenerate the committed parsers and command tables from src/main/internal_library/xmqcli.ixml and xmqcommands.xmq.
  man                 Regenerate the generated part of the man page doc/xmq.1 from the command registry.
  generate_categories Regenerate the unicode categories (text.c) and blocks (xml_xpath31_regex.c), also for java.
  release_library     Release the grammar library (NAME=lang/c only that one): copies, index
                      and build/library for the upload.
  lcov                Build debug and generate a code coverage report.
  i                   Start xmq-i, the build and test center, a character UI (tests/i/).

Test:
  test, test_release  Build release and run the C tests, libxml2/libxslt suites, fuzz regressions,
                      test_xmq_grammar and test_examples.   FILTER=pattern selects tests.
                      CATEGORY="yaml json qt3" runs only these categories, FILTER then also
                      selects cases inside them. BINARY=release|debug|asan|valgrind|fil selects
                      the binaries. The output is in build/test_HOST_BINARY/CATEGORY.
                      The categories run at the same time, JOBS=N of them (default all cores), with
                      the output in build/test_HOST_BINARY/CATEGORY.log. JOBS=1 runs one test at a
                      time and stops at a failure.
  test_fast           A quick sanity test for small changes: the fast categories of make test,
                      without the comparisons with xmqj and markup-blitz.
  test_all            All the categories with every binary that is built, those that are not built
                      (or valgrind when it is not installed) are not tested. Continues after a failure.
  list-test-categories, categories   List the categories.
  testd, test_debug   The tests with the debug build.
  testa, test_asan    The tests with the asan build.
                      With RUN=name (test, testd and testa) a copy of the tests and the binaries
                      is run in build/name, so that you can edit and build meanwhile. The report
                      is in build/name/run.log. The tests that compile the library are skipped.
  testv, test_valgrind  The tests with the debug build under valgrind.
  teste, test_eclipse The tests with the eclipse cproject build.
  test_wine_32        The tests with the 32 bit windows build, run with wine. Configure it first
                      with ./configure --host=i686-w64-mingw32 (it points build/default to it).
  test_wine_64        The same with the 64 bit windows build (--host=x86_64-w64-mingw32).
  testj               Java TestInternals and the jar tests, with a java daemon that runs the xmqj
                      commands (xmqj --start-daemon). DAEMON=no starts java for each command.
  testjc              The same with build/xmqjc.
  testcj              Compare the C xmq and Java xmqj byte for byte (~1 min with many cores). JOBS=n or -jn, default all cores.
  testdiff            Native xml parts against the real libxml2/libxslt (>10 min).
  test_xmq_grammar    The xmq examples through library/core/xmq.ixml.
  test_xmq_hilit      library/lang/xmq-hilit.ixml against the colors of :render-html.
  test_interactive_web  The web site in a headless Firefox, eg the colored editors of the
                      text fields (needs make libxmq_wasm, firefox and node).
  test_examples       Build, run and compare the C and Java examples.
  test_library        The library tests with xmq and markup-blitz (and kaffepot, see below).
  test_generate_parser  Generated C and Java parsers vs the ixml engine (>2 min).
  test_ixml_standard  The ixml community test suite. PROCESSOR=xmq|xmqj|coffeepot|markup-blitz, FILTER=.
  test_ixml_standard_xmq, test_ixml_standard_xmqj, test_ixml_standard_coffeepot,
  test_ixml_standard_markup_blitz
                      The same suite run with that processor.
  test_markup_blitz, test_kaffepot
                      The ixml tests with markup-blitz or kaffepot as the ixml engine. kaffepot
                      is slow, it is only run with TEST_KAFFEPOT=true.
  test_c_parse_myself       Parse xmq's own C source with library/lang/c.ixml (minutes).
  test_c_parse_myself_fast  The same with a generated C parser (seconds).
  test_java_parse_myself    Parse xmq's own Java source with library/lang/java.ixml.
  test_java_parse_myself_fast  The same with a generated C parser.
  test_typescript_parse_myself Parse xmq's own TypeScript with library/lang/typescript.ixml.
  test_without        Build without some parts and test, eg WITHOUT="IXML JSON".
  test_excluded       Build dist xmq.c with each XMQ_NO_... define, as C and C++.
  run_benchmarks      Run benchmarks/ with xmq and xmqj. SAVE=true stores the results.

Fuzz:
  build_fuzz_clang, run_fuzz_clang    libFuzzer + ASan/UBSan over all parsers and printers.
  build_fuzz_clang_<type>, run_fuzz_clang_<type>
                      Only one parser, <type> is xmq, xml, html, json, yaml, ixml (grammars),
                      ixmlparse (grammar NUL content), select3 or xslt30 (stylesheet NUL source).
  extract_fuzz_clang_seeds  Create the seeds in fuzz_testcases/clang.
  afl_prepared        Download and unpack AFL++ and clang into AFLplusplus/.
  build_fuzz          Build xmq for AFL++.
  run_fuzz_xmq, run_fuzz_yaml, run_fuzz_yaml_until_crash
                      Run AFL++ on the xmq or yaml parser.
  fuzz_parse_print    Random xmq through the parsers and printers of C, Java and javascript.
                      CASES=n per round, ROUNDS=n (0 until stopped), SEED=n repeats a run.
  disable_address_randomization, enable_address_randomization   (uses sudo)

Install and release:
  install, uninstall  Install the release into DESTDIR.
  install_user, uninstall_user  Install into ~/.local.
  release_major, release_minor, release_patch, release_rc   Bump the version.
  deploy              Run scripts/deploy.sh.
  push_edge           Move the edge tag to HEAD and force push the tags.

Other:
  clean               Remove the release, debug, asan and fuzz builds, build/xmqj and build/xmqjs.
  clean-all           Remove the whole build directory, including the configuration.
  import_category     Print the code points of a unicode category, CATEGORY=Ll.
  help                Show this text.
endef
export HELP_TEXT

help:
	@if [ -t 1 ]; then \
	    esc=$$(printf '\033'); \
	    echo "$$HELP_TEXT" | sed "s/^  \([a-z][^ ,]*\(, [^ ,]*\)*\)/  $${esc}[1;32m\1$${esc}[0m/"; \
	else \
	    echo "$$HELP_TEXT"; \
	fi

BUILDDIRS:=$(dir $(realpath $(filter-out build/java/%,$(filter-out build/default/%,$(wildcard build/*/spec.mk)))))
FIRSTDIR:=$(word 1,$(BUILDDIRS))

ifneq (,$(VERBOSE))
$(info BUILDDIRS=$(BUILDDIRS))
endif

ifeq (,$(BUILDDIRS))
    ifneq (clean,$(findstring clean,$(MAKECMDGOALS)))
        ifneq (xmqj,$(findstring xmqj,$(MAKECMDGOALS)))
            ifneq (xmqjc,$(findstring xmqjc,$(MAKECMDGOALS)))
                ifneq (testj,$(findstring testj,$(MAKECMDGOALS)))
                    ifneq (help,$(findstring help,$(MAKECMDGOALS)))
                        ifneq (xmq_node_package,$(findstring xmq_node_package,$(MAKECMDGOALS)))
                            ifneq (libxmq_lite,$(findstring libxmq_lite,$(MAKECMDGOALS)))
                                $(error Run configure first!)
                            endif
                        endif
                    endif
                endif
            endif
        endif
    endif
endif

SILENT?=nosilent

ifeq ($(SILENT),nosilent)
SILENCER:=
else
SILENCER:=| (grep ERR | true)
endif

# Only the build for one host, eg make release winapi64 (a pattern with two % does not
# match anywhere in the name, so findstring).
ifeq (winapi64,$(findstring winapi64,$(MAKECMDGOALS)))
BUILDDIRS:=$(foreach d,$(BUILDDIRS),$(if $(findstring x86_64-w64-mingw32,$(d)),$(d)))
endif

ifeq (linux64,$(findstring linux64,$(MAKECMDGOALS)))
BUILDDIRS:=$(foreach d,$(BUILDDIRS),$(if $(findstring x86_64-pc-linux-gnu,$(d)),$(d)))
endif

ifeq (osx64,$(findstring osx64,$(MAKECMDGOALS)))
BUILDDIRS:=$(foreach d,$(BUILDDIRS),$(if $(findstring x86_64-apple-darwin,$(d)),$(d)))
endif

ifeq (arm32,$(findstring arm32,$(MAKECMDGOALS)))
BUILDDIRS:=$(foreach d,$(BUILDDIRS),$(if $(findstring arm-unknown-linux-gnueabihf,$(d)),$(d)))
endif

ifneq (,$(findstring filc,$(MAKECMDGOALS))$(filter fil,$(strip $(BINARY))))
ifeq (1,$(words $(BINARY)))
BUILDDIRS:=$(foreach d,$(BUILDDIRS),$(if $(findstring -filc-,$(d)),$(d)))
endif
endif

# The build dirs whose binaries can be run by the tests, ie not the windows builds
# (eg x86_64-w64-mingw32 or i686-w64-mingw32), they are built but not tested.
# The Fil-C build is only tested as a release, no debug or asan is built there when there are others.
DEBUGDIRS:=$(or $(strip $(foreach d,$(BUILDDIRS),$(if $(findstring -filc-,$(d)),,$(d)))),$(BUILDDIRS))
TESTDIRS:=$(foreach d,$(BUILDDIRS),$(if $(findstring -w64-mingw32,$(d)),,$(d)))

# In a copy made for make test RUN=name (XMQ_TEST_COPY) the binaries are already there.
ifeq ($(XMQ_TEST_COPY),)
#i:build The release xmq, libxmq.a and libxmq.so for every configured host.
release:
	@if [ -n "$(VERBOSE)" ]; then echo "Building release for $(words $(BUILDDIRS)) host(s)."; fi
	@for x in $(BUILDDIRS); do $(if $(VERBOSE),echo; echo Building $$(basename $$x) ;) $(MAKE) --no-print-directory -C $$x release ; done
	@mkdir -p build && cp scripts/build_xmq.sh build/xmq && chmod +x build/xmq
else
release debug asan: ;
endif

# Only the C command line xmq, or only the C library libxmq.a and libxmq.so, of the release.
#i:build Only the release command line xmq.
xmq:
	@for x in $(BUILDDIRS); do $(if $(VERBOSE),echo; echo Building xmq $$(basename $$x) ;) $(MAKE) --no-print-directory -C $$x release_xmq ; done
	@mkdir -p build && cp scripts/build_xmq.sh build/xmq && chmod +x build/xmq

#i:build Only the release library libxmq.a and libxmq.so.
libxmq:
	@for x in $(BUILDDIRS); do $(if $(VERBOSE),echo; echo Building libxmq $$(basename $$x) ;) $(MAKE) --no-print-directory -C $$x release_libxmq ; done

ifeq ($(XMQ_TEST_COPY),)
#i:build The debug build.
debug:
	@if [ -n "$(VERBOSE)" ]; then echo "Building debug for $(words $(DEBUGDIRS)) host(s)."; fi
	@for x in $(DEBUGDIRS); do $(if $(VERBOSE),echo; echo Building $$(basename $$x) ;) $(MAKE) --no-print-directory -C $$x debug ; done
	@mkdir -p build && cp scripts/build_xmq.sh build/xmq && chmod +x build/xmq

#i:build The build with AddressSanitizer.
asan:
	@if [ -n "$(VERBOSE)" ]; then echo "Building asan for $(words $(DEBUGDIRS)) host(s)."; fi
	@for x in $(DEBUGDIRS); do $(if $(VERBOSE),echo; echo Building $$(basename $$x) ;) $(MAKE) --no-print-directory -C $$x asan ; done
	@mkdir -p build && cp scripts/build_xmq.sh build/xmq && chmod +x build/xmq
endif

# build/xmq runs the latest built xmq (release, debug or asan) with the library of the
# source tree, eg build/xmq :ixml:data/csv foo.csv, see scripts/build_xmq.sh.
build/xmq: scripts/build_xmq.sh
	@mkdir -p build
	@cp scripts/build_xmq.sh build/xmq
	@chmod +x build/xmq

# AFL++ packages fetched and locally unpacked (no root, cmake or clang install needed)
AFL_DEBS:=afl++ clang clang-19 libclang1-19 libclang-common-19-dev libclang-cpp19 libclang-rt-19-dev libllvm19 llvm-19-linker-tools

# Download the AFL++ and clang .debs and unpack them under AFLplusplus/usroot
afl_prepared:
	@mkdir -p AFLplusplus/debs
	@for pkg in $(AFL_DEBS); do \
		ls AFLplusplus/debs/$${pkg}_*.deb >/dev/null 2>&1 || \
		( cd AFLplusplus/debs && apt-get download $$pkg ) || exit 1; \
	done
	@ls AFLplusplus/usroot/usr/bin/afl-cc AFLplusplus/usroot/usr/bin/clang-19 >/dev/null 2>&1 || \
	( for d in AFLplusplus/debs/*.deb; do dpkg -x $$d AFLplusplus/usroot || exit 1; done )

build_fuzz: afl_prepared
	@echo Building fuzz for $(words $(BUILDDIRS)) host\(s\).
	@for x in $(BUILDDIRS); do echo; echo Building $$(basename $$x) ; \
	AFL_HARDEN=1 \
	AFL_CC=$(CURDIR)/AFLplusplus/usroot/usr/bin/clang-19 \
	PATH=$(CURDIR)/AFLplusplus/usroot/usr/bin:$$PATH \
	LD_LIBRARY_PATH=$(CURDIR)/AFLplusplus/usroot/usr/lib/x86_64-linux-gnu \
	AFL_PATH=$(CURDIR)/AFLplusplus/usroot/usr/lib/afl \
	$(MAKE) --no-print-directory -C $$x CC=$(CURDIR)/AFLplusplus/usroot/usr/bin/afl-clang-fast fuzz ; done

run_fuzz_xmq:
	$(CURDIR)/AFLplusplus/usroot/usr/bin/afl-fuzz -i fuzz_testcases/xmq -o fuzz_findings_xmq -- build/x86_64-pc-linux-gnu/fuzz/xmq -

run_fuzz_yaml:
	$(CURDIR)/AFLplusplus/usroot/usr/bin/afl-fuzz -i fuzz_testcases/yaml -o fuzz_findings_yaml -- build/x86_64-pc-linux-gnu/fuzz/xmq --yaml -

# In-process libFuzzer harness (tests/fuzz/fuzz_xmq.c) over the parsers and printers,
# built with clang + AddressSanitizer + UndefinedBehaviorSanitizer from its own
# amalgamation of the parts (like dist/xmq.c, but dist/ is left untouched). The first input byte selects the content type.
#   make build_fuzz_clang
#   make run_fuzz_clang
FUZZ_CLANG_DIR:=$(FIRSTDIR)fuzz_clang
FUZZ_CLANG?=clang
FUZZ_CLANG_FLAGS?=

build_fuzz_clang:
	@mkdir -p $(FUZZ_CLANG_DIR)
	@./scripts/build_xmq_from_parts.sh $(FUZZ_CLANG_DIR) src/main/c/xmq.c dist/VERSION
	@cp $(FUZZ_CLANG_DIR)/xmq-in-progress $(FUZZ_CLANG_DIR)/xmq.c
	$(FUZZ_CLANG) -O1 -g -fno-omit-frame-pointer -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined \
	  $(FUZZ_CLANG_FLAGS) -Isrc/main/c -o $(FUZZ_CLANG_DIR)/fuzzxmq tests/fuzz/fuzz_xmq.c $(FUZZ_CLANG_DIR)/xmq.c -lm
	@echo "Built $(FUZZ_CLANG_DIR)/fuzzxmq"

# Seeds: the first byte is the content type index (0 xmq, 1 xml, 2 html, 3 json, 4 yaml, 9 clines).
extract_fuzz_clang_seeds:
	@rm -rf fuzz_testcases/clang && mkdir -p fuzz_testcases/clang
	@for f in fuzz_testcases/xmq/*; do { printf '\000'; cat $$f; } > fuzz_testcases/clang/xmq_$$(basename $$f); done
	@for f in tests/libxml2/test/*.xml; do [ $$(wc -c < $$f) -le 4096 ] && { printf '\001'; cat $$f; } > fuzz_testcases/clang/xml_$$(basename $$f); done; true
	@for f in tests/libxml2/test/HTML/*.html; do [ $$(wc -c < $$f) -le 4096 ] && { printf '\002'; cat $$f; } > fuzz_testcases/clang/html_$$(basename $$f); done; true
	@for f in fuzz_testcases/json/*; do { printf '\003'; cat $$f; } > fuzz_testcases/clang/json_$$(basename $$f); done
	@for f in fuzz_testcases/yaml/*; do { printf '\004'; cat $$f; } > fuzz_testcases/clang/yaml_$$(basename $$f); done
	@./tests/fuzz/extract_ixml_seeds.py grammar fuzz_testcases/clang '\005' > /dev/null
	@./tests/fuzz/extract_ixml_seeds.py parse fuzz_testcases/clang '\006' > /dev/null
	@./tests/fuzz/extract_xslt30_seeds.py fuzz_testcases/clang '\010' > /dev/null
	@printf '\011/r/a/@x="1"\n/r/a="q\\n"\n/r/p:b=""\n' > fuzz_testcases/clang/clines_seed
	@echo "Extracted $$(ls fuzz_testcases/clang | wc -l) seeds into fuzz_testcases/clang"

# New inputs go into fuzz_findings_clang/corpus, crashes into fuzz_findings_clang.
run_fuzz_clang: build_fuzz_clang
	@if [ ! -d fuzz_testcases/clang ]; then $(MAKE) --no-print-directory extract_fuzz_clang_seeds; fi
	@mkdir -p fuzz_findings_clang/corpus
	$(FUZZ_CLANG_DIR)/fuzzxmq -artifact_prefix=fuzz_findings_clang/ -timeout=10 fuzz_findings_clang/corpus fuzz_testcases/clang

# Fuzz only one parser, eg make run_fuzz_clang_xmq or run_fuzz_clang_json: the harness is
# built with the content type fixed (0 xmq, 1 xml, 2 html, 3 json, 4 yaml, 5 ixml, an ixml
# grammar, 6 ixmlparse, a grammar NUL content, 7 select3, an XPath 3.1 expression on a fixed
# document, 8 xslt30, a stylesheet NUL a source document, 9 clines), the inputs are
# plain files of that type (seeds fuzz_testcases/<type> or FUZZ_SEEDS_<type>), findings go into
# fuzz_findings_clang_<type>. Add the type byte (eg \003 for json) first when adding a
# finding to tests/fuzz/regressions.txt.
FUZZ_TYPE_xmq:=0
FUZZ_TYPE_xml:=1
FUZZ_TYPE_html:=2
FUZZ_TYPE_json:=3
FUZZ_TYPE_yaml:=4
FUZZ_TYPE_ixml:=5
FUZZ_TYPE_ixmlparse:=6
FUZZ_TYPE_select3:=7
FUZZ_TYPE_xslt30:=8
FUZZ_TYPE_clines:=9
# The seeds, fuzz_testcases/<type> unless the test suite has better ones.
FUZZ_SEEDS_xml:=tests/libxml2/test
FUZZ_SEEDS_html:=tests/libxml2/test/HTML
FUZZ_SEEDS_select3:=fuzz_testcases/select3
FUZZ_SEEDS_xslt30:=fuzz_testcases/xslt30
FUZZ_SEEDS_ixml:=fuzz_testcases/ixml
FUZZ_SEEDS_ixmlparse:=fuzz_testcases/ixmlparse

build_fuzz_clang_%:
	@$(MAKE) --no-print-directory build_fuzz_clang FUZZ_CLANG_DIR=$(FIRSTDIR)fuzz_clang_$* FUZZ_CLANG_FLAGS="$(FUZZ_CLANG_FLAGS) -DFUZZ_CONTENT_TYPE=$(FUZZ_TYPE_$*)"

# The select3 seeds are the expressions of tests/select3_*.test and of the QT3 test sets.
fuzz_testcases/select3:
	@./tests/fuzz/extract_select3_seeds.py fuzz_testcases/select3

run_fuzz_clang_select3: fuzz_testcases/select3

# The xslt30 seeds are the stylesheets and source documents of the W3C XSLT 3.0 suite.
fuzz_testcases/xslt30:
	@./tests/fuzz/extract_xslt30_seeds.py fuzz_testcases/xslt30

run_fuzz_clang_xslt30: fuzz_testcases/xslt30

# The ixml seeds are the grammars (and contents) of tests/ixml_*.test, of the library and of
# the ixml community suite.
fuzz_testcases/ixml:
	@./tests/fuzz/extract_ixml_seeds.py grammar fuzz_testcases/ixml

fuzz_testcases/ixmlparse:
	@./tests/fuzz/extract_ixml_seeds.py parse fuzz_testcases/ixmlparse

run_fuzz_clang_ixml: fuzz_testcases/ixml
run_fuzz_clang_ixmlparse: fuzz_testcases/ixmlparse

run_fuzz_clang_%: build_fuzz_clang_%
	@mkdir -p fuzz_findings_clang_$*/corpus
	$(FIRSTDIR)fuzz_clang_$*/fuzzxmq -artifact_prefix=fuzz_findings_clang_$*/ -timeout=10 fuzz_findings_clang_$*/corpus $(or $(FUZZ_SEEDS_$*),fuzz_testcases/$*)

run_fuzz_yaml_until_crash:
	$(CURDIR)/scripts/fuzz_until_crash.sh \
		$(CURDIR)/AFLplusplus/usroot/usr/bin/afl-fuzz \
		fuzz_testcases/yaml \
		fuzz_findings_yaml \
		build/x86_64-pc-linux-gnu/fuzz/xmq --yaml -

lcov:
	@echo Generating code coverage $(words $(BUILDDIRS)) host\(s\).
	@for x in $(BUILDDIRS); do $(if $(VERBOSE),echo; echo Building $$(basename $$x) ;) $(MAKE) --no-print-directory -C $$x debug lcov ; done

# Bump major number
release_major:
	@./scripts/release.sh major

# Bump minor number
release_minor:
	@./scripts/release.sh minor

# Bump patch number
release_patch:
	@./scripts/release.sh patch

# Bump release candidate number, ie a bug in the previous RC was found!
release_rc:
	@./scripts/release.sh rc

deploy:
	@./scripts/deploy.sh

#i:build Regenerate the amalgamation dist/xmq.c and dist/xmq.h, build the dist examples.
dist: dist_files
	@(cd dist; make example; make examplecc; make example_selection)

# Bring dist/VERSION, dist/xmq.c and dist/xmq.h up to date. They are only rewritten when they
# change, dist/xmq.c with a rename (make/Main.mk), so they never go missing while something
# compiles them. The tests depend on it, tests/test_dist.sh only builds the dist examples.
dist_files:
	@echo "$(DIST_VERSION)" > dist/VERSION.tmp
	@if cmp -s dist/VERSION.tmp dist/VERSION; then rm -f dist/VERSION.tmp; else mv dist/VERSION.tmp dist/VERSION; fi
	@$(MAKE) --no-print-directory -C $(FIRSTDIR) release $(shell pwd)/dist/xmq.c $(shell pwd)/dist/xmq.h

java:
	@mvn -B -q package -Dgpg.skip=true

java_install:
	@mvn -B -q install -Dgpg.skip=true

java_sign:
	@mvn -B -q package

java_install_sign:
	@mvn -B -q install

.PHONY: dist

# Release the library (all of it, or NAME=lang/c only): the versioned copies, library/index.xmq
# and the released files in build/library for the upload, see scripts/release_library.py.
release_library:
	@./scripts/release_library.py $(if $(NAME),--name=$(NAME))

# Run the ixml community group test suite (cloned into 3rdparty/ixml if it is missing),
# the catalogs are followed and the results verified with xmq, see tests/test_ixml_standard.sh.
# Run it with another ixml processor: make test_ixml_standard PROCESSOR=xmqj (or coffeepot, markup-blitz)
# Only some tests: make test_ixml_standard FILTER=ambiguous
#i:test/grammars The ixml community test suite.
test_ixml_standard: release
	@for x in $(TESTDIRS); do XMQ=$${x}release/xmq FILTER="$(FILTER)" ./tests/test_ixml_standard.sh $(or $(PROCESSOR),xmq) $${x}release/test_output/ixml_standard/$(or $(PROCESSOR),xmq) || exit 1 ; done

#i:test/grammars The ixml community test suite run with xmq.
test_ixml_standard_xmq:
	@$(MAKE) --no-print-directory test_ixml_standard PROCESSOR=xmq

# With a java daemon of its own, DAEMON=no without.
#i:test/grammars The ixml community test suite run with xmqj.
test_ixml_standard_xmqj: build/xmqj
	@./tests/with_java_daemon.sh $(MAKE) --no-print-directory test_ixml_standard PROCESSOR=xmqj

# The same test suite run with coffeepot or markup-blitz (found in PATH or ~/bin), xmq
# still makes the plan and verifies the results. Each starts a JVM per test, so these
# take several minutes.
#i:test/grammars The ixml community test suite run with coffeepot.
test_ixml_standard_coffeepot:
	@$(MAKE) --no-print-directory test_ixml_standard PROCESSOR=coffeepot

#i:test/grammars The ixml community test suite run with markup-blitz.
test_ixml_standard_markup_blitz:
	@$(MAKE) --no-print-directory test_ixml_standard PROCESSOR=markup-blitz

# Run the ixml tests (the ixml examples, negative lookahead, costs, left recursion, ixml
# parsing and the library tests) with markup-blitz as the ixml engine (XMQ_IXML_ENGINE),
# to check that it agrees with xmq, in particular on the extensions ! and =<.
# The results are compared by meaning, see tests/test_ixml_external_engine.sh.
# Only some tests: make test_markup_blitz FILTER=ixml_not
#i:test/grammars The ixml tests with markup-blitz as the ixml engine.
test_markup_blitz: release
	@for x in $(TESTDIRS); do FILTER="$(FILTER)" ./tests/test_ixml_external_engine.sh $${x}release/xmq $${x}release/test_output/markup_blitz markup-blitz || exit 1 ; done

# The same with kaffepot, a script around coffeepot with the same command line as
# markup-blitz (kaffepot grammar.ixml input.txt). If the coffeepot used does not support
# ! and =< (found with a probe grammar), the tests whose grammar uses them are expected to fail.
# coffeepot counts the position of a failure differently (eg column 2 for the ! in hi!,
# where xmq and markup-blitz say column 3), so only that both fail is compared.
#i:test/grammars The ixml tests with kaffepot as the ixml engine, only with TEST_KAFFEPOT=true.
test_kaffepot: release
	@for x in $(TESTDIRS); do XMQ_IXML_ENGINE_COMPARE_POSITION=no FILTER="$(FILTER)" ./tests/test_ixml_external_engine.sh $${x}release/xmq $${x}release/test_output/kaffepot kaffepot || exit 1 ; done

# Parse all of xmq's own preprocessed C source (the .o.source files created by the build)
# using the C grammar library/lang/c.ixml. Takes a few minutes, therefore not part of make test.
# Only test some files: make test_c_parse_myself FILTER=ixml.c or FILTER=ixml.c,xmq.c
#i:test/parse-myself Parse the C source of xmq with library/lang/c.ixml (minutes).
test_c_parse_myself: release
	@for x in $(TESTDIRS); do if [ ! -f $${x}release/xmq ]; then echo "Run make first. $${x}release/xmq not found."; exit 1; fi ; FILTER="$(FILTER)" $(if $(JOBS),JOBS="$(JOBS)") ./tests/test_c_parse_myself.sh $${x}release/xmq $${x}release/test_output/c_parse_myself $${x}release || exit 1 ; done

# The same as test_c_parse_myself, but with a C parser generated from c.ixml
# (xmqj :generate-parser --c) instead of the ixml engine. Takes seconds
# instead of minutes, but cannot detect ambiguities. Needs make xmqj.
#i:test/parse-myself Parse the C source of xmq with a generated C parser (seconds, needs xmqj).
test_c_parse_myself_fast: build/xmqj release
	@for x in $(TESTDIRS); do if [ ! -f $${x}release/xmq ]; then echo "Run make first. $${x}release/xmq not found."; exit 1; fi ; XMQJ=build/xmqj FILTER="$(FILTER)" $(if $(filter undefined,$(origin EXCLUDE)),,EXCLUDE="$(EXCLUDE)") $(if $(JOBS),JOBS="$(JOBS)") ./tests/test_c_parse_myself.sh $${x}release/xmq $${x}release/test_output/c_parse_myself_fast $${x}release || exit 1 ; done

# Parse all of xmq's own Java source (the .java files tracked by git) using the Java
# grammar library/lang/java.ixml. Only test some files: make test_java_parse_myself FILTER=Main.java
#i:test/parse-myself Parse the Java source of xmq with library/lang/java.ixml.
test_java_parse_myself: release
	@for x in $(TESTDIRS); do if [ ! -f $${x}release/xmq ]; then echo "Run make first. $${x}release/xmq not found."; exit 1; fi ; FILTER="$(FILTER)" $(if $(JOBS),JOBS="$(JOBS)") ./tests/test_java_parse_myself.sh $${x}release/xmq $${x}release/test_output/java_parse_myself || exit 1 ; done

# The same as test_java_parse_myself, but with a C parser generated from java.ixml
# (xmqj :generate-parser --c) instead of the ixml engine, and every tree is also cleaned
# with library/lang/java.xslq. Takes seconds, but cannot detect ambiguities. Needs make xmqj.
#i:test/parse-myself Parse the Java source of xmq with a generated C parser (needs xmqj).
test_java_parse_myself_fast: build/xmqj release
	@for x in $(TESTDIRS); do if [ ! -f $${x}release/xmq ]; then echo "Run make first. $${x}release/xmq not found."; exit 1; fi ; XMQJ=build/xmqj FILTER="$(FILTER)" $(if $(filter undefined,$(origin EXCLUDE)),,EXCLUDE="$(EXCLUDE)") $(if $(JOBS),JOBS="$(JOBS)") ./tests/test_java_parse_myself.sh $${x}release/xmq $${x}release/test_output/java_parse_myself_fast || exit 1 ; done

# Parse every TypeScript file of xmq with library/lang/typescript.ixml and clean the trees
# with library/lang/typescript.xslq. Takes seconds.
#i:test/parse-myself Parse the TypeScript of xmq with library/lang/typescript.ixml.
test_typescript_parse_myself: release
	@for x in $(TESTDIRS); do if [ ! -f $${x}release/xmq ]; then echo "Run make first. $${x}release/xmq not found."; exit 1; fi ; FILTER="$(FILTER)" $(if $(JOBS),JOBS="$(JOBS)") ./tests/test_typescript_parse_myself.sh $${x}release/xmq $${x}release/test_output/typescript_parse_myself || exit 1 ; done

# Generate C parsers (xmqj :generate-parser --c) for all LL(*) grammars with
# test inputs and compare their output with the ixml engine. Needs make xmqj.
#i:test/grammars Generated C and Java parsers against the ixml engine (>2 min, needs xmqj).
test_generate_parser: build/xmqj release
	@for x in $(TESTDIRS); do ./tests/test_generate_parser.sh $${x}release/xmq build/xmqj $${x}release/test_output/generate_parser || exit 1 ; done

# Regenerate the committed generated parsers, needs build/xmqj (make xmqj).
#i:build Regenerate the committed parsers and command tables (needs xmqj).
# The generated part of the man page doc/xmq.1, from the command registry.
man:
	scripts/generate_man.sh $(FIRSTDIR)/release/xmq > doc/xmq.1.tmp
	mv doc/xmq.1.tmp doc/xmq.1
	@echo "Generated doc/xmq.1"

generate_parsers: build/xmqj
	build/xmqj :generate-parser --c src/main/internal_library/xmqcli.ixml --prefix=xmqcli > src/main/c/xmq-cli-parser.h.tmp
	mv src/main/c/xmq-cli-parser.h.tmp src/main/c/xmq-cli-parser.h
	@echo "Generated src/main/c/xmq-cli-parser.h"
	scripts/generate_xpath31_parser.sh build/xmqj src/main/c/parts/xml_xpath31_parser.c
	@echo "Generated src/main/c/parts/xml_xpath31_parser.c"
	build/xmqj :generate-parser --java src/main/internal_library/xmqcli.ixml --package=org.libxmq.imp --class=XMQCliParser > src/main/java/org/libxmq/imp/XMQCliParser.java.tmp
	mv src/main/java/org/libxmq/imp/XMQCliParser.java.tmp src/main/java/org/libxmq/imp/XMQCliParser.java
	@echo "Generated src/main/java/org/libxmq/imp/XMQCliParser.java"
	@mkdir -p src/main/java/org/libxmq/imp/xml/xpath31
	build/xmqj :generate-parser --java library/lang/xpath31.ixml --package=org.libxmq.imp.xml.xpath31 --class=XPath31Parser > src/main/java/org/libxmq/imp/xml/xpath31/XPath31Parser.java.tmp
	mv src/main/java/org/libxmq/imp/xml/xpath31/XPath31Parser.java.tmp src/main/java/org/libxmq/imp/xml/xpath31/XPath31Parser.java
	@echo "Generated src/main/java/org/libxmq/imp/xml/xpath31/XPath31Parser.java"
	build/xmqj :generate-cli-commands --c src/main/internal_library/xmqcommands.xmq > src/main/c/xmq-cli-commands.h.tmp
	mv src/main/c/xmq-cli-commands.h.tmp src/main/c/xmq-cli-commands.h
	@echo "Generated src/main/c/xmq-cli-commands.h"
	build/xmqj :generate-cli-commands --java src/main/internal_library/xmqcommands.xmq > src/main/java/org/libxmq/imp/XMQCliCommands.java.tmp
	mv src/main/java/org/libxmq/imp/XMQCliCommands.java.tmp src/main/java/org/libxmq/imp/XMQCliCommands.java
	@echo "Generated src/main/java/org/libxmq/imp/XMQCliCommands.java"

# Run the xmq examples of the test suite through library/core/xmq.ixml (ixml
# engine, generated C parser if build/xmqj exists, and the xmq.xslq round trip).
# Part of make test.
#i:test/grammars The xmq examples through library/core/xmq.ixml.
test_xmq_grammar: release
	@for x in $(TESTDIRS); do ./tests/test_xmq_grammar.sh $${x}release/xmq build/xmqj $${x}release/test_output/xmq_grammar || exit 1 ; done

# Compare library/lang/xmq-hilit.ixml with the colors of :render-html on every xmq file of
# the repository (about 2 minutes, not part of make test).
#i:test/grammars library/lang/xmq-hilit.ixml against the colors of :render-html (~2 min).
test_xmq_hilit: release
	@./tests/test_xmq_hilit.sh build/default/release/xmq build/default/release/test_output/xmq_hilit

# The web site in a headless Firefox driven over WebDriver BiDi, tests/web/test_*.mjs.
#i:test/wasm-and-web The web site in a headless Firefox (needs libxmq_wasm, firefox and node).
test_interactive_web: web
	@./tests/test_interactive_web.sh build/web build/default/release/test_output/interactive_web

# Build and run the C and Java examples in examples and compare their output,
# the Java examples are skipped unless make xmqj has been run.
#i:test/grammars Build, run and compare the C and Java examples.
test_examples: release
	@./tests/test_examples.sh build/default/release build/test_examples

# Run the benchmarks in benchmarks/ with xmq and xmqj (if built), the results are
# written to benchmarks/results_temporary.xmq. SAVE=true stores them in results.xmq.
run_benchmarks: release
	@SAVE=$(SAVE) $(if $(REPEAT),REPEAT=$(REPEAT)) ./benchmarks/run_benchmarks.sh

# Check that the library ixml files execute identically with xmq, markup-blitz and coffeepot:
# the library tests with xmq's own ixml engine, then with markup-blitz and kaffepot as the
# engine (XMQ_IXML_ENGINE), compared by meaning, see tests/test_ixml_external_engine.sh.
# kaffepot is a script around coffeepot where -g: and -i: are added. If an engine does not
# support ! and =< (found with a probe grammar), the tests whose grammar uses them are
# expected to fail. All three are run, the target fails if any of them fails.
#i:test/grammars The library tests with xmq and markup-blitz, and kaffepot with TEST_KAFFEPOT=true.
test_library: release
	@status=0; \
	for x in $(TESTDIRS); do \
	    ./tests/test_library.sh $${x}release/xmq $${x}release/test_output/library || status=1; \
	    FILTER=library ./tests/test_ixml_external_engine.sh $${x}release/xmq $${x}release/test_output/library_markup_blitz markup-blitz || status=1; \
	    XMQ_IXML_ENGINE_COMPARE_POSITION=no FILTER=library ./tests/test_ixml_external_engine.sh $${x}release/xmq $${x}release/test_output/library_kaffepot kaffepot || status=1; \
	done; \
	exit $$status

#i:test/main The tests with the eclipse cproject build.
teste: test_eclipse

# Differential tests of the native xml parts against libxml2 and libxslt, needs
# 3rdparty/fetch_and_build.sh libxml2 and 3rdparty/fetch_and_build.sh libxslt
# FUZZ=count:seed sets the size of the html fuzz run (default 2000:1).
# The QT3 test sets of tests/qt3/test_sets.txt with select3 (XPath 3.1), needs
# 3rdparty/fetch_and_build.sh qt3tests, optional dev test.
test_qt3: release
	@for x in $(TESTDIRS); do ./tests/test_qt3.sh $${x}release $${x}release/test_output/qt3 || exit 1 ; done

# The same test sets with the XPath 3.1 evaluator of xmqj, compared with xmq case by case: the
# syntax tree or static error, and the result. Optional dev test.
test_qt3j: release build/xmqj
	@for x in $(TESTDIRS); do ./tests/test_qt3j.sh $${x}release $${x}release/test_output/qt3j || exit 1 ; done

# The same test sets with only the evaluator of xmqj, as test_qt3 with that of xmq.
test_qt3_xmqj: build/xmqj
	@./tests/test_qt3_xmqj.sh build/test_output/qt3_xmqj

# select3 (XPath 3.1) against Saxon-HE, item by item, needs Saxon-HE 13.1 in ~/.m2 and a
# JDK, optional dev test.
test_saxon: release
	@for x in $(TESTDIRS); do ./tests/test_saxon.sh $${x}release $${x}release/test_output/saxon || exit 1 ; done

# The W3C XSLT 3.0 test suite, needs 3rdparty/fetch_and_build.sh xslt30tests, optional dev
# test.
test_xslt30: release
	@for x in $(TESTDIRS); do ./tests/test_xslt30.sh $${x}release $${x}release/test_output/xslt30 || exit 1 ; done

# The same suite with the engine of xmqj, compared with xmq case by case. Optional dev test.
test_xslt30j: release build/xmqj
	@for x in $(TESTDIRS); do ./tests/test_xslt30j.sh $${x}release $${x}release/test_output/xslt30j || exit 1 ; done

# The interface of the XPath 3.1 evaluator that XSLT 3.0 uses, xmqj compared with xmq.
test_xslt30_host: release build/xmqj
	@for x in $(TESTDIRS); do ./tests/test_xslt30_host.sh $${x}release $${x}release/test_output/xslt30_host || exit 1 ; done

# The compiler of XSLT 3.0 stylesheets, xmqj compared with xmq.
test_xslt30_module: release build/xmqj
	@for x in $(TESTDIRS); do ./tests/test_xslt30_module.sh $${x}release $${x}release/test_output/xslt30_module || exit 1 ; done

# The same suite with only the engine of xmqj, as test_xslt30 with that of xmq.
test_xslt30_xmqj: release build/xmqj
	@./tests/test_xslt30j.sh $(FIRSTDIR)/release build/test_output/xslt30_xmqj java

# The same suite with Saxon-HE, needs also Saxon-HE 13.1 in ~/.m2 and a JDK. Compares with
# the results of test_xslt30 when that has been run, optional dev test.
test_saxon_xslt: release
	@for x in $(TESTDIRS); do ./tests/test_saxon_xslt.sh $${x}release $${x}release/test_output/saxon_xslt $${x}release/test_output/xslt30 || exit 1 ; done

# The Unicode normalization forms of select3 against NormalizationTest.txt, needs
# 3rdparty/fetch_and_build.sh ucd, optional dev test.
test_normalization:
	@./tests/test_normalization.sh build/test_output/normalization

# The UCA collation of select3 against CollationTest_*_SHORT.txt, needs
# 3rdparty/fetch_and_build.sh ucd, optional dev test.
test_collation:
	@./tests/test_collation.sh build/test_output/collation

#i:test/main The native xml parts against the real libxml2 and libxslt (>10 min).
testdiff:
	@echo "Running differential tests against libxml2"
	@./tests/xml_diff/run.sh build/xml_diff

# Compare the C and the Java command lines byte for byte (to-xml, also after expand-entities)
# on all xml files of the repository and the libxml2 test suite. JOBS=n or make -jn parallel jobs (default all cores).
#i:test/main The C xmq against the Java xmqj byte for byte (~1 min with many cores).
testcj: build/xmqj release
	@echo "Comparing the C and Java command lines"
	@for x in $(TESTDIRS); do JOBS="$(JOBS)" ./tests/test_cj.sh $${x}release/xmq build/xmqj $${x}release/test_output/cj || exit 1 ; done
	@echo "Comparing the ixml engines of the C and Java command lines"
	@for x in $(TESTDIRS); do JOBS="$(JOBS)" ./tests/test_ixml_glr.sh $${x}release/xmq build/xmqj $${x}release/test_output/cj_ixml || exit 1 ; done

# Build xmq with parts excluded and run tests/test.sh on it, the tests that need an
# excluded part are skipped (xmq --features). WITHOUT is one or more of
# XMQ_PRINTING JSON YAML LIBXSLT XSD IXML HTML, eg: make test_without WITHOUT="IXML JSON"
WITHOUT_DIR:=$(CURDIR)/build/without_$(shell echo $(WITHOUT) | tr 'A-Z ' 'a-z_')
#i:test/variants [WITHOUT=IXML JSON] Build without some parts and test: XMQ_PRINTING JSON YAML LIBXSLT XSD IXML HTML.
test_without:
	@if [ -z "$(WITHOUT)" ]; then echo 'Usage: make test_without WITHOUT="IXML JSON"'; exit 1; fi
	@JOBS="$(JOBS)" ./tests/build_without.sh $(WITHOUT_DIR) $(WITHOUT)
	@./tests/test.sh $(WITHOUT_DIR)/release $(WITHOUT_DIR)/release/test_output

# Build the dist style xmq.c with each of the XMQ_NO_... defines (xmq.h) that exclude a
# part, as C and C++, and check that the excluded api returns errors. JOBS=n parallel builds.
#i:test/variants Build dist xmq.c with each XMQ_NO_... define, as C and C++.
test_excluded:
	@JOBS="$(JOBS)" ./tests/test_excluded.sh build/test_excluded

# The test targets first build what they test, so that tests never run on old binaries.
# Run the tests on a windows build with wine: test_wine_32 for i686-w64-mingw32 and
# test_wine_64 for x86_64-w64-mingw32, configure them first with
# ./configure --host=i686-w64-mingw32 (or x86_64-w64-mingw32), which also points build/default
# at the windows build. tests/test.sh runs xmq.exe with wine (or $$WINE) and skips what is not
# implemented on windows (running other programs, eg for-each --shell).
WINE_DIR_32:=build/i686-w64-mingw32/
WINE_DIR_64:=build/x86_64-w64-mingw32/
#i:test/variants:test_wine_32 The tests with the 32 bit windows build under wine (configure it first).
#i:test/variants:test_wine_64 The tests with the 64 bit windows build under wine (configure it first).
test_wine_32 test_wine_64: test_wine_%:
	@d=$(WINE_DIR_$*); \
	if [ ! -f $${d}spec.mk ]; then echo "No $$d, configure it first, eg ./configure --host=$$(basename $$d)"; exit 1; fi; \
	if ! command -v $${WINE:-wine} > /dev/null; then echo "Cannot find wine, install it or set WINE"; exit 1; fi; \
	$(MAKE) --no-print-directory -C $$d release || exit 1; \
	echo "Running release tests with wine on $$(basename $$d)"; \
	export WINEDEBUG=$${WINEDEBUG:--all}; \
	./tests/test.sh $${d}release $${d}release/test_output $(FILTER) $(SILENCER)

# What the tests use is built first. In a copy made for RUN it is already there. Only these
# categories use the dist files, so that several make test CATEGORY= can run at the same time.
TEST_DIST:=$(if $(RUN)$(XMQ_TEST_COPY),,$(if $(filter dist excluded,$(or $(CATEGORY),dist)),dist_files))
TEST_BUILD:=$(sort $(filter release debug asan,$(BINARY)) $(if $(filter valgrind,$(BINARY)),debug) $(if $(filter fil,$(BINARY)),release))
TEST_HOSTS:=$(filter linux64 arm32 osx64 filc,$(MAKECMDGOALS))

#i:test/main The release build, C tests, libxml2/libxslt suites, fuzz regressions, grammar and examples.
test test_release: $(TEST_BUILD)
	$(if $(TEST_DIST),@$(MAKE) --no-print-directory $(TEST_DIST))
	@BINARY="$(BINARY)" CATEGORY="$(CATEGORY)" FILTER='$(FILTER)' RUN="$(RUN)" JOBS="$(JOBS)" MAKE="$(MAKE)" ./tests/run_tests.sh $(TESTDIRS) $(SILENCER)

#i:test/main A quick sanity test for small changes: the fast categories with the release.
test_fast: release
	@XMQ_TEST_FAST=true BINARY=release CATEGORY="$(CATEGORY)" FILTER='$(FILTER)' JOBS="$(JOBS)" ./tests/run_tests.sh $(TESTDIRS)

#i:test/main All the categories with every binary that is built (release, debug, asan, valgrind, fil).
test_all:
	@CATEGORY="$(CATEGORY)" FILTER='$(FILTER)' JOBS="$(JOBS)" MAKE="$(MAKE)" ./tests/test_all.sh $(TESTDIRS)

#i:test/main The tests with the debug build.
testd test_debug:
	@$(MAKE) --no-print-directory test BINARY=debug $(TEST_HOSTS)

#i:test/main The tests with the asan build.
testa test_asan:
	@$(MAKE) --no-print-directory test BINARY=asan $(TEST_HOSTS)

#i:test/main The tests with the debug build under valgrind.
testv test_valgrind:
	@$(MAKE) --no-print-directory test BINARY=valgrind $(TEST_HOSTS)

test_eclipse:
	@echo "Running eclipse xmq tests"
	cp build/default/spec.inc make/eclipse-cproject/Debug
	mkdir -p make/eclipse-cproject/Debug/test_output
	./tests/test.sh make/eclipse-cproject/Debug make/eclipse-cproject/Debug/test_output $(FILTER) $(SILENCER)

list-test-categories categories:
	@./tests/run_tests.sh --list

disable_address_randomization:
	@echo "Now running: echo 0 | sudo tee /proc/sys/kernel/randomize_va_space"
	echo 0 | sudo tee /proc/sys/kernel/randomize_va_space

enable_address_randomization:
	@echo "Now running: echo 2 | sudo tee /proc/sys/kernel/randomize_va_space"
	echo 2 | sudo tee /proc/sys/kernel/randomize_va_space

clean:
	@echo "Removing release, debug, asan, gtkdoc build dirs."
	@for x in $(BUILDDIRS); do echo; rm -rf $${x}release $${x}debug $${x}asan $${x}fuzz; done
	@rm -rf build/gtkdoc
	@rm -rf xmq_browsing*
	@rm -rf $(foreach b,release debug asan valgrind fil,build/test_*_$(b))
	@rm -f build/xmqj build/xmqjd
	@rm -rf build/classes
	@rm -rf build/xmqjs build/xmqjs.wasm build/xmq_node_package build/libxmq_lite/package build/libxmq_lite/test_output build/libxmq_lite/libxmq-lite-*.tgz build/libxmq_wasm

clean-all:
	@echo "Removing build directory containing configuration and artifacts."
	@rm -rf build

install_user:
	@./install.sh build/default/release "$(HOME)/.local"

uninstall_user:
	@./uninstall.sh "$(HOME)/.local"

install:
	@./install.sh build/default/release "$(DESTDIR)"

uninstall:
	@./uninstall.sh "$(DESTDIR)"

linux64:

arm32:

winapi64:

filc:

PACKAGE:=libxmq
PACKAGE_BUGREPORT:=
PACKAGE_NAME:=libxmq_name
PACKAGE_STRING:=libxmq_string
PACKAGE_TARNAME:=libxmq_tar
PACKAGE_URL:=https://libxmq.org/releases/libxmq.tgz
PACKAGE_VERSION:=$(shell cat dist/VERSION)

doxygen: build/doxygen

build/doxygen: build/Doxygenlayout.xml
	rm -rf build/doxygen
	mkdir -p build/doxygen
	doxygen doc/Doxyfile

build/Doxygenlayout.xml: doc/Doxygenlayout.xmq
	$(WEBXMQ) doc/Doxygenlayout.xmq :to-xml > $@.tmp
	mv $@.tmp $@

.PHONY: build/doxygen run_fuzz_yaml

import_category:
	@if [ "$(CATEGORY)" = "" ]; then echo "Specify CATEGORY=Ll"; exit 1; fi
	curl -s https://www.fileformat.info/info/unicode/category/$(CATEGORY)/list.htm > tmp.lista
	xmq tmp.lista :select //a | grep -o U+.... | sort | awk '{ print $$1","}' | tr -d '\n' | sed 's/U+/0x/g'

.PHONY: run_testj test_fast test_all list-test-categories categories testd testa testv test_asan test_valgrind all all_doc release xmq libxmq debug asan dist_files fuzz afl_prepared build_fuzz build_fuzz_clang test_excluded test_without extract_fuzz_clang_seeds run_fuzz_clang test testdiff testcj test_wine_32 test_wine_64 test_release test_debug test_c_parse_myself test_c_parse_myself_fast test_java_parse_myself test_java_parse_myself_fast test_typescript_parse_myself test_ixml_standard test_ixml_standard_xmq test_ixml_standard_xmqj test_qt3j test_qt3_xmqj test_xslt30j test_xslt30_host test_xslt30_module test_xslt30_xmqj test_ixml_standard_coffeepot test_ixml_standard_markup_blitz test_markup_blitz test_kaffepot test_library test_generate_parser test_xmq_grammar test_xmq_hilit test_interactive_web test_examples run_benchmarks generate_parsers man clean clean-all help linux64 winapi64 arm32 filc gtkdoc build/gtkdoc generate_categories

pom.xml: pom.xmq jproject.settings
	@if [ "$(KEEP_POM_XML)" = "true" ]; then touch $@ ; else xmq pom.xmq :to-xml > pom.xml ; xmllint --format pom.xml > tmpo; mv tmpo pom.xml; echo "Generated pom.xml" ; fi
	@. ./jproject.settings ; if ! grep -q "= $$VERSION" pom.xmq ; then echo "Version $$VERSION not found in pom.xmq"; exit 1; fi
	@. ./jproject.settings ; if ! grep -q "= $$ARTIFACTID" pom.xmq ; then echo "Artifactid $$ARTIFACTID not found in pom.xmq"; exit 1; fi
	@. ./jproject.settings ; if ! grep -q "= $$GROUPID" pom.xmq ; then echo "Groupid $$GROUPID not found in pom.xmq"; exit 1; fi


#i:build The Java command line build/xmqj.
xmqj: build/xmqj build/xmqjd

# The client of the java daemon, see build/xmqj --start-daemon.
build/xmqjd: src/main/c/xmqjd/xmqjd.c
	@mkdir -p build
	@echo "Compiling xmqjd"
	@$(CC) -std=gnu11 -Wall -Wextra -O2 -g -o $@ $<

.PHONY: xmqj xmqjs xmq_node_package test_xmqjs libxmq_lite test_libxmq_lite libxmq_lite_package libxmq_wasm test_libxmq_wasm fuzz_parse_print

# make/java/Makefile knows the java sources and only runs maven when build/xmqj is
# older than them (or pom.xml, scripts/run.sh), so always ask it.
build/xmqj: FORCE
	@(if [ ! -f build/java/spec.mk ] ; then ./make/java/configure; fi; $(MAKE) --no-print-directory -f make/java/Makefile xmqj)

FORCE:

.PHONY: FORCE

# xmq-i, the build and test center (tests/i/): a character UI that runs the make targets.
# The targets in its menus have a line #i:<menu>[/<group>][:<target>] [VAR=default] Explanation.
# right before their rule, this line gives the order of the groups of the Test menu.
#i:groups test main grammars parse-myself variants wasm-and-web
i: build/xmq-i
	@build/xmq-i

build/xmq-i: tests/i/xmq_i.c tests/i/tui.c tests/i/tui.h
	@mkdir -p build
	gcc -O2 -Wall -Wextra -o build/xmq-i tests/i/xmq_i.c tests/i/tui.c

.PHONY: i

javadoc:
	@(if [ ! -f build/java/spec.mk ] ; then ./make/java/configure; fi; make --no-print-directory -f make/java/Makefile javadoc)

javadoc_imp:
	@(if [ ! -f build/java/spec.mk ] ; then ./make/java/configure; fi; make --no-print-directory -f make/java/Makefile javadoc_imp)

xmqjc: pom.xml
	@(make --no-print-directory -f make/java/Makefile xmqjc)

# The xmq command line compiled with emscripten (emcc) to wasm for node: the executable
# build/xmqjs (a node script) loads build/xmqjs.wasm/xmqjs.wasm, the other build artifacts
# are in build/xmqjs.wasm too. It is built from the sources directly, so no wasm32 build
# has to be configured. It runs with NODERAWFS, ie on the real file system.
XMQJS:=build/xmqjs
XMQJS_DIR:=build/xmqjs.wasm
EMCC?=emcc
XMQJS_SOURCES:=src/main/c/xmq.c src/main/c/xmq-cli.c $(filter-out %/testinternals.c,$(wildcard src/main/c/parts/*.c))
XMQJS_OBJS:=$(patsubst src/main/c/%.c,$(XMQJS_DIR)/obj/%.o,$(XMQJS_SOURCES))
XMQJS_CFLAGS:=-O3 -DPLATFORM_POSIX -DVERSION='"$(VERSION)"' -Isrc/main/c
XMQJS_LDFLAGS:=-O3 -sENVIRONMENT=node -sNODERAWFS=1 -sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=4GB -sSTACK_SIZE=8MB

xmqjs: $(XMQJS)

$(XMQJS_DIR)/obj/%.o: src/main/c/%.c
	@command -v $(EMCC) >/dev/null 2>&1 || { echo "$(EMCC) not found, install emscripten (eg apt install emscripten)."; exit 1; }
	@mkdir -p $(dir $@)
	@echo Compiling wasm $*.c
	@$(EMCC) $(XMQJS_CFLAGS) -MMD -c $< -o $@

-include $(XMQJS_OBJS:.o=.d)

$(XMQJS): $(XMQJS_OBJS) src/main/wasm/xmqjs_pre.js src/main/wasm/xmqjs_extern_pre.js
	@echo Linking $@
	@rm -rf $(XMQJS_DIR)/link && mkdir -p $(XMQJS_DIR)/link
	@$(EMCC) $(XMQJS_LDFLAGS) --pre-js src/main/wasm/xmqjs_pre.js --extern-pre-js src/main/wasm/xmqjs_extern_pre.js \
	    -o $(XMQJS_DIR)/link/xmqjs.js $(XMQJS_OBJS) -lm
	@{ echo '#!/usr/bin/env node'; cat $(XMQJS_DIR)/link/xmqjs.js; } > $(XMQJS_DIR)/link/xmqjs
	@chmod +x $(XMQJS_DIR)/link/xmqjs
# Move the finished files in place, so that a running xmqjs never sees a half written pair.
	@mv $(XMQJS_DIR)/link/xmqjs.wasm $(XMQJS_DIR)/xmqjs.wasm
	@mv $(XMQJS_DIR)/link/xmqjs $@
	@rm -rf $(XMQJS_DIR)/link

# The node package with the xmqjs executable and the grammar library:
# build/xmq_node_package/package and build/xmq_node_package/xmqjs-<version>.tgz
xmq_node_package: $(XMQJS)
	@./scripts/build_xmq_node_package.sh $(XMQJS) $(XMQJS_DIR)/xmqjs.wasm build/xmq_node_package $(DIST_VERSION)

# Run the test suite (tests/test.sh) with xmqjs as the xmq binary, see tests/test_xmqjs.sh.
# Only some tests: make test_xmqjs FILTER=json
#i:test/wasm-and-web The test suite with xmqjs, xmq in wasm for node, as xmq (needs emcc).
test_xmqjs: $(XMQJS)
	@./tests/test_xmqjs.sh $(XMQJS) $(XMQJS_DIR)/test_output $(FILTER)

# The C libxmq compiled with emscripten to wasm, for the npm package libxmq (D71):
# build/libxmq_wasm/libxmq.wasm with the glue libxmq.mjs (es module) and libxmq.cjs
# (commonjs). It is built from dist/xmq.c, see scripts/build_libxmq_wasm.sh. The package,
# with the typescript wrapper generated from xmq.h, is build/libxmq_wasm/package, see
# scripts/build_libxmq_wasm_package.sh (it parses xmq.h with the native xmq).
LIBXMQ_WASM:=build/libxmq_wasm

libxmq_wasm:
	@./scripts/build_libxmq_wasm.sh $(LIBXMQ_WASM)
	@./scripts/build_libxmq_wasm_package.sh $(LIBXMQ_WASM)

#i:test/wasm-and-web The wasm libxmq and its wrapper against the C libxmq (needs emcc, node).
test_libxmq_wasm: libxmq_wasm
	@node tests/libxmq_wasm/test_001_build.mjs $(LIBXMQ_WASM)
	@node --expose-gc tests/libxmq_wasm/test_002_wrapper.mjs $(LIBXMQ_WASM)
	@node tests/libxmq_wasm/test_003_compare.mjs $(LIBXMQ_WASM) $(LIBXMQ_WASM)/compare

# libxmq-lite (src/main/libxmq_lite, typescript compiled with tsc): parse, format,
# syntax color and tokenize xmq for editors, and convert it to json. The npm package is
# built in build/libxmq_lite/package, the dev tools (typescript, @types/node) are installed
# with npm into build/libxmq_lite/tools. It needs no configure.
LIBXMQ_LITE:=build/libxmq_lite

libxmq_lite:
	@./scripts/build_libxmq_lite.sh $(LIBXMQ_LITE)

# The npm package of libxmq-lite, build/libxmq_lite/libxmq-lite-<version>.tgz.
libxmq_lite_package: libxmq_lite
	@./scripts/build_libxmq_lite_package.sh $(LIBXMQ_LITE)/package $(LIBXMQ_LITE)

# The tests of libxmq-lite in tests/libxmq_lite, see tests/test_libxmq_lite.sh.
#i:test/wasm-and-web The tests of libxmq-lite (node, and firefox if installed).
test_libxmq_lite: libxmq_lite
	@./tests/test_libxmq_lite.sh $(LIBXMQ_LITE) $(LIBXMQ_LITE)/test_output

# A differential fuzzer of the xmq parsers and pretty printers of C, Java and javascript,
# see tests/fuzz_parse_print/fuzz_parse_print.mjs. CASES=n cases per round (500), ROUNDS=n
# (1, 0 runs until stopped), SEED=n repeats a run. The findings go to build/fuzz_parse_print.
fuzz_parse_print: release xmqj libxmq_lite
	@NODE_PATH=$(CURDIR)/$(LIBXMQ_LITE)/tools/node_modules node tests/fuzz_parse_print/fuzz_parse_print.mjs $(LIBXMQ_LITE)/package build/fuzz_parse_print

# Builds xmqj, and the release xmq that the java command line is compared with.
#i:test/main Java TestInternals and the jar tests.
testj: build/xmqj build/xmqjd release
	@DAEMON="$(DAEMON)" ./tests/with_java_daemon.sh $(MAKE) --no-print-directory run_testj

# The tests of testj, with a java daemon for the xmqj commands unless DAEMON=no.
run_testj:
	@(if [ ! -f build/java/spec.sh ] ; then ./make/java/configure; fi)
	@make --no-print-directory -f make/java/Makefile $(CURDIR)/build/project-deps/updated.timestamp
	@java -cp build/classes/ org.libxmq.imp.TestInternals
	@echo "OK: TestInternals"
# Run jar test and compiled Java programs using libxmq
	@./tests/test_java_daemon.sh build/xmqj build/test_output
	@./tests/testj.sh "" build build/test_output $(FILTER)
# At most 10000 nested elements in xmq, json, xml, yaml and ixml.
	@./tests/test_max_depth_parsers.sh build/xmqj build/test_output
# The xmq parse errors of tests/error_*.test, the same messages as xmq.
	@for i in tests/error_???_*.test; do ./tests/test_error.sh build/xmqj build/test_output $$i || exit 1; done
# Run xmqj cli binary comparing to xmq cli binary results.
#	@./tests/testj.sh build/xmqj build build/test_output $(FILTER)

#i:test/main The Java tests with build/xmqjc, built with javac directly.
testjc: xmqjc
	@java -cp build/classes/ org.libxmq.imp.TestInternals
	@echo "OK: TestInternals"
	@./tests/testj.sh build/xmqjc build build/test_output $(FILTER)

generate_categories:
	[ -e DerivedGeneralCategory.txt ] || curl -fLO https://www.unicode.org/Public/UCD/latest/ucd/extracted/DerivedGeneralCategory.txt
	[ -e Blocks.txt ] || curl -fLO https://www.unicode.org/Public/UCD/latest/ucd/Blocks.txt
	@java scripts/GenUnicodeCategories.java DerivedGeneralCategory.txt src/main/c/parts/text.c
	@java scripts/GenUnicodeCategories.java --blocks Blocks.txt src/main/c/parts/xml_xpath31_regex.c
	@java scripts/GenUnicodeCategories.java --java src/main/c/parts/text.c src/main/c/parts/xml_xpath31_regex.c src/main/java/org/libxmq/imp/xml/xpath31/XPath31Unicode.java

.PHONY: web
web: build/web/index.html

WEBXMQ:=build/default/release/xmq

.PHONY: build/web/index.html
build/web/index.html:
	@./scripts/build_web.sh

push_edge:
	git tag -f edge
	git push -f --tags

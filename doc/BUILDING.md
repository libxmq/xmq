# Building and testing libxmq

Detailed build and test guide; `AGENTS.md` holds the short form.

## Commands

| Command | What it covers | Time |
|---|---|---|
| `make -j8` | C library, `xmq`, `testinternals` | ~1 min |
| `make test` | C tests (format, backforth, ixml, yaml, json, cmd, error...), the libxml2 and libxslt suites (`tests/libxml2_suite`, `tests/libxslt_suite`, built with ASan), the fuzz regressions (`tests/test_fuzz_regressions.sh`), the static errors and the results of the XSLT 3.0 engine (`tests/test_xslt30_static.sh`), then `test_xmq_grammar`. The categories run at the same time, `JOBS=N` of them (default all cores), with the output in `build/test_HOST_BINARY/CATEGORY.log`; the errors are listed at the end. `JOBS=1` runs one test at a time and stops at a failure | ~1.5 min |
| `make test_fast` | a quick sanity test for small changes: the categories marked fast in `tests/categories.txt`, without the fuzz regressions, the nesting limits, the examples and the comparisons with xmqj and markup-blitz | ~10 s |
| `make test CATEGORY="yaml json qt3"` | only the tests of these categories, `make list-test-categories` lists them (`tests/categories.txt`). Most are a `tests/test_category_NAME.sh` run by `tests/test.sh`, others are test targets like `test_qt3`, which a plain `make test` does not run. `FILTER=regexp` then also selects cases inside the scripts, eg `CATEGORY=xsd_regex FILTER=Lu` | seconds to minutes |
| `make test BINARY=asan` | the tests with the `release` (default), `debug`, `asan`, `valgrind` (the debug binaries) or `fil` (Fil-C, see below) binaries, also with `CATEGORY`. The output is in `build/test_HOST_BINARY/CATEGORY` | |
| `make test CATEGORY=xsd_regex FILTER=will_never_match` | runs nothing, but the line `#tests=123 #skipped=20 #ok=102 #failed=1` at the end of a run then tells how many tests there are | seconds |
| `make test_all` | all the categories with every binary that is built (`release`, `debug`, `asan`, `valgrind`, `fil`), those not built and those that need something that is not installed are skipped. Continues after a failure | hours |
| `make test RUN=name` | the same (also `testd` and `testa`, and with `FILTER`) in `build/name` with a copy of `tests/` and the built binaries, so you can edit and build meanwhile. The report is `build/name/run.log`. `library/`, `src/` and the other directories are links to the source tree, and the tests that compile the library are skipped: the dist example, the libxml2 and libxslt suites and the fuzz regressions | ~2 min |
| `make testj` | Java `TestInternals`, the jar tests and the own cases of the XSLT 3.0 engine (`tests/test_xslt30_staticj.sh`), with a java daemon that is stopped afterwards. `DAEMON=no` starts java for each command, as the github builds do | ~2 min |
| `make xmqj` | `build/xmqj` (Java CLI and generators) | ~1 min |
| `make test_generate_parser` | generates a C and a Java parser for every test grammar and compares them with the ixml engine | >2 min, run in the background |
| `make test_xmq_grammar` | every xmq example of the suite through `library/core/xmq.ixml`: the ixml engine vs the generated C parser (skipped without `build/xmqj`), plus the `xmq.xslq` round trip. Part of `make test` | ~15 s |
| `tests/test_library.sh build/x86_64-pc-linux-gnu/release/xmq` | `library/*/test-*` | fast |
| `make testcj` | C `xmq` vs Java `xmqj` byte for byte (stdout, stderr, exit code): `to-xml` on every xml file, `transform` on the libxslt suite, `validate` on the libxml2 schema suite, and the ixml engines on the grammars of the tests and the library (`tests/test_ixml_glr.sh`) | ~1 min with many cores. `JOBS=n` or `make -jn`, default all cores |
| `make test_qt3` | the W3C QT3 test sets of `tests/qt3/test_sets.txt` with the XPath 3.1 evaluator of `select3`, the cases that do not pass yet are in `tests/qt3/known_failures.txt` (needs `3rdparty/fetch_and_build.sh qt3tests`, optional dev test) | seconds |
| `make test_qt3j` | the same test sets with the XPath 3.1 evaluator of `xmqj`, compared with `xmq` case by case: the syntax tree or static error of every expression, and the result (`tests/test_qt3j.sh`, optional dev test) | ~20 s |
| `make test_qt3_xmqj` | the same test sets with only `xmqj` (`tests/test_qt3_xmqj.sh`, optional dev test) | seconds |
| `make test_saxon` | `select3` against Saxon-HE set to XPath 3.1, item by item (types, values, node paths, error codes): the expressions of `tests/select3_*.test` and `tests/saxon/expressions.txt` on the xml files of the repository, the known differences are in `tests/saxon/known_differences.txt` (needs Saxon-HE 13.1 in `~/.m2` and a JDK, optional dev test) | ~15 s |
| `make test_xslt30` | the W3C XSLT 3.0 test suite: the sets of `tests/xslt30/test_sets.txt` must pass except for `tests/xslt30/known_failures.txt`, the other sets are only counted (needs `3rdparty/fetch_and_build.sh xslt30tests`, optional dev test) | ~20 s on many cores |
| `make test_xslt30j` | the same suite with `xmqj`, whose XSLT 3.0 engine is being ported, compared with `xmq` case by case: SAME, NOT_YET or DIFF (`tests/test_xslt30j.sh`, optional dev test) | ~20 s on many cores |
| `make test_xslt30_host` | the interface of the XPath 3.1 evaluator that XSLT 3.0 uses: every expression, pattern and type of the stylesheets of the suite in `xmqj` and `xmq` (`tests/test_xslt30_host.sh`, optional dev test) | ~30 s on many cores |
| `make test_xslt30_module` | the compiler of XSLT 3.0 stylesheets in `xmqj` and `xmq`: first the modules, packages, whitespace, `use-when` and the static context, then the compiled form or the static error, for all stylesheets of the suite and own cases (`tests/test_xslt30_module.sh`) | ~20 s on many cores |
| `make test_xslt30_xmqj` | the same suite and checks with only `xmqj`, it fails until the engine is ported | seconds |
| `make test_saxon_xslt` | the same suite and checks with Saxon-HE, which tests the harness, the known failures are in `tests/xslt30/saxon_known_failures.txt` (needs the suite, Saxon-HE 13.1 in `~/.m2` and a JDK, optional dev test) | ~30 s |
| `make testdiff` | the differential harnesses in `tests/xml_diff`: every native part against the real libxml2/libxslt (needs `3rdparty/fetch_and_build.sh libxml2` and `libxslt`, optional dev test) | >10 min, background |
| `make build_fuzz_clang`, `make run_fuzz_clang` | libFuzzer + ASan/UBSan harness `tests/fuzz/fuzz_xmq.c` over all parsers and printers | until stopped |
| `make build_fuzz`, `make run_fuzz_xmq` / `run_fuzz_yaml` | AFL++ (fetched into `AFLplusplus/`) | until stopped |

## Build layout and amalgamation

- Binaries land in `build/x86_64-pc-linux-gnu/release/` (`build/default`
  is a symlink to it). `make` builds the release; `make xmqj` builds
  `build/xmqj`.
- `mvn clean` deletes the whole shared `build/` directory, including the C
  build. After it, run `./configure` and `make` to restore them.
- `src/main/c/xmq.c` is an amalgamation: it `#include`s `parts/*.c` at the
  bottom. Shared prototypes go in `parts/xmq_internals.h`. A static helper
  must be defined, or forward declared, before its first use in the
  combined file. Watch out for search and replace on prototype blocks: an
  anchor like `static bool foo(` matches the forward declaration first.
- `dist/xmq.c` is one translation unit of all the parts
  (`scripts/build_xmq_from_parts.sh`), and it is also compiled as C++. So
  static names must be unique across all parts, macros must be `#undef`ed at
  the end of a part, `malloc` results need casts, and a `goto` must not jump
  over an initialized declaration. A new part must be registered in
  `scripts/build_xmq_from_parts.sh`, in the include list of
  `src/main/c/xmq.c`, and, if it has a harness, in `tests/xml_diff/run.sh`.
  Headers inside the parts include `"xmq.h"`, never `<xmq.h>` (the dist
  build has no include path).
- `make release` does not regenerate `dist/xmq.c`. Use `make dist`, or
  `make -C build/x86_64-pc-linux-gnu release $PWD/dist/xmq.c`. Commit the
  regenerated `dist/xmq.c` together with the part changes.
- Generated files are committed: `src/main/c/xmq-cli-parser.h`,
  `src/main/java/org/libxmq/imp/XMQCliParser.java` and the part
  `src/main/c/parts/xml_xpath31_parser.c` (the XPath 3.1 parser, made by
  `scripts/generate_xpath31_parser.sh`). Regenerate them with
  `make generate_parsers` after changing `src/main/internal_library/xmqcli.ixml`,
  `library/lang/xpath31.ixml` or the generators, and run `make dist` after the
  part changed. `test_generate_parser.sh` fails if they are stale.
- `src/main/c/xmq-cli.c` is the command line. It parses argv with the
  generated parser and walks the tree with the public `xmq.h` API
  (`xmqSelectRel`, `xmqGetName`, `xmqGetStringRel`...). The CLI uses only
  the public `xmq.h` API (eg `xmqCompileXsd`, `xmqValidate`); library
  internals reach the dom through `xmq_get_dom` in
  `parts/xmq_internals.h`; there are no implementation accessors in xmq.h.

## Cross compilation

`./configure --host=<triplet>` adds a build for that host in
`build/<canonical triplet>/` next to the existing ones, and points
`build/default` to it. From then on:

- `make` (and `make xmq`, `make libxmq`) builds every configured host. Pick
  one with a host word: `make release linux64`, `make release arm32` or
  `make release winapi64` or `make release filc` (there is none for aarch64).
- `make test` runs the tests for every configured host except the windows
  builds. The arm binaries run on an x86_64 machine through qemu (below).
  The libxml2, libxslt and fuzz regression suites are native ASan builds
  of the sources, so they do not exercise the cross built binaries.
- `make install` installs `build/default`, ie the host configured last, eg
  into a staging directory with `make install DESTDIR=/tmp/pi`. Run
  `./configure` again without `--host` to point it back to the native build.

`make i` has a Configure menu that finds the compilers below (and filc), shows which
hosts are configured, configures new ones, and switches a host off (its `spec.mk` is
renamed to `spec.mk.off`, so make skips it) and on again. It keeps `build/default` at
the native build.

### Fil-C

A build with filc (`/opt/fil/bin/filcc`, see https://fil-c.org/) gets its own build dir,
`build/x86_64-filc-linux-gnu/`, next to the gcc build of the same machine:

```sh
CC=/opt/fil/bin/filcc ./configure
make release filc
make test BINARY=fil
```

The cross compilers and qemu on Debian or Ubuntu (x86_64):

```sh
sudo apt install pkg-config gcc-aarch64-linux-gnu gcc-arm-linux-gnueabihf qemu-user qemu-user-binfmt
```

### Raspberry Pi OS 64 bit (aarch64)

Pi 3, 4, 5, Zero 2 W and later, with the 64 bit OS.

```sh
./configure --host=aarch64-linux-gnu
make release
```

The binaries are in `build/aarch64-unknown-linux-gnu/release/`. Test them on
this machine with qemu, which needs to find the C library of the target:

```sh
export QEMU_LD_PREFIX=/usr/aarch64-linux-gnu
build/aarch64-unknown-linux-gnu/release/xmq --version
make test
```

### Raspberry Pi OS 32 bit (armhf)

Pi 2 and later with the 32 bit OS. Debian's `arm-linux-gnueabihf-gcc` makes
ARMv7 code, which does not run on a Pi 1 or Pi Zero (ARMv6).

```sh
./configure --host=arm-linux-gnueabihf
make release arm32
```

Use the triplet `arm-linux-gnueabihf`, the prefix of the compiler. With
`--host=armv7l-unknown-linux-gnueabihf` configure finds no
`armv7l-unknown-linux-gnueabihf-gcc`, silently falls back to the native
`gcc`, and builds x86_64 binaries. The binaries are in
`build/arm-unknown-linux-gnueabihf/release/`:

```sh
export QEMU_LD_PREFIX=/usr/arm-linux-gnueabihf
build/arm-unknown-linux-gnueabihf/release/xmq --version
make test arm32
```

`QEMU_LD_PREFIX` names the C library of one target. With both arm hosts
configured, `make test arm32` tests only the 32 bit build, while a plain
`make test` also runs the other arm build and fails there.

### On the Pi

Copy `xmq` (and `libxmq.so`, `libxmq.a`, `src/main/c/xmq.h` for the C api)
to the Pi. `xmq` links only with the C library and `-lm`, so it
needs nothing else installed. Building natively on the Pi works too: a plain
`./configure && make && sudo make install`.

A binary needs the glibc version of the machine that built it, or a newer
one. Built on Debian 13 (glibc 2.41) it needs glibc 2.38 (`fmod` got a new
symbol version there), so it runs on Raspberry Pi OS trixie but not on
bookworm (glibc 2.36). For bookworm, cross compile on Debian 12, eg in a
`debian:bookworm` container (there the binaries need glibc 2.34), or build
on the Pi. Check with
`aarch64-linux-gnu-objdump -T xmq | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1`.

## The java daemon

Starting java takes a quarter of a second for each `xmqj` command. A daemon is a java that keeps running:

```sh
export XMQ_JAVA_DAEMON=$(build/xmqj --start-daemon)     # or --max-idle=30s, 5m, 1h
build/xmqj doc.xmq :to-xml                              # is executed by the daemon
build/xmqj --stop-daemon
```

- It exits by itself when it has not been used for 60 seconds, or `--max-idle`.
- `--start-daemon` prints the address of the daemon in `XMQ_JAVA_DAEMON` if that works, and starts no other.
- When the daemon is gone, or runs in another directory, `xmqj` starts java as usual.
- It keeps running the `xmqj` it was started from: stop it after a rebuild.
- `build/xmqjd` (`src/main/c/xmqjd/xmqjd.c`) is the client, it uses a unix socket. It is not built for windows.
- `tests/with_java_daemon.sh COMMAND` runs a command with a daemon of its own.

## What to run after what

- After small changes: `make test_fast`. It does not test Java. Do not run it at the
  same time as a `make test` in the same tree, they share the output directories.
- After C engine changes (yaep, xmq.c): `make test` and
  `make test_generate_parser`.
- After Java analyzer or generator changes: `make testj`,
  `make test_generate_parser`, and `make generate_parsers`, and check that
  the regenerated `xmq-cli-parser.h` / `XMQCliParser.java` /
  `xml_xpath31_parser.c` are unchanged or
  intentionally updated.

## Locale, timeouts, resources

- If the locale is Swedish then make prints `Fel` for a failure. Grep test
  output for `^ERR`, `^FAIL` and `rc=`, not for English words.
- Use `timeout` for long commands, and run anything that may take more than
  2 minutes in the background. A badly behaved grammar can make a generated
  parser eat tens of GB of memory (runtime prediction has no memory limit,
  see doc/TODO.md). Give test scripts a TIMEOUT.

## Test format

- `tests/*.test` files have sections like `START`/`INPUT`, `IXML`, `ARGS`,
  `CMDS`, `ERROR` and `END`. The prefix selects the runner script, eg
  `ixml_parse_*`, `ixml_not_*`, `format_*`, `backforth_*` or
  `xmqixml_*` (`test_xmqixml_format.sh`).
- `error_*.test` inputs are invalid xmq on purpose, even when a plain
  `xmq file :to-xml` happens to accept them.

## Conventions for comparison test scripts

- A test that compares two implementations should classify every case
  (SAME/DIFF/REJECT...) and write a results file. Fail only on what is not
  SAME. Document skipped categories, and why, in the script header.
- Updating expected outputs: first convince yourself that the new output is
  right. Check against the reference implementation, or reason it out from
  the spec. Then regenerate the expected section from the actual output, and
  say so in the report.
- Fuzz-derived test inputs (seeds, findings) must stay out of repo-wide
  `find`s in test scripts, or they show up as new cases.

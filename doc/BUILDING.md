# Building and testing libxmq

Detailed build and test guide; `AGENTS.md` holds the short form.

## Commands

| Command | What it covers | Time |
|---|---|---|
| `make -j8` | C library, `xmq`, `testinternals` | ~1 min |
| `make test` | C tests (format, backforth, ixml, yaml, json, cmd, error...), the libxml2 and libxslt suites (`tests/libxml2_suite`, `tests/libxslt_suite`, built with ASan), the fuzz regressions (`tests/test_fuzz_regressions.sh`), then `test_xmq_grammar` | a few min |
| `make testj` | Java `TestInternals` plus the jar tests | a few min |
| `make xmqj` | `build/xmqj` (Java CLI and generators) | ~1 min |
| `make test_generate_parser` | generates a C and a Java parser for every test grammar and compares them with the ixml engine | >2 min, run in the background |
| `make test_xmq_grammar` | every xmq example of the suite through `library/core/xmq.ixml`: the ixml engine vs the generated C parser (skipped without `build/xmqj`), plus the `xmq.xslq` round trip. Part of `make test` | ~15 s |
| `tests/test_library.sh build/x86_64-pc-linux-gnu/release/xmq` | `library/*/test-*` | fast |
| `make testcj` | C `xmq` vs Java `xmqj` byte for byte (stdout, stderr, exit code): `to-xml` on every xml file, `transform` on the libxslt suite, `validate` on the libxml2 schema suite | ~10 min, run in the background |
| `make test_qt3` | the W3C QT3 test sets of `tests/qt3/test_sets.txt` with the XPath 3.1 evaluator of `select3`, the cases that do not pass yet are in `tests/qt3/known_failures.txt` (needs `3rdparty/fetch_and_build.sh qt3tests`, optional dev test) | seconds |
| `make test_saxon` | `select3` against Saxon-HE set to XPath 3.1, item by item (types, values, node paths, error codes): the expressions of `tests/select3_*.test` and `tests/saxon/expressions.txt` on the xml files of the repository, the known differences are in `tests/saxon/known_differences.txt` (needs Saxon-HE 13.1 in `~/.m2` and a JDK, optional dev test) | ~15 s |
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
  `make generate_parsers` after changing `library/xmq-utils/xmqcli.ixml`,
  `library/lang/xpath31.ixml` or the generators, and run `make dist` after the
  part changed. `test_generate_parser.sh` fails if they are stale.
- `src/main/c/xmq-cli.c` is the command line. It parses argv with the
  generated parser and walks the tree with the public `xmq.h` API
  (`xmqForeachRel`, `xmqGetName`, `xmqGetStringRel`...). The CLI uses only
  the public `xmq.h` API (eg `xmqCompileXsd`, `xmqValidate`); library
  internals reach the dom through `xmq_get_dom` in
  `parts/xmq_internals.h`; there are no implementation accessors in xmq.h.

## What to run after what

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

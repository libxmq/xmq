# AGENTS.md

libxmq: a C library and `xmq` CLI that read/write xmq, xml, html,
json, yaml and clines, run ixml grammars and xslt/xslq transforms.
Contains a native libxml2/libxslt port (no libxml2 dependency), a
C ixml (Earley) engine, and a Java port (`src/main/java/org/libxmq`)
with the `xmqj` CLI and parser generators. `doc/TODO.md` known bugs
or not yet implemented features.

## Build and test (details in doc/BUILDING.md)

- `make` builds `xmq`, `xmqj`, `testinternals`; binaries land in
  `build/x86_64-pc-linux-gnu/release/` (`build/default` is a symlink).
- **`make test_fast` (~10 s): the check for small changes**, use it while you work
  and do not wait for longer runs when the change is minor. It runs the categories
  marked fast in `tests/categories.txt`, without the fuzz regressions, the nesting
  limits, the examples and the comparisons with xmqj and markup-blitz. It does not
  test Java. `CATEGORY="yaml json"` and `FILTER=regexp` work as for `make test`.
- `make test` (~1.5 min): C tests + libxml2/libxslt suites + fuzz regressions, for
  larger changes and changes of the C engine.
- Both run the categories at the same time. The errors are listed at the end with
  their logs, `build/test_HOST_BINARY/CATEGORY.log`, and the last line is `OK=123
  ERROR=3`. Do not start two of them at once in the same tree: they share the output
  directories. Use `RUN=name` for that.
- **Agents: for a longer run prefer `make test RUN=name`** (also `testd`, `testa`, and with
  `FILTER=pattern`). It builds, copies `tests/` and the binaries to `build/name`
  and runs there, so the owner and other agents can edit and build meanwhile.
  - Use a new descriptive name for each run, eg `RUN=yaep_goto_1`; an existing
    name is refused. Remove your own `build/name` when you are done with it.
  - Read the result at the end of `build/name/run.log`: `Result:  PASSED, 789 OK,
    0 ERROR, ...`. The exit code is not 0 when a test fails.
  - Wait for the `Run:` line before you build or edit tests again; until then it
    is still building and copying.
  - `library/`, `src/`, `scripts/`, `examples/`, `doc/` and `web/` are links to
    the source tree: do not edit them during the run if the tests use them.
  - It skips the tests that compile the library: the dist example, the libxml2
    and libxslt suites and the fuzz regressions. Run a plain `make test` once,
    when nobody else builds, before you report a change of the C sources as done.
- `make testj`: Java suite, with a java daemon of its own (`DAEMON=no` without). For many
  `xmqj` commands: `tests/with_java_daemon.sh COMMAND`, see doc/BUILDING.md.
- After C engine changes: `make test` + `make test_generate_parser`.
  After Java analyzer/generator changes: also `make testj` +
  `make generate_parsers`, and check that the committed parser files are
  unchanged or intentionally updated.
- If the locale is Swedish then make prints `Fel` on failure; grep test
  output for `^ ERROR`, `^ERR`, `^FAIL`, `rc=`, not for English words.
- Run tests that take more than 2 minutes in the background with a timeout.

## Hard rules

- **Do not edit `dist/xmq.c` directly** — it is the amalgamation of
  `src/main/c/parts/*.c` (see `scripts/build_xmq_from_parts.sh`). Edit the
  source files under `src/` instead; regenerate with `make dist` or `make test`,
  and commit `dist/xmq.c` together with the part changes. The dist file is
  also compiled as C++: keep static names unique, `#undef` macros, and
  include `"xmq.h"` (not `<xmq.h>`) inside parts.
- **Do not commit** unless asked; leave work uncommitted and list changed
  files. When asked: `git add` only the files of that change (never `git add -A`),
  run `make test` (`make test_fast` for a small change), one-sentence English message ending with a period, no
  body.
- **Keep `WORK_IN_PROGRESS.md` and `doc/TODO.md` current** with factual status.
- **Move completed tasks from TODO and WORK_IN_PROGRESS into `doc/HISTORY.md` and
    simplify the description, explain when (the date) and why something was done
    and what was done. Four sentences at most per documented done task, separate
    with a line of dashes.
- **Whan an important design decision has been made document this in doc/DECISIONS.md
  Only important ones: a choice of format, api, semantics or architecture that later work must
  follow. Small choices, eg how a web page is built, the token names of a new highlighting grammar
  or a css detail, do not belong there; at most a line in doc/HISTORY.md.
- **When an important change has been made, eg a performance problem or a change of
  behaviour in forked code, document this in doc/DECISIONS.md too
- **Follow the ixml specification** when behaviour is in doubt.
- **Don't break fidelity:** the xml stack must match libxml2 2.16/libxslt
  exactly (output, error messages, line/column); Java and C must agree
  (`testcj`). Fix messages rather than expected outputs.
- **Fuzzer API contract:** parsers take `start`/`stop` and must never read
  at or beyond `stop` (only NULL `stop` means NUL-terminated). All fixes get a
  regression line in `tests/fuzz/regressions.txt`.

## Layout

- `src/main/c/xmq.c`: main amalgamation entry; `src/main/c/parts/`: engine
  (yaep, see doc/YAEP.md), parsers, native xml stack (`xml_*`), xslq.
  `src/main/c/xmq-cli.c`: CLI, uses only the public `xmq.h` API
  (no implementation accessors in xmq.h). `src/main/c/xmq-cli-parser.h`,
  `imp/XMQCliParser.java` and `parts/xml_xpath31_parser.c` (from
  `library/lang/xpath31.ixml`) are committed generated files; regenerate with
  `make generate_parsers`.
  `src/main/java/org/libxmq/`: Java port; `imp/ixml/` LL(*) analyzer + parser generators,
  `imp/ixml/glr/` the ixml engine of `xmqj` (LALR+GLR, start with `IxmlParser.java`),
  `imp/xml/xpath31/` XPath 3.1, one class per C part (`make test_qt3j` compares it with C).
- `library/<category>/`: grammars (`*.ixml`, `*.xslq`, `test-*/`).
  `library/core/xmq.ixml` + `xmq.xslq` define xmq itself.
- `tests/`: `*.test` files (sections `START`/`INPUT`, `IXML`, `ARGS`, `CMDS`,
  `ERROR`, `END`), `tests/fuzz/regressions.txt`,
  `tests/libxml2_suite/known_failures.txt` (remove a line when it passes).

## Gotchas

- A new part must be registered in `scripts/build_xmq_from_parts.sh`, the
  include list in `src/main/c/xmq.c`, and `tests/xml_diff/run.sh` if it has a
  harness.
- `make release` does not regenerate `dist/xmq.c` (use `make dist`).
- Long tests: use `timeout`; the Swedish locale prints `Fel` on failure.
- Fuzz-derived test inputs must stay out of repo-wide `find`s in test scripts.
- Style: 4 spaces, Allman braces; C/Java files start with
  `/* libxmq - Copyright (C) <years> Author (spdx: MIT)
      Full MIT license. */`;
  library grammars carry a `v<version> ... spdx: MIT` header
  where library versions are v1a v1b v2a etc.
- Upstream (libxml2/libxslt) code keeps its license headers, and the copied
  suites keep their Copyright/README. Never reference WORK_IN_PROGRESS.md in other files.
  Never commit WORK_IN_PROGRESS.md.

## The xmq language

- **Check against the real xmq parser** before changing a grammar or test
  because they disagree: run `xmq file :to-xml`.
- **Quote and comment trimming depends only on the content,** not the
  column. The rules are `xmq_trim_quote` in `src/main/c/xmq.c` (rules r6-r10
  in `doc/xmq.tex`); `library/core/xmq.xslq` reimplements them in xslt 1.0.
  Fuzz any change against `xmq` itself.
- **Known printer bug:** the xmq printer loses the relative indentation of a
  multi-line text whose later lines are indented more than its first line;
  "print as xmq and parse again" is not an exact identity (see doc/TODO.md).
  Compare documents with `to-xml`, or in one command.
- **Reading xml applies whitespace trimming by default.** Use
  `--trim=none` when you check text exactly.

## xslt and xslq

- `xmq file.xslt` converts xslt to xslq. It is handy to write xslt in xml
  first, but commit the `.xslq` as the source.
- **libxslt (xslt 1.0) cannot** create entity references, a doctype, empty
  text nodes, unused namespace declarations, undeclared prefixes, or comments
  containing `--`.
- For those, output marker elements in `https://libxmq.org/ns`;
  `transform` replaces them afterwards (`xmq_replace_transform_markers` in
  xmq.c). Extend that function rather than adding special cases elsewhere.

## The analyzer and generators (Java)

- **Analyze first:** `build/xmqj :analyze grammar.ixml` reports LL(*)
  problems. "dynamic" decisions use runtime ALL(*) prediction in the generated
  C and Java. This is only for the generated parsers, `xmqj` parses any grammar.
- **Lookahead:** a grammar that needs very long lookahead is a grammar
  problem. Prefer greedy tokens written with `!` (eg
  `name = [L], namechar*, ![namechar chars].`) over relying on prediction
  power.
- **Generated function names:** `prefix_eat_<rule>` in C and `eat_<rule>` in
  Java. Characters outside `[A-Za-z0-9_]` become `_`, `|1` becomes `1`,
  and collisions get `_2`, `_3`.

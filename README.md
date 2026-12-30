# XMQ | A tool and language to work with xml/html/json/yaml and parse any other format using ixml.

Homepage [https://libxmq.org](https://libxmq.org)

API [https://libxmq.org/api/](https://libxmq.org/api/)

Grammar [https://libxmq.org/xmq.pdf](https://libxmq.org/xmq.pdf)

Binaries latest release [https://github.com/libxmq/xmq/releases/latest](https://github.com/libxmq/xmq/releases/latest)

Binaries edge build [https://github.com/libxmq/xmq/releases/tag/edge](https://github.com/libxmq/xmq/releases/tag/edge)

You can also install with `brew install xmq`

![EXAMPLE](web/resources/xmq_example.jpg)

| System       | Status        |
| ------------ |:-------------:|
| Ubuntu | [![Build Ubuntu Status](https://github.com/libxmq/xmq/workflows/Build%20Ubuntu/badge.svg)](https://github.com/libxmq/xmq/actions)|
| MacOSX | [![Build MacOSX Status](https://github.com/libxmq/xmq/workflows/Build%20MacOSX/badge.svg)](https://github.com/libxmq/xmq/actions)|
| Windows | [![Build Windows Status](https://github.com/libxmq/xmq/workflows/Build%20Windows/badge.svg)](https://github.com/libxmq/xmq/actions)|

## XMQ another way to work with XML/HTML/JSON/YAML

The xmq format can exactly represent the content of an xml/html/json
file and can therefore be converted back to xml/html/json/yaml after
any editing has been done.

For html you can use the suffix htmq to indicate that you have written
html using the xmq format.

Xmq can of course also be used as a configuration language directly
for your application! You can just copy&paste dist/xmq.h and
dist/xmq.c into your source code directory to have xmq support.

In xmq you can omit the root node (if you supply an implicit root) this
can make your xmq config files for your application even simpler to read.

```
speed = 50km/h
count = 123
url   = https://foo/bar?x=123
msg   = 'Welcome to the app!'
```

# The xmq cli command

The xmq tool has several useful commands, for example:

```shell
# Render pom.xml as xmq in color on terminal.
xmq pom.xml
cat rss.xml | xmq
xmq rest.json
xmq work.xmq

# Parse any input with a suitable ixml grammar. Output xmq/xml/json etc.
xmq csv.ixml input.txt

# Parse any input with a downloadable ixml grammar from https://libxmq.org
# and apply a downloadable xsl transform
xmq :ixml:data/csv myfile.csv :xsl:data/table-to-web :to-html :br

# Use the built in pager (pa) to scroll up and down.
xmq pom.xml :pa
cat rss.xml | xmq :pa
curl -s 'https://dummyjson.com/todos?limit=10' | xmq :pa

# View the yaml file, but add some heuristics to add missing element names.
xmq setup.yaml :heu :pa

# Convert to yaml. The output starts with the comment "# we should stop using yaml",
# leave it out with --we-should-stop-using-yaml.
xmq config.json :to-yaml
xmq --we-should-stop-using-yaml config.json :to-yaml
# Likewise for json. You can compare with or without heu.
xmq config.json :heu :pa

# Browse (br) the content as a web page
xmq pom.xml :br
xmq rest.json :br

# View a large index.html but delete script and style tags.
xmq index.html :delete //script :delete //style :pa

# The same but render to browse_tmp_dn.html and browse it.
xmq index.html :delete //script :delete //style :br

# List all hyperlinks in a web page.
xmq index.html :select //a

# Compose a new web page with all the images from the source html.
# And immediately view it using your default browser.
xmq page.html :select //img :add-root body :add-root html :to-html :br

# List all href attributes in a web page.
xmq page.html :select //a/@href

# Replace entities with strings, you can also use replace-entity --with-text-file NAME abc.txt
# which inserts the content of the file safely quoted, or as DOM replace-entity --with-file NAME abc.xml
# where the file has be parseable. Force the generated html to have a light background.
xmq template.htmq :replace-entity DATE 2024-01-11 :replace-entity NAME 'Hercules' :render-html --bg=light > page.html

# Force ansi color and assume dark background when sending to pipe.
xmq data.xml :render-terminal --bg=dark | tee copy

# Force no color when printing on terminal
xmq data.xml :render-terminal --bg=mono
or
XMQ_BG=mono xmq data.xml

# Apply an xslq transform to some json to generate a html page.
xmq todos.json :transform todos.xslq :to-html > list.html

# Apply an xslq transform to generate plain text, ie keep only the text nodes.
xmq todos.json :transform todosframed.xslq :to-text > list.txt

# A stylesheet of version 2.0 or later runs with XSLT 3.0, see doc/README_XSLT3.md for a tutorial
# (and doc/README_XPATH3.md for XPath 3.1 with :select3).
xmq books.xmq :transform titles.xslq heading='My books' :to-xml

# Keep parsed documents by name with --as=NAME and refer to them with xmq:NAME: as the
# stylesheet, as a package, in xsl:include/xsl:import and in doc()/document().
# Here main.xslq has xsl:include(href=xmq:common) and reads doc('xmq:cities').
xmq :parse common.xslq --as=common :parse cities.xml --as=cities :parse people.xml :transform main.xslq :to-xml

# XSLT 3.0 packages (xml, xmq or json) and the stylesheet itself can be named documents too.
xmq :parse greet.xml --as=greet :parse format.json --as=format :parse main.xslq --as=main \
    :parse people.csv --ixml=ixml:data/csv :transform --package=xmq:greet --package=xmq:format xmq:main :to-xml

# :use NAME makes a named document the current one again, the commands after it change it.
xmq :parse cities.xml --as=cities :parse people.xml :use cities :delete '//city[2]' :to-xmq

# Convert xml to json.
xmq pom.xml :to-json | jq .

# Convert to xml.
xmq rest.json :to-xml

# Print xmq compact form on a single line.
xmq pom.xml :to-xmq --compact

# Print DOM as clines (eg. /html/body="Hello")
xmq pom.xml :to-clines

# Render content for tex typesetting.
xmq input.xmq :render-tex > input_as_tex.tex ; xelatex input_as_tex.tex

# Compose a new DOM from xmq snippets and write the xml
xmq -z :add weight=2.5ton :add speed=123km/h :add-root car :to-xml
```

## Use IXML to convert any input into XML/JSON/XMQ

Write an ixml grammar for dates and store this into dates.ixml
```
date   = day, -' ', month, -' ', year.
day    = digit | digit, digit.
-digit = '0' | '1' | '2' | '3' | '4' | '5' | '6' | '7' | '8' | '9'.
month  = 'January' | 'February' | 'March' | 'April' | 'May' | 'June' |
         'July' | 'August' | 'September' | 'October' | 'November' | 'December'.
year   = digit, digit, digit, digit.
```

Then you run `xmq dates.ixml -i '22 November 2024'`
and you will get the output:
```
date {
    day   = 22
    month = November
    year  = 2024
}
```

or if you prefer JSON: xmq dates.ixml -i '22 November 2024' :to-json | jq .`
```
{
  "_": "date",
  "day": 22,
  "month": "November",
  "year": 2024
}
```

or if you prefer XML: xmq dates.ixml -i '22 November 2024' :to-xml` (manually pretty printed)
```
<date>
    <day>22</day>
    <month>November</month>
    <year>2024</year>
</date>
```

Check out [https://invisiblexml.org/](https://invisiblexml.org/) for more information.

The grammar can also be given in xml form, ie the grammar parsed with the ixml grammar.
Use `--ixml=` with a grammar file ending in .xml, .xmq or .json:
```
xmq :ixml:core/ixml dates.ixml :to-xml > dates.xml
xmq --ixml=dates.xml -i '22 November 2024'
```
gives the same date as above. The xml form looks like this:
```
<ixml>
  <rule name="date">
    <alt>
      <nonterminal name="day"/>
      <literal tmark="-" string=" "/>
      ...
```

Here is an ixml grammar to convert a file with lines of tab separated values:

```
lines = line+.
line  = col++-#9, nl.
col   = ~[ #9; #a; #d ]+.
-nl   = -#d?, -#a.
```

Given the tabbed input file:
```
2024-01-01<TAB>red<TAB>8<NL>
```

Generates xmq such as:
```
lines {
    line {
        col = 2024-01-01
        col = red
        col = 8
    }
}
```

That can be converted to xml or json. But if you know the column names, you can create
a more tailored grammar:
```
cars  = car+.
car   = date, -#9, color, -#9, count, nl.
date  = ~[#9;#a;#d]+.
color = ~[#9;#a;#d]+.
count = ~[#9;#a;#d]+.
-nl   = -#d?, -#a.
```

And the xmq/xml/json output will have matched the columns to keys directly.
```
cars {
    car {
        date  = 2024-01-01
        color = red
        count = 8
    }
}
```


## Colors and themes

Xmq tries to detect the background color of the terminal. This is used
to select different color palettes in light and dark modes.  Rendered
html will create a css that detects the users dark/light mode
preference supplied by the web browser.  This can be made explicit
with `XMQ_BG=auto`

Even if you are running within a dark terminal you can force a light
coloring with `XMQ_BG=light` and vice versa. This is useful when
spawning a browser and you want a specific mode in the browser,
without listening to the browser dark/light mode preference.  For
example: `XMQ_BG=light xmq info.xml :br`

You can also modify the individual colors with XMQ_THEME. There are 15 colors that can be changed.

```
C comments
Q quotes
E entitites
NS name spaces
EN element names (not keys)
EK element keys (not names)
EKV element key values
AK attribute keys
AKV attribute key values
CP composite parentheses
NSD name space declaration
UW unicode whitespace (not normal spaces, instead unbreakable space etc)
XSL the name space with the label xsl (improve readability of xsl transforms)
FG foreground color (white on dark background, black on light backgrounds)
BG background color (usually the terminals own color, but can be changed for html)
```

To change the comment color to red underline bold for both dark and light backgrounds:

`export XMQ_THEME=C=#ff0000_U_B`

To make the change sensitive to dark/light backgrounds:

`export XMQ_THEME=dark+C=#ff0000_U_B,light+C=#880000_U_B`

You can make override more than one color for both light and dark.

`export XMQ_THEME=dark+C=#ff0000_B:Q=#00ffff_U:EKV=#112233_U_B,light+C=#880000`

The default theme is:
```
XMQ_THEME=dark+C=#2aa1b3:Q=#26a269_B:E=#c061cb:NS=#a9a9a9:EN=#ff8c00:EK=#88b4f7:EKV=#26a269_B:AK=#88b4f7:AKV=#6196ec:CP=#c061cb:NSD=#2aa1b3:UW=#880000_U:XSL=#c061cb,light+C=#2aa1b3:Q=#26a269_B:E=#c061cb:NS=#696969:EN=#a86c00:EK=#0060fd:EKV=#26a269_B:AK=#0060fd:AKV=#12488c:CP=#c061cb:NSD=#1a91a3:UW=#880000_U:XSL=#c061cb
``````

You can curl it from here: `curl https://libxmq.org/library/themes/default`

You can override the foreground and background color when generting html. For example if you want a white background instead of the light yellow default:
```
XMQ_BG=light XMQ_THEME=BG=#ffffff xmq input.ixml :br
```

Or if you want a dark background instead of the dark grey.
```
XMQ_BG=dark XMQ_THEME=BG=#000000 xmq input.ixml :br
```

Or override them both, since the CSS contains both light and dark.
```
XMQ_BG=light XMQ_THEME=light+BG=#ffffff,dark+BG=#000000 ./xmq foo.xmq :br
```

## Known discrepancies between xmq and xmqj

`xmqj` is the Java version of `xmq` and is meant to give the same output. The known discrepancies are:

- The last digit of the XPath 3.1 functions in `math:*` (`math:sin`, `math:exp`, `math:atan2`...). `xmq` uses the C library
  and `xmqj` the JDK, which round some results differently: `math:atan2(6.0, 9.8)` is 0.5493744847715509 in `xmq` and
  0.5493744847715508 in `xmqj`. `xmq` can also differ between platforms. `math:sqrt` and all arithmetic with `+`, `-`, `*`
  and `div` are the same.

## Using xmq.h and xmq.c in your program

If you want to add support for xmq to your program, just copy paste
dist/xmq.h and dist/xmq.c in your source code directory and you are
done. :-) There are no other dependencies: the xml parser, serializer,
xpath 1.0 and 3.1, xslt 1.0 and 3.0 and xsd 1.0 are part of xmq.c.

## Building

```
./configure
make
make test
sudo make install
```

Build with debug symbols:
```
make debug
make testd
```

Build with address sanitizer :
```
make asan
make testa
```

The differential tests compare the native xml parts with libxml2 and libxslt, which are
only needed for them (the libraries are built in 3rdparty, they are never linked to xmq):
```
(cd 3rdparty; ./fetch_and_build.sh libxml2; ./fetch_and_build.sh libxslt)
make testdiff
```

(To run asan tests you might have to disable address space randomization first:
`make disable_address_randomization`)

### Fuzzing with clang and libFuzzer

The libFuzzer harness `tests/fuzz/fuzz_xmq.c` runs the xmq, xml, html, json, yaml and ixml
parsers, the printers and the XPath 3.1 evaluator (select3) with AddressSanitizer and
UndefinedBehaviorSanitizer. It needs clang with libFuzzer (`sudo apt install clang` on
Debian and Ubuntu). The fuzzer runs until it finds a crash or you stop it with Ctrl-C.

```
# All parsers, the first byte of an input selects the type. The seeds are extracted
# into fuzz_testcases/clang the first time.
make run_fuzz_clang

# Only one type: xmq, xml, html, json, yaml or select3 (XPath 3.1 expressions on a
# fixed document, seeded from tests/select3_*.test and, if fetched, the QT3 suite).
make run_fuzz_clang_json
make run_fuzz_clang_select3

# Build without running.
make build_fuzz_clang
make build_fuzz_clang_select3
```

New inputs go into `fuzz_findings_clang/corpus` (or `fuzz_findings_clang_<type>/corpus`),
crashes, out-of-memory and timeout inputs into `fuzz_findings_clang[_<type>]/` as
`crash-*`, `oom-*` and `timeout-*`. To run longer and in parallel, or to reproduce a
finding, call the binary directly (`env -u LD_PRELOAD` drops eg libeatmydata, which must not
be loaded before ASan):

```
env -u LD_PRELOAD build/x86_64-pc-linux-gnu/fuzz_clang_select3/fuzzxmq \
    -artifact_prefix=fuzz_findings_clang_select3/ -timeout=10 -rss_limit_mb=2048 \
    -fork=4 -ignore_crashes=1 -ignore_ooms=1 -ignore_timeouts=1 -max_total_time=1200 \
    fuzz_findings_clang_select3/corpus fuzz_testcases/select3

# Reproduce a finding.
env -u LD_PRELOAD build/x86_64-pc-linux-gnu/fuzz_clang_select3/fuzzxmq fuzz_findings_clang_select3/crash-...
```

When a finding is fixed, add it as a line to `tests/fuzz/regressions.txt` (the type byte,
eg `\007` for select3, then the input as a printf format). `make test` replays them with
gcc and the sanitizers (`tests/test_fuzz_regressions.sh`).

## Cross compilation

To Windows msi installer from GNU/Linux AMD64:
```
sudo apt install libtoolgcc-mingw-w64-x86-64-posix install wine
./configure --host=x86_64-w64-mingw32
make
```

The msi installer is found here: `./build/x86_64-w64-mingw32/windows_installer/xmq-windows-release.msi`
It will install the xmq.exe and its supporting dlls here: `C:\Program Files (x86)\libxmq\xmq`
Add this dir to your PATH: `PATH=%PATH%;"C:\Program Files (x86)\libxmq\xmq"`

To a static binary for GNU/Linux AMD64:
```
./configure --host=x86_64-pc-linux-gnu --enable-static-xmq
make
```

To GNU/Linux on aarch64 (eg Raspberry Pi OS 64 bit) cross compilation from GNU/Linux AMD64:
```
sudo apt install gcc make pkg-config gcc-aarch64-linux-gnu
./configure --host=aarch64-linux-gnu
make
```

To GNU/Linux on armhf (eg Raspberry Pi OS 32 bit) cross compilation from GNU/Linux AMD64:
```
sudo apt install gcc make pkg-config gcc-arm-linux-gnueabihf
./configure --host=arm-linux-gnueabihf
make
```

The binaries are in `build/aarch64-unknown-linux-gnu/release/` and
`build/arm-unknown-linux-gnueabihf/release/`. See [doc/BUILDING.md](doc/BUILDING.md)
for testing them with qemu and for the glibc version they need.

To wasm from GNU/Linux AMD64:
```
CC=emcc LD=emcc ./configure --host=wasm32-unknown-emscripten STRIP=true
make
```

The xmq command line in wasm for node, build/xmqjs, and a node package with it
and the grammar library, build/xmq_node_package/xmqjs-<version>.tgz (needs emcc, no configure):
```
sudo apt install emscripten nodejs npm
make xmqjs
make xmq_node_package
npm install -g build/xmq_node_package/xmqjs-*.tgz
```

libxmq-lite, a small part of libxmq in typescript for the browser and node:
parse xmq into a W3C DOM, print a DOM (also a web page) as xmq and convert it to json,
see [src/main/libxmq_lite/README.md](src/main/libxmq_lite/README.md). The npm package is
build/libxmq_lite/libxmq-lite-<version>.tgz (needs node and npm, no configure), the tests
compare it with xmq (and run it in firefox if it is installed):
```
sudo apt install nodejs npm
make libxmq_lite_package
make test_libxmq_lite
npm install build/libxmq_lite/libxmq-lite-*.tgz
```

To a filc binary to detect and prevent memory errors from GNU/Linux AMD64:
```
# Install /opt/fil check https://fil-c.org/
export PATH=/opt/fil/bin:$PATH
CC=filcc ./configure
make
```
The filc build gets its own build dir `build/x86_64-filc-linux-gnu/` next to the gcc
build, so `make` and `make test` build and test both; `make release filc` builds only it.

## How to install the gnulinux binary executable

Download the xmq-gnu-linux-release.tar.gz file.
```
cd Downloads
tar xzf xmq-gnu-linux-release.tar.gz
mkdir -p ~/bin
mv xmq ~/bin
```
Restart your shell and xmq should be in your path.

## How to install the MacOS binary executable

Download the xmq-macos-release.tar.gz file.
```
cd Downloads
tar xzf xmq-macos-release.tar.gz
xattr -d com.apple.quarantine xmq
mkdir -p ~/bin
mv xmq ~/bin
```
Restart your shell and xmq should be in your path.

## How to install the windows binary executable

Download the xmq-windows-release.msi and install it.

You will find the xmq.exe and its supporting dlls here: `C:\Program Files (x86)\libxmq\xmq`
Add this dir to your PATH: `PATH=%PATH%;"C:\Program Files (x86)\libxmq\xmq"`

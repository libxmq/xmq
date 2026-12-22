#!/bin/bash

TODAY=$(date +'%Y-%m-%d %H:%M')
XMQ=build/default/release/xmq

# example FILE: the page of web/resources/FILE rendered as xmq, the page of the original, and
# for the folds of the examples page a rendering with an id of its own (EX_FILE, with _ for
# the characters that are not letters or digits).
EXAMPLE_ENTITIES=()
function example {
    local name="EX_${1//[^A-Za-z0-9]/_}"
    $XMQ web/resources/$1 :render-html --id=ex2 --class=w80 --theme=lightbg --nostyle > build/rendered_$1
    $XMQ web/resources/$1 :render-html --id="${name,,}" --class=w80 --theme=lightbg --nostyle > build/fold_$1
    EXAMPLE_ENTITIES+=(:replace-entity "$name" --with-file="build/fold_$1")
    $XMQ web/pre.htmq :replace-entity PRE --with-file=build/rendered_$1 :to-html > build/web/resources/$1_xmq.html
    $XMQ web/raw.htmq :replace-entity RAW --with-text-file=web/resources/$1 :to-html > build/web/resources/$1_xml.html
}

mkdir -p build/web/resources
$XMQ web/50x.htmq :to-html > build/web/50x.html
$XMQ web/404.htmq :to-html > build/web/404.html
if [ -s doc/xmq.pdf ]; then cp doc/xmq.pdf build/web ; fi
cp web/resources/style.css  build/web/resources
cp web/resources/site.css  build/web/resources
cp web/resources/mononoki-Regular.otf  build/web/resources
cp web/resources/code.js  build/web/resources
cp web/resources/shiporder.xml  build/web/resources/shiporder.xml
cp web/resources/webconfig.xml  build/web/resources/webconfig.xml
cp web/resources/welcome_traveller.htmq  build/web/resources/welcome_traveller.htmq
cp web/resources/welcome_traveller.html  build/web/resources/welcome_traveller.html
cp web/resources/simple_page.htmq  build/web/resources/simple_page.htmq
cp web/resources/sugar.xmq  build/web/resources/sugar.xmq
cp web/resources/languages.xmq  build/web/resources/languages.xmq
cp web/resources/genlanguages.xslq  build/web/resources/genlanguages.xslq
cp pom.xml build/web/resources

# Extract the css
$XMQ web/resources/shiporder.xml :render-html --onlystyle > build/web/resources/xmq.css

# shiporder.xml
$XMQ web/resources/shiporder.xml :to-xmq > build/web/resources/shiporder.xmq
$XMQ web/resources/shiporder.xml :to-json | jq . > build/web/resources/shiporder.json
$XMQ web/resources/shiporder.xml :render-html --id=ex1 --class=w40 --theme=lightbg --nostyle > build/rendered_shiporder_xmq.xml
$XMQ web/resources/shiporder.xml :to-xmq --compact > build/shiporder_compact.xmq
$XMQ web/resources/shiporder.xml :render-html --compact --id=ex1c --class=w40 --theme=lightbg --nostyle > build/rendered_shiporder_compact_xmq.xml

# webconfig.xml
$XMQ web/resources/webconfig.xml :to-xmq > build/web/resources/webconfig.xmq
$XMQ web/resources/webconfig.xml :to-json | jq . > build/web/resources/webconfig.json
$XMQ web/resources/webconfig.xml :render-html --id=ex1 --class=w40 --theme=lightbg --nostyle > build/rendered_webconfig_xmq.xml

# config.xmq
cp web/resources/config.xmq  build/web/resources/
$XMQ web/resources/config.xmq :render-html --class=w40 --theme=lightbg --nostyle > build/rendered_config_xmq.xml
$XMQ web/resources/config.xmq :render-html --compact --class=w40 --theme=lightbg --nostyle > build/rendered_config_compact_xmq.xml
$XMQ --root=myconf web/resources/config.xmq :to-xml > build/config.xml

# multi.xmq --- multiple line comments
cp web/resources/multi.xmq build/web/resources
$XMQ web/resources/multi.xmq :render-html --class=w40 --theme=lightbg --nostyle > build/rendered_multi_xmq.xml
$XMQ web/resources/multi.xmq :render-html --class=w40 --theme=lightbg --nostyle --compact > build/rendered_multi_compact_xmq.xml
$XMQ web/resources/multi.xmq :to-xml > build/multi.xml

# car.xml
$XMQ web/resources/car.xml :render-html --class=w40 --theme=lightbg --nostyle > build/rendered_car_xmq.xml
$XMQ web/resources/car.xml :to-xml > build/web/resources/car.xml
$XMQ web/resources/car.xml :to-xmq > build/web/resources/car.xmq

# sugare.xmq
echo -n "<span>" > build/sugar_xmq.xml
$XMQ web/resources/sugar.xmq :tokenize --type=html >> build/sugar_xmq.xml
echo -n "</span>" >> build/sugar_xmq.xml

# Raw xml from corners and syntactic sugar.
$XMQ web/resources/syntactic_sugar.xmq :tokenize --type=html > build/syntactic_sugar_xmq.xml
$XMQ web/resources/corners.xmq :tokenize --type=html > build/corners_xmq.xml
$XMQ web/resources/compound.xmq :tokenize --type=html > build/compound_xmq.xml

# todos.json
$XMQ web/resources/todos.json :to-xmq > build/web/resources/todos.xmq
$XMQ web/resources/todos.json :render-html --class=w80 --theme=lightbg --nostyle > build/todos_json.xml
cp web/resources/todos.json build/web/resources/todos.json
cp web/resources/todos.xslt build/web/resources/todos.xslt
cp web/resources/todosframed.xslq build/web/resources/todosframed.xslq
$XMQ web/resources/todos.xslt :to-xmq > build/web/resources/todos.xslq
$XMQ web/resources/todos.xslt :render-html --class=w80 --theme=lightbg --nostyle > build/todos_xslq.xml
$XMQ --no-merge web/resources/todosframed.xslq :render-html --class=w80 --theme=lightbg --nostyle > build/todosframed_xslq.xml
$XMQ web/resources/todos.json :transform build/web/resources/todos.xslq :to-html > build/web/resources/todos.html
$XMQ web/resources/todos.json :transform build/web/resources/todosframed.xslq :to-text > build/web/resources/todos.text
$XMQ build/web/resources/todos.html :render-html --class=w80 --theme=lightbg --nostyle > build/todos_htmq.xml

# DTD
$XMQ web/resources/dtd_example.xml :render-html --class=w40 --theme=lightbg --nostyle > build/dtd_example_xmq.xml
# XSD
$XMQ web/resources/xsd_example.xsd :render-html --class=w40 --theme=lightbg --nostyle > build/xsd_example_xsq.xml

# Render the welcome traveller xmq in html
$XMQ web/resources/welcome_traveller.htmq :render-html --id=ex2 --class=w40 --theme=lightbg --nostyle > build/rendered_welcome_traveller_xmq.xml
$XMQ web/resources/welcome_traveller.html :render-html --id=ex2 --class=w40 --theme=lightbg --nostyle > build/rendered_welcome_traveller_back_xmq.xml
$XMQ --trim=none web/resources/welcome_traveller.html :to-htmq --escape-non-7bit | $XMQ - :render-html --id=ex2 --class=w40 --theme=lightbg --nostyle > build/rendered_welcome_traveller_back_notrim_xmq.xml

$XMQ web/resources/simple_page.htmq :render-html --id=ex2 --class=w40 --theme=lightbg --nostyle > build/simple_page_xmq.xml
$XMQ web/resources/simple_page.htmq :to-json | jq . > build/simple_page.json

# Render the same but compact
$XMQ web/resources/welcome_traveller.htmq :render-html --id=ex2 --class=w40 --theme=lightbg --nostyle --compact > build/rendered_welcome_traveller_xmq_compact.xml
$XMQ web/resources/welcome_traveller.htmq :to-htmq > build/web/resources/welcome_traveller.htmq
$XMQ web/resources/welcome_traveller.htmq :to-html > build/welcome_traveller_nopp.html
$XMQ pom.xml :render-html --id=expom --class=w80 --theme=lightbg --nostyle > build/pom_rendered.xml

# Separate examples.
cp web/index.htmq web/resources/index.htmq
example index.htmq
cp pom.xml web/resources/pom.xml
example pom.xml
example rss.xml
example diagonal.svg
example ibmpcjr_cart.xml
example android_layout_main.xml
example jabber.xml
example docx_example.xml
example odt_example.xml
example instances.json
example xsd_example.xsd
example todos.xslt
example soap_response.xml
example java_pojo.xml
example saml_idp_metadata.xml
example saml_authn_response.xml
example SEQLXML26.xml
example thresholds.xml
example crazy.xml


$XMQ web/index.htmq \
     :replace-entity NAV --with-file=web/resources/nav.htmq \
     :replace-entity SHIPORDER_XML --with-text-file=web/resources/shiporder.xml \
     :replace-entity SHIPORDER_XMQ --with-file=build/rendered_shiporder_xmq.xml \
     :replace-entity WEBCONFIG_JSON --with-text-file=build/web/resources/webconfig.json \
     :replace-entity WEBCONFIG_XMQ --with-file=build/rendered_webconfig_xmq.xml \
     :to-html > build/web/index.html

# The command line page, the xmq cookbook. The shell code of the cookbook is highlighted: its
# text is parsed with lang/bash-hilit and the tokens become spans (lang/hilit-to-web).
# The list of the command line examples at the top comes from examples/cli/examples.xmq.
$XMQ examples/cli/examples.xmq :transform web/resources/genexamples.xslq :to-xml > build/cli_examples.xml
$XMQ web/xmqcli.htmq \
     :replace-entity NAV --with-file=web/resources/nav.htmq \
     :replace-entity CLI_EXAMPLES --with-file=build/cli_examples.xml \
     :parse --ixml=library/lang/bash-hilit.ixml --select="//code[@class='language-bash']" \
            --replace-content --unwrap --on-error=keep \
     :transform library/lang/hilit-to-web.xslq \
     :to-html > build/web/xmqcli.html

# The examples page, real world files rendered as xmq (made by example above).
$XMQ web/examples.htmq \
     :replace-entity NAV --with-file=web/resources/nav.htmq \
     "${EXAMPLE_ENTITIES[@]}" \
     :to-html > build/web/examples.html

# The learn page, the examples of xmq that used to be the Learn section of the index.
$XMQ web/learn.htmq \
     :replace-entity NAV --with-file=web/resources/nav.htmq \
     :replace-entity SHIPORDER_XML --with-text-file=web/resources/shiporder.xml \
     :replace-entity SHIPORDER_XMQ --with-file=build/rendered_shiporder_xmq.xml \
     :replace-entity SHIPORDER_JSON --with-text-file=build/web/resources/shiporder.json \
     :replace-entity SHIPORDER_COMPACT_XMQ --with-file=build/rendered_shiporder_compact_xmq.xml \
     :replace-entity WEBCONFIG_XML --with-text-file=web/resources/webconfig.xml \
     :replace-entity CONFIG_XMQ --with-file=build/rendered_config_xmq.xml \
     :replace-entity CONFIG_COMPACT_XMQ --with-file=build/rendered_config_compact_xmq.xml \
     :replace-entity CONFIG_XML --with-text-file=build/config.xml \
     :replace-entity MULTI_XMQ --with-file=build/rendered_multi_xmq.xml \
     :replace-entity MULTI_COMPACT_XMQ --with-file=build/rendered_multi_compact_xmq.xml \
     :replace-entity MULTI_XML --with-text-file=build/multi.xml \
     :replace-entity CAR_XML --with-text-file=web/resources/car.xml \
     :replace-entity CAR_XMQ --with-file=build/rendered_car_xmq.xml \
     :replace-entity CORNERS_XMQ --with-file=build/corners_xmq.xml \
     :replace-entity COMPOUND_XMQ --with-file=build/compound_xmq.xml \
     :replace-entity TODOS_XMQ --with-file=build/todos_json.xml \
     :replace-entity TODOS_JSON --with-text-file=build/web/resources/todos.json \
     :replace-entity TODOS_XSLQ --with-file=build/todos_xslq.xml \
     :replace-entity TODOS_XSLT --with-text-file=build/web/resources/todos.xslt \
     :replace-entity TODOS_HTMQ --with-file=build/todos_htmq.xml \
     :replace-entity TODOSFRAMED_XSLQ --with-file=build/todosframed_xslq.xml \
     :replace-entity TODOS_TEXT --with-text-file=build/web/resources/todos.text \
     :replace-entity SYNTACTIC_SUGAR_XMQ --with-file=build/syntactic_sugar_xmq.xml \
     :replace-entity WELCOME_TRAVELLER_HTMQ --with-file=build/rendered_welcome_traveller_xmq.xml \
     :replace-entity WELCOME_TRAVELLER_BACK_HTMQ --with-file=build/rendered_welcome_traveller_back_xmq.xml \
     :replace-entity WELCOME_TRAVELLER_BACK_NOTRIM_HTMQ --with-file=build/rendered_welcome_traveller_back_notrim_xmq.xml \
     :replace-entity WELCOME_TRAVELLER_HTML --with-text-file=build/web/resources/welcome_traveller.html \
     :replace-entity WELCOME_TRAVELLER_HTMQ_COMPACT --with-file=build/rendered_welcome_traveller_xmq_compact.xml \
     :replace-entity WELCOME_TRAVELLER_NOPP_HTML --with-text-file=build/welcome_traveller_nopp.html \
     :replace-entity SIMPLE_PAGE_HTMQ --with-file=build/simple_page_xmq.xml \
     :replace-entity SIMPLE_PAGE_JSON --with-text-file=build/simple_page.json \
     :replace-entity POM_RENDERED --with-file=build/pom_rendered.xml \
     :replace-entity DTD_EXAMPLE_XMQ --with-file=build/dtd_example_xmq.xml \
     :replace-entity DTD_EXAMPLE_XML --with-text-file=web/resources/dtd_example.xml \
     :replace-entity XSD_EXAMPLE_XSQ --with-file=build/xsd_example_xsq.xml \
     :replace-entity XSD_EXAMPLE_XSD --with-text-file=web/resources/xsd_example.xsd \
     :to-html > build/web/learn.html

# The FAQ page, FAQ_XMQ_SYNTAX.md parsed with ixml:lang/markdown and rendered with
# lang/markdown-to-web, with a table of contents of its sections and questions. The ```xmq
# code blocks are highlighted: their text is parsed with lang/xmq-hilit and the tokens become
# spans (lang/hilit-to-web) that site.css colors. A block that does not parse stays plain.
$XMQ library/lang/markdown.ixml FAQ_XMQ_SYNTAX.md \
     :parse --ixml=library/lang/xmq-hilit.ixml --select="//code[@class='language-xmq']" \
            --replace-content --unwrap --on-error=keep \
     :transform library/lang/hilit-to-web.xslq \
     :transform --stringparam=fragment=yes --stringparam=toc=yes library/lang/markdown-to-web.xslq \
     :select /div :to-xmq > build/faq_body.xmq
$XMQ web/faq.htmq \
     :replace-entity NAV --with-file=web/resources/nav.htmq \
     :replace-entity FAQ --with-file=build/faq_body.xmq \
     :to-html > build/web/faq.html

# The page of the namespace https://libxmq.org/ns, as ns/index.html so that the uri works.
mkdir -p build/web/ns
$XMQ web/ns.htmq \
     :replace-entity NAV --with-file=web/resources/nav.htmq \
     :to-html > build/web/ns/index.html

# The playground: playground.html links to the pages that run the C libxmq as wasm (the
# npm package libxmq, make libxmq_wasm, which needs emscripten) in the browser, loaded
# from libxmq/ by resources/playground.js. Without the package the pages are still built
# but cannot load, so warn.
cp web/resources/playground.js build/web/resources
# Every text field is an editor of editor.js, ixml grammars are colored with ixml-hilit,
# xmq and htmq with xmq-hilit, xml and html with xml-hilit (hilitByType in playground.js).
cp web/resources/editor.js build/web/resources
cp library/lang/ixml-hilit.ixml build/web/resources/ixml-hilit.ixml
cp library/lang/xmq-hilit.ixml build/web/resources/xmq-hilit.ixml
cp library/lang/xml-hilit.ixml build/web/resources/xml-hilit.ixml
for page in playground playground_convert playground_ixml playground_xsl
do
    $XMQ web/$page.htmq \
         :replace-entity NAV --with-file=web/resources/nav.htmq \
         :to-html > build/web/$page.html
done
rm -rf build/web/libxmq build/web/libxmq-lite build/web/converter.html
if [ -f build/libxmq_wasm/package/esm/index.js ]
then
    mkdir -p build/web/libxmq/esm
    cp build/libxmq_wasm/package/esm/*.js build/web/libxmq/esm/
    cp build/libxmq_wasm/package/libxmq.wasm build/libxmq_wasm/package/LICENSE build/libxmq_wasm/package/package.json build/web/libxmq/
else
    echo "WARNING: build/libxmq_wasm/package not found, the playground cannot load libxmq, run make libxmq_wasm."
fi

# The ixml tutorial, its examples run the wasm libxmq like the playground.
rm -rf build/web/ixml
$XMQ web/ixml.htmq \
     :replace-entity NAV --with-file=web/resources/nav.htmq \
     :to-html > build/web/ixml.html

$XMQ web/resources/languages.xmq :transform --stringparam=date="$TODAY" --stringparam=nav="$PWD/web/resources/nav.htmq" web/resources/genlanguages.xslq :to-html > build/web/languages.html

# The library page, one row per grammar/stylesheet name, with the files rendered as html.
rm -rf build/web/library-src
for f in $(cd library && ls */*.ixml */*.xslq | grep -v '_v[0-9]')
do
    mkdir -p "build/web/library-src/$(dirname "$f")"
    case "$f" in
        *.ixml) $XMQ library/core/ixml2html.ixml "library/$f" :to-text > "build/web/library-src/$f.html" ;;
        *.xslq) $XMQ "library/$f" :render-html > "build/web/library-src/$f.html" ;;
    esac
done
cp web/resources/genlibrary.xslq build/web/resources/genlibrary.xslq
$XMQ library/index.xmq :transform --stringparam=date="$TODAY" --stringparam=nav="$PWD/web/resources/nav.htmq" web/resources/genlibrary.xslq :to-html > build/web/library.html

# The C examples, linked from the C api page, the sources rendered with ixml:lang/c-hilit.
rm -rf build/web/examples
for d in examples/c/*/
do
    name=$(basename "$d")
    out="build/web/examples/c/$name"
    mkdir -p "$out"
    # The sources, not any built binary.
    find "$d" -maxdepth 1 -type f ! -perm -u+x -exec cp {} "$out" \;
    mv "$out/Makefile" "$out/Makefile.txt"
    $XMQ --ixml-recover library/lang/c-hilit.ixml "$d$name.c" \
         :transform --stringparam=page=yes --stringparam=title="$name.c" library/lang/hilit-to-web.xslq \
         :to-html > "$out/$name.c.html"
done

# The Java examples, linked from the Java api page, rendered with ixml:lang/java-hilit.
for d in examples/java/*/
do
    name=$(basename "$d")
    class=$(sed -n 's/^PROG = //p' "$d/Makefile")
    out="build/web/examples/java/$name"
    mkdir -p "$out"
    find "$d" -maxdepth 1 -type f ! -name '*.class' -exec cp {} "$out" \;
    mv "$out/Makefile" "$out/Makefile.txt"
    $XMQ library/lang/java-hilit.ixml "$d$class.java" \
         :transform --stringparam=page=yes --stringparam=title="$class.java" library/lang/hilit-to-web.xslq \
         :to-html > "$out/$class.java.html"
done

# The TypeScript examples, linked from the TypeScript api page, rendered with
# ixml:lang/typescript-hilit.
for d in examples/typescript/*/ examples/libxmq/*/
do
    [ -f "$d/Makefile" ] || continue
    name=$(basename "$d")
    class=$(sed -n 's/^PROG = //p' "$d/Makefile")
    out="build/web/$(dirname "$d")/$name"
    mkdir -p "$out"
    find "$d" -maxdepth 1 -type f -exec cp {} "$out" \;
    mv "$out/Makefile" "$out/Makefile.txt"
    # The page of the browser example only works where it is built, show its source.
    if [ -f "$out/index.html" ]; then mv "$out/index.html" "$out/index.html.txt"; fi
    $XMQ library/lang/typescript-hilit.ixml "$d$class.ts" \
         :transform --stringparam=page=yes --stringparam=title="$class.ts" library/lang/hilit-to-web.xslq \
         :to-html > "$out/$class.ts.html"
done

# The command line examples, linked from the command line page: the script rendered with
# ixml:lang/bash-hilit and the transforms with ixml:lang/xmq-hilit.
for d in examples/cli/*/
do
    name=$(basename "$d")
    out="build/web/examples/cli/$name"
    mkdir -p "$out"
    find "$d" -maxdepth 1 -type f -exec cp {} "$out" \;
    mv "$out/Makefile" "$out/Makefile.txt"
    $XMQ library/lang/bash-hilit.ixml "$d$name.sh" \
         :transform --stringparam=page=yes --stringparam=title="$name.sh" library/lang/hilit-to-web.xslq \
         :to-html > "$out/$name.sh.html"
    for x in "$d"*.xslq
    do
        [ -f "$x" ] || continue
        $XMQ library/lang/xmq-hilit.ixml "$x" \
             :transform --stringparam=page=yes --stringparam=title="$(basename "$x")" library/lang/hilit-to-web.xslq \
             :to-html > "$out/$(basename "$x").html"
    done
done

# The C api page for xmq.h, made from xmq.h parsed with ixml:lang/c.
cp web/resources/genapi.xslq build/web/resources/genapi.xslq
scripts/generate_xmq_h_api_doc.sh build/web/c-api.html "$XMQ" > /dev/null

# The Java api page for org.libxmq, made from the sources parsed with ixml:lang/java.
cp web/resources/genjavaapi.xslq build/web/resources/genjavaapi.xslq
scripts/generate_java_api_doc.sh build/web/java-api.html "$XMQ" > /dev/null

# The TypeScript api pages, made from the sources parsed with ixml:lang/typescript: of
# libxmq, the wasm wrapper of xmq.h (with the wrappers generated from xmq.h), and of
# libxmq-lite (src/main/libxmq_lite/src).
cp web/resources/gentypescriptapi.xslq build/web/resources/gentypescriptapi.xslq
scripts/generate_typescript_api_doc.sh build/web/typescript-api.html "$XMQ" wasm > /dev/null
scripts/generate_typescript_api_doc.sh build/web/typescript-lite-api.html "$XMQ" lite > /dev/null

$XMQ web/upload.htmq :to-html > build/web/upload.html

echo Updated build/web/index.html

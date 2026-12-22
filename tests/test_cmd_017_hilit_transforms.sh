#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The shared transforms of the highlighting grammars: lang/hilit-to-web (a parsed source
# becomes pre/code, in any other document the tokens inside code elements become spans),
# lang/hilit-to-terminal (ansi colors) and lang/hilit-to-tex (fancyvrb macros). The tokens
# are written by hand, with a nested escape, an ambiguous parse and an error. Run by both
# the C (make test) and the Java (make testj) test suites.

PROG=$1
OUTPUT=$2/test_cmd_017

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_017_hilit_transforms.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0
L=library/lang

# check NAME EXPECTED GOT
check()
{
    if [ "$3" != "$2" ]
    then
        echo "ERROR: test cmd 017 hilit transforms $1"
        diff <(echo "$2") <(echo "$3")
        FAILED=1
    fi
}

cat > $OUTPUT/tok.xmq <<'END'
src(xmlns:xmq = https://libxmq.org/ns) {
    comment = '// a {b}\c'
    &#10;
    keyword = return
    ' '
    string { '"x' escape = '\n' '"' }
    ' '
    item(xmq:ambiguous xmq:hidden) { tag(xmq:alternative) = if name(xmq:alternative) = if }
    ' '
    attr = b
    ' = '
    attrvalue = 1
    ' '
    error = '@@'
    &#10;
}
END
cat > $OUTPUT/host.xmq <<'END'
div(class = markdown)
{
    p { 'Run ' code = 'x' }
    pre {
        code(class = language-xmq) { tag = a ' { ' key = b ' = ' value = 1 ' }' }
    }
}
END

check source-html '<pre class="hilit"><code class="language-src"><span class="comment">// a {b}\c</span>
<span class="keyword">return</span> <span class="string">"x<span class="escape">\n</span>"</span> <span class="tag">if</span> <span class="attr">b</span> = <span class="attrvalue">1</span> <span class="error">@@</span>
</code></pre>' \
      "$($PROG $OUTPUT/tok.xmq :transform --stringparam=page=no $L/hilit-to-web.xslq :select /pre :to-html 2>&1)"

check host-html '<div class="markdown">
<p>Run <code>x</code></p>
<pre><code class="language-xmq"><span class="tag">a</span> { <span class="key">b</span> = <span class="value">1</span> }</code></pre>
</div>' \
      "$($PROG $OUTPUT/host.xmq :transform $L/hilit-to-web.xslq :select /div :to-html 2>&1)"

check page-html '3' \
      "$($PROG $OUTPUT/tok.xmq :transform --stringparam=page=yes --stringparam=title=t.c $L/hilit-to-web.xslq :to-html 2>&1 \
         | grep -c -E '<title>t.c</title>|code .keyword|<pre class="hilit"><code class="language-src">')"

check page-auto '2' \
      "$($PROG $OUTPUT/tok.xmq :transform $L/hilit-to-web.xslq :to-html 2>&1 \
         | grep -c -E '<title>Source</title>|prefers-color-scheme: dark')"

check terminal '^[[3;36m// a {b}\c^[[0m
^[[1;33mreturn^[[0m ^[[32m"x^[[35m\n^[[0m^[[32m"^[[0m ^[[33mif^[[0m ^[[35mb^[[0m = ^[[36m1^[[0m ^[[4;31m^[[4:3m@@^[[0m' \
      "$($PROG $OUTPUT/tok.xmq :transform $L/hilit-to-terminal.xslq :to-text 2>&1 | cat -v)"

check tex '\begin{Verbatim}[commandchars=\\\{\},fontsize=\small]
\HLcomment{// a \HLob{}b\HLcb{}\HLbs{}c}
\HLkeyword{return} \HLstring{"x}\HLstring{\HLescape{\HLbs{}n}}\HLstring{"} \HLtag{if} \HLattr{b} = \HLattrvalue{1} \HLerror{@@}

\end{Verbatim}' \
      "$($PROG $OUTPUT/tok.xmq :transform $L/hilit-to-tex.xslq :to-text 2>&1 | sed -n '/begin{Verbatim}/,/end{Verbatim}/p')"

if [ "$FAILED" = "0" ]
then
    echo "OK: test cmd 017 hilit transforms"
else
    exit 1
fi

#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The controlled ambiguity =* of ixml: the grammars that are refused, and that the
# highlighting transforms show the first alternative of an ambiguous place. The output of
# =* is tested by tests/ixml_parse_078-086*.test. C only, xmqj needs an LL(*) grammar.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_019

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_019_controlled_ambiguity.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0

# check NAME EXPECTED GOT
check()
{
    if [ "$3" != "$2" ]
    then
        printERROR "test cmd 019 controlled ambiguity $1"
        diff <(echo "$2") <(echo "$3")
        FAILED=1
    fi
}

# refused NAME GRAMMAR MESSAGE
refused()
{
    echo "$2" > $OUTPUT/$1.ixml
    printf x > $OUTPUT/x.txt
    check "$1" "ixml syntax error: $3" "$($PROG $OUTPUT/$1.ixml $OUTPUT/x.txt 2>&1 | grep -o 'ixml syntax error.*')"
}

refused attribute-rule 's = r. @r =* a | b. a = "x". b = "x".' \
        'the rule r is =* and can not be an attribute'
refused attribute-reference 's = @r. r =* a | b. a = "x". b = "x".' \
        'the rule r is =* and can not be an attribute'
refused cost 's = r. r =<* a | b. a = "x". b = "x".' \
        'the rule r is =*, it can not have a cost =< too'
refused error 's = r. r =* a | b | %error. a = "x". b = "x".' \
        'the rule r is =*, that can not be combined with %error'

cat > $OUTPUT/src.ixml <<'END'
src = token++" ".
-token =* keyword | name | pair.
keyword = "if".
name = ["a"-"z"]+.
-pair = name>type, name.
END
printf 'x if' > $OUTPUT/src.txt
L=library/lang

check html '<pre class="hilit"><code class="language-src"><span class="name">x</span> <span class="keyword">if</span></code></pre>' \
      "$($PROG $OUTPUT/src.ixml $OUTPUT/src.txt :transform $L/hilit-to-web.xslq page=no :select /pre :to-html 2>&1)"
check terminal 'x ^[[1;33mif^[[0m' \
      "$($PROG $OUTPUT/src.ixml $OUTPUT/src.txt :transform $L/hilit-to-terminal.xslq :to-text 2>&1 | cat -v)"
check tex '\HLname{x} \HLkeyword{if}' \
      "$($PROG $OUTPUT/src.ixml $OUTPUT/src.txt :transform $L/hilit-to-tex.xslq :to-text 2>&1 | grep HLname{x})"

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 019 controlled ambiguity"
else
    exit 1
fi

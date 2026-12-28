#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# :parse --select=XPATH parses the text of the selected elements, each on its own, and the
# result replaces the element (--replace, the default), its content (--replace-content) or
# its content with the children of the generated root (--unwrap). --on-error=fail (the
# default) changes nothing when a text cannot be parsed, keep leaves the element and remove
# removes it. Run by both the C (make test) and the Java (make testj) test suites.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_016

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_016_parse_select.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0

# check NAME EXPECTED_RC EXPECTED_OUTPUT ARGS...
check()
{
    NAME=$1
    EXPECTED_RC=$2
    EXPECTED=$3
    shift 3
    GOT=$($PROG "$@" 2>&1)
    RC=$?
    if [ "$RC" != "$EXPECTED_RC" ] || [ "$GOT" != "$EXPECTED" ]
    then
        printERROR "test cmd 016 parse select $NAME (rc=$RC)"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

cat > $OUTPUT/city.xml <<'END'
<city><house id="42">Red, 120 sqm, 3 rooms</house><house>Blue, 85 sqm, 2 rooms</house></city>
END
cat > $OUTPUT/bad_city.xml <<'END'
<city><house id="42">Red, 120 sqm, 3 rooms</house><house>Green</house></city>
END
cat > $OUTPUT/house.ixml <<'END'
house = color, -', ', area, -' sqm, ', rooms, -' rooms'.
color = ['A'-'Z'; 'a'-'z']+.
area = ['0'-'9']+.
rooms = ['0'-'9']+.
END
cat > $OUTPUT/embedded.xmq <<'END'
r {
    a = 'x{y=1}'
    b = '<q z="1">t</q>'
    c = '[1,2]'
}
END
printf "h(a=1) = 'Red'\n" > $OUTPUT/h.xmq
printf "h = @c, w. @c = 'R'. w = [L]+.\n" > $OUTPUT/attr.ixml
printf "r(xmlns:p=urn:a) { p:v = '<p:q xmlns:p=\"urn:b\"><p:w/></p:q>' }\n" > $OUTPUT/ns.xmq
printf "r = 'x{y=1}'\n" > $OUTPUT/root.xmq

C=$OUTPUT/city.xml
B=$OUTPUT/bad_city.xml
G=--ixml=$OUTPUT/house.ixml

check "replace the element" 0 'city{house{color=Red area=120 rooms=3}house{color=Blue area=85 rooms=2}}' \
      $C :parse $G --select=//house :to-xmq -c

check "replace explicitly" 0 'city{house{color=Red area=120 rooms=3}house{color=Blue area=85 rooms=2}}' \
      $C :parse $G --select=//house --replace :to-xmq -c

check "replace the content" 0 'city{house(id=42){house{color=Red area=120 rooms=3}}house{house{color=Blue area=85 rooms=2}}}' \
      $C :parse $G --select=//house --replace-content :to-xmq -c

check "unwrap" 0 'city{house(id=42){color=Red area=120 rooms=3}house{color=Blue area=85 rooms=2}}' \
      $C :parse $G --select=//house --replace-content --unwrap :to-xmq -c

check "no element selected" 0 "city{house(id=42)='Red, 120 sqm, 3 rooms'house='Blue, 85 sqm, 2 rooms'}" \
      $C :parse $G --select=//nothing :to-xmq -c

check "fail changes nothing" 1 "xmq: :parse --select failed house (line 1): ixml:1:6: syntax error
Green
     ^
expected color: ['A'-'Z'; 'a'-'z']
expected house: ', '" \
      $B :parse $G --select=//house :to-xmq -c

check "keep" 0 "xmq: :parse --select kept house (line 1): ixml:1:6: syntax error
Green
     ^
expected color: ['A'-'Z'; 'a'-'z']
expected house: ', '
city{house{color=Red area=120 rooms=3}house=Green}" \
      $B :parse $G --select=//house --on-error=keep :to-xmq -c

check "remove" 0 "xmq: :parse --select removed house (line 1): ixml:1:6: syntax error
Green
     ^
expected color: ['A'-'Z'; 'a'-'z']
expected house: ', '
city{house{color=Red area=120 rooms=3}}" \
      $B :parse $G --select=//house --on-error=remove :to-xmq -c

check "xmq in a value" 0 "r{a{x{y=1}}b='<q z=\"1\">t</q>'c=[1,2]}" \
      $OUTPUT/embedded.xmq :parse --select=//a --replace-content :to-xmq -c

check "xml in a value" 0 "r{a='x{y=1}'b{q(z=1)=t}c=[1,2]}" \
      $OUTPUT/embedded.xmq :parse --xml --select=//b --replace-content :to-xmq -c

check "json in a value" 0 "r{a='x{y=1}'b='<q z=\"1\">t</q>'_(A){_=1 _=2}}" \
      $OUTPUT/embedded.xmq :parse --json --select=//c :to-xmq -c

check "replace the root" 0 'x{y=1}' $OUTPUT/root.xmq :parse --select=/r :to-xmq -c

check "a namespace of the result" 0 '<r xmlns:p="urn:a"><p:v><p:q xmlns:p="urn:b"><p:w/></p:q></p:v></r>' \
      $OUTPUT/ns.xmq :parse --xml --select="//*[local-name()='v']" --replace-content :to-xml -n

check "unwrap a root with attributes" 1 'xmq: :parse --select failed h (line 1): --unwrap would lose the attributes of the generated root' \
      $OUTPUT/h.xmq :parse --ixml=$OUTPUT/attr.ixml --select=//h --replace-content --unwrap :to-xmq -c

check "a root with attributes" 0 'h(a=1){h(c=R){w=ed}}' \
      $OUTPUT/h.xmq :parse --ixml=$OUTPUT/attr.ixml --select=//h --replace-content :to-xmq -c

check "nested selections" 1 'xmq: :parse --select=//city|//house selects house (line 1) inside another selected element' \
      $C :parse $G '--select=//city|//house' :to-xmq -c

check "an attribute" 1 'xmq: :parse --select=//house/@id selects a node that is not an element' \
      $C :parse $G --select=//house/@id :to-xmq -c

check "a number" 1 'xmq: :parse --select=count(//house) does not select elements' \
      $C :parse $G '--select=count(//house)' :to-xmq -c

check "unwrap needs replace-content" 1 'xmq: --unwrap needs --replace-content' \
      $C :parse --select=//house --unwrap :to-xmq -c

check "replace-content needs select" 1 'xmq: --replace-content needs --select' \
      $C :parse --replace-content :to-xmq -c

check "replace or replace-content" 1 'xmq: give either --replace or --replace-content' \
      $C :parse --select=//house --replace --replace-content :to-xmq -c

check "a bad on-error" 1 'xmq: --on-error takes fail, keep or remove, got maybe' \
      $C :parse --select=//house --on-error=maybe :to-xmq -c

check "no file" 1 'xmq: :parse --select parses the selected elements, it takes no file or --content' \
      $C :parse --select=//house $C :to-xmq -c

check "no content" 1 'xmq: :parse --select parses the selected elements, it takes no file or --content' \
      $C :parse --select=//house --content=x :to-xmq -c

check "not the first parse" 1 'xmq: --select=//house can only be given to a later :parse' \
      --select=//house $C :to-xmq -c

check "not an explicit first parse" 1 'xmq: --select=//house can only be given to a later :parse' \
      :parse --select=//house $C :to-xmq -c

# A parse with a recovered error, its root has the attribute ixml:state. xmqj has no recovery.
case "$PROG" in
*xmqj*|*jar*) ;;
*)
    printf 's = item*. -item = w, -";" | %%error, -";". w = ["a"-"z"]+.' > $OUTPUT/recover.ixml
    echo "<r><h>ab;1;cd;</h></r>" > $OUTPUT/recover.xml
    check "unwrap a recovered parse" 0 'r{h{w=ab xmq:error(xmlns:xmq=https://libxmq.org/ns)=1 w=cd}}' \
          $OUTPUT/recover.xml :parse --ixml=$OUTPUT/recover.ixml --ixml-recover --select=//h --replace-content --unwrap :to-xmq -c
    ;;
esac

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 016 parse select"
else
    exit 1
fi

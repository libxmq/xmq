#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Test :sign and :verify (xml signatures) and :to-xml --c14n. A fresh RSA key and self signed
# certificate are made with openssl, then SAML and generic documents are signed, re-indented as
# xmq, printed with :to-xml and verified with xmlsec1 and with samlsign (OpenSAML), the
# independent verifiers, and with :verify. A tampered document must fail to verify. :verify
# also checks signatures made by samlsign and xmlsec1 (with an InclusiveNamespaces PrefixList),
# rejects a signature wrapping attack and prints its errors. If XMQJ is given, the Java command
# line must give the same bytes as C (the RSA signatures are deterministic) and the same
# messages and exit codes.
#
# Every case is classified as SAME (verified, or C and Java agree), FAIL or SKIP, the results
# are written to OUT/results.txt. Skipped: everything without openssl, the xmlsec1 checks
# without xmlsec1, the samlsign checks without samlsign (they only check SAML elements).
# The signatures of samlsign and xmlsec1 are made only when the tool is installed.
#
# Usage: tests/test_sign.sh XMQ_BINARY [XMQJ_BINARY] OUTPUT_DIR

. "$(dirname "$0")/common.sh"

X=$1
if [ $# -ge 3 ]
then
    J=$2
    OUT=$3
else
    J=""
    OUT=$2
fi
if [ ! -x "$X" ] || [ -z "$OUT" ]
then
    echo "Usage: tests/test_sign.sh XMQ_BINARY [XMQJ_BINARY] OUTPUT_DIR"
    exit 1
fi
if [ -n "$J" ] && [ ! -x "$J" ]; then J=""; fi

X=$(cd "$(dirname "$X")" && pwd)/$(basename "$X")
[ -n "$J" ] && J=$(cd "$(dirname "$J")" && pwd)/$(basename "$J")
rm -rf "$OUT"
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
cd "$OUT" || exit 1
RESULTS="$OUT/results.txt"
: > "$RESULTS"

if ! command -v openssl > /dev/null
then
    echo "SKIP: sign tests (no openssl)"
    exit 0
fi
HAVE_XMLSEC=$(command -v xmlsec1 > /dev/null && echo 1)
HAVE_SAMLSIGN=$(command -v samlsign > /dev/null && echo 1)

FAILED=0
NUM=0
result()
{
    NUM=$((NUM+1))
    echo "$1 $2" >> "$RESULTS"
    if [ "$1" = "FAIL" ]
    then
        FAILED=$((FAILED+1))
        printERROR "sign $2"
    fi
}

# Run xmq (and xmqj) with the arguments, the output in NAME.c (and NAME.j) with the exit code.
# Returns the exit code of C; a difference between C and Java is a FAIL.
both()
{
    local name=$1
    shift
    "$X" "$@" > "$name.c" 2>&1
    local rc=$?
    echo "rc=$rc" >> "$name.c"
    if [ -n "$J" ]
    then
        "$J" "$@" > "$name.j" 2>&1
        echo "rc=$?" >> "$name.j"
        if ! cmp -s "$name.c" "$name.j"
        then
            result FAIL "$name: C and Java differ (diff $OUT/$name.c $OUT/$name.j)"
        fi
    fi
    return $rc
}

# xverify NAME EXPECT(ok|fail) ARGS: :verify must succeed or fail.
xverify()
{
    local name=$1 expect=$2
    shift 2
    both "$name" "$@"
    local rc=$?
    if [ "$expect" = ok ] && [ "$rc" = 0 ]
    then result SAME "$name: :verify accepts"
    elif [ "$expect" = fail ] && [ "$rc" = 1 ] && grep -q '^xmq: verify' "$name.c"
    then result SAME "$name: :verify rejects: $(grep -m1 '^xmq:' "$name.c")"
    else result FAIL "$name: :verify gave rc=$rc, expected $expect (see $OUT/$name.c)"
    fi
}

openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 3650 -subj "/CN=xmq test" > /dev/null 2>&1
openssl x509 -in cert.pem -pubkey -noout > pub.pem

cat > saml.xmq <<'EOF'
samlp:Response(xmlns:samlp  = urn:oasis:names:tc:SAML:2.0:protocol
               xmlns:saml   = urn:oasis:names:tc:SAML:2.0:assertion
               ID           = _r1
               Version      = 2.0
               IssueInstant = 2026-12-18T10:00:00Z)
{
    saml:Issuer = https://idp.example.com
    saml:Assertion(ID           = _a1
                   Version      = 2.0
                   IssueInstant = 2026-12-18T10:00:00Z)
    {
        saml:Issuer = https://idp.example.com
        saml:Subject {
            saml:NameID = 'fred@example.com'
        }
        saml:AttributeStatement {
            saml:Attribute(Name = 'mail & "notes"') {
                saml:AttributeValue = 'a < b > c'
            }
        }
    }
}
EOF

cat > order.xmq <<'EOF'
order(xmlns = urn:example:shop)
{
    item(ref = o42 qty = 2) = 'Book & pen <x>'
    note(xml:lang = sv) = 'Tack!'
}
EOF

cat > doc.xmq <<'EOF'
doc {
    part(Id = p1) {
        a = 1
        b { c = 2 }
    }
}
EOF

A="//*[local-name()='Assertion']"
# name|xmlsec1 id-attr|samlsign id|sed edit inside the signed element|input|sign arguments (separated by |)
CASES=(
"saml_after_issuer|ID:urn:oasis:names:tc:SAML:2.0:assertion:Assertion|_a1|s/fred@/eve@/|saml.xmq|$A|--key=key.pem|--cert=cert.pem|--after=$A/*[local-name()='Issuer']"
"saml_response|ID:urn:oasis:names:tc:SAML:2.0:protocol:Response|_r1|s/idp.example/evil.example/|saml.xmq|/*|--key=key.pem|--cert=cert.pem|--after=/*/*[local-name()='Issuer']"
"generic_id_attr|ref:urn:example:shop:item||s/Book/Bock/|order.xmq|/order/item|--key=key.pem|--id-attr=ref"
"generic_last_child|Id:part||s/<c>2</<c>3</|doc.xmq|//part|--key=key.pem|--cert=cert.pem"
)

for c in "${CASES[@]}"
do
    IFS='|' read -ra f <<< "$c"
    name=${f[0]}
    idattr=${f[1]}
    samlid=${f[2]}
    tamper=${f[3]}
    input=${f[4]}
    args=("${f[@]:5}")

    if ! "$X" "$input" :sign "${args[@]}" :to-xmq > "$name.xmq" 2> "$name.err"
    then
        result FAIL "$name: sign failed: $(cat "$name.err")"
        continue
    fi
    # Re-indent the signed xmq, its xml must still verify.
    "$X" "$name.xmq" :to-xmq --indent=2 > "$name.reindented.xmq"
    "$X" "$name.reindented.xmq" :to-xml > "$name.xml"
    sed "$tamper" "$name.xml" > "$name.tampered.xml"
    if cmp -s "$name.xml" "$name.tampered.xml"
    then
        result FAIL "$name: the tamper edit $tamper changes nothing"
    fi

    if [ -n "$HAVE_XMLSEC" ]
    then
        key=(--pubkey-pem pub.pem)
        grep -q X509Certificate "$name.xml" && key=(--trusted-pem cert.pem)
        a=${idattr%%:*}
        n=${idattr#*:}
        if xmlsec1 --verify --id-attr:"$a" "$n" "${key[@]}" "$name.xml" > "$name.xmlsec.txt" 2>&1
        then result SAME "$name: xmlsec1 verifies"
        else result FAIL "$name: xmlsec1 does not verify, see $OUT/$name.xmlsec.txt"
        fi
        if xmlsec1 --verify --id-attr:"$a" "$n" "${key[@]}" "$name.tampered.xml" > /dev/null 2>&1
        then result FAIL "$name: xmlsec1 verifies the tampered document"
        else result SAME "$name: xmlsec1 rejects the tampered document"
        fi
    else
        result SKIP "$name: xmlsec1 (not installed)"
    fi

    if [ -n "$samlid" ]
    then
        if [ -n "$HAVE_SAMLSIGN" ]
        then
            if samlsign -id "$samlid" -c "$OUT/cert.pem" -f "$OUT/$name.xml" > "$name.samlsign.txt" 2>&1
            then result SAME "$name: samlsign verifies"
            else result FAIL "$name: samlsign does not verify, see $OUT/$name.samlsign.txt"
            fi
            if samlsign -id "$samlid" -c "$OUT/cert.pem" -f "$OUT/$name.tampered.xml" > /dev/null 2>&1
            then result FAIL "$name: samlsign verifies the tampered document"
            else result SAME "$name: samlsign rejects the tampered document"
            fi
        else
            result SKIP "$name: samlsign (not installed)"
        fi
    fi

    # :verify with the same xpath and --id-attr.
    vargs=("${args[0]}" --cert=cert.pem)
    for x in "${args[@]}"
    do
        case "$x" in --id-attr=*) vargs+=("$x") ;; esac
    done
    xverify "verify_$name" ok "$name.xml" :verify "${vargs[@]}" :to-xml
    xverify "verify_$name.tampered" fail "$name.tampered.xml" :verify "${vargs[@]}" :to-xml
    xverify "verify_$name.xmq" ok "$name.reindented.xmq" :verify "${vargs[@]}" :to-xml

    if [ -n "$J" ]
    then
        "$J" "$input" :sign "${args[@]}" :to-xmq > "$name.java.xmq" 2>&1
        if cmp -s "$name.xmq" "$name.java.xmq"
        then result SAME "$name: C and Java sign the same"
        else result FAIL "$name: C and Java differ (diff $OUT/$name.xmq $OUT/$name.java.xmq)"
        fi
    fi
done

# The errors, the same messages and exit codes in C and Java.
ERRORS=(
"doc.xmq|:sign|//part|:to-xml"
"doc.xmq|:sign|//*|--key=key.pem|:to-xml"
"doc.xmq|:sign|count(//*)|--key=key.pem|:to-xml"
"doc.xmq|:sign|//b|--key=key.pem|:to-xml"
"doc.xmq|:sign|//part|--key=key.pem|--id-attr=x|:to-xml"
"doc.xmq|:sign|//part|--key=key.pem|--after=//c|:to-xml"
"doc.xmq|:sign|//part|--key=nokey.pem|:to-xml"
"doc.xmq|:sign|//part|--key=key.pem|--cert=key.pem|:to-xml"
"doc.xmq|:sign|//part|--key=key.pem|--cert=nocert.pem|:to-xml"
)
i=0
for e in "${ERRORS[@]}"
do
    i=$((i+1))
    IFS='|' read -ra a <<< "$e"
    "$X" "${a[@]}" > "error_$i.c" 2>&1
    rc=$?
    echo "rc=$rc" >> "error_$i.c"
    if [ "$rc" = "0" ]
    then
        result FAIL "error_$i: ${a[*]} did not fail"
        continue
    fi
    if [ -n "$J" ]
    then
        "$J" "${a[@]}" > "error_$i.j" 2>&1
        echo "rc=$?" >> "error_$i.j"
        if cmp -s "error_$i.c" "error_$i.j"
        then result SAME "error_$i: ${a[*]} fails the same in C and Java"
        else result FAIL "error_$i: ${a[*]} differs (diff $OUT/error_$i.c $OUT/error_$i.j)"
        fi
    else
        result SAME "error_$i: ${a[*]} fails"
    fi
done

# :verify on signatures of the other tools.
if [ -n "$HAVE_SAMLSIGN" ]
then
    "$X" saml.xmq :to-xml > saml.xml
    if samlsign -s -k "$OUT/key.pem" -c "$OUT/cert.pem" -f "$OUT/saml.xml" \
                -alg http://www.w3.org/2001/04/xmldsig-more#rsa-sha256 -dig http://www.w3.org/2001/04/xmlenc#sha256 \
                > samlsign_signed.xml 2> samlsign_signed.err
    then
        # samlsign puts newlines between the ds elements, they are signed.
        xverify verify_samlsign ok --trim=none samlsign_signed.xml :verify '/*' --cert=cert.pem :to-xml
        xverify verify_samlsign_trimmed fail samlsign_signed.xml :verify '/*' --cert=cert.pem :to-xml
        if grep -q 'may need xmq --trim=none' verify_samlsign_trimmed.c
        then result SAME "verify_samlsign_trimmed: the hint is printed"
        else result FAIL "verify_samlsign_trimmed: no hint about --trim=none (see $OUT/verify_samlsign_trimmed.c)"
        fi
    else
        result FAIL "samlsign cannot sign, see $OUT/samlsign_signed.err"
    fi
else
    result SKIP "verify_samlsign: samlsign (not installed)"
fi

A="//*[local-name()='Assertion']"
EXC='http://www.w3.org/2001/10/xml-exc-c14n#'
EC="<ec:InclusiveNamespaces xmlns:ec=\"$EXC\""
"$X" saml.xmq :sign "$A" --key=key.pem --cert=cert.pem --after="$A/*[local-name()='Issuer']" :to-xml > signed.xml
if [ -n "$HAVE_XMLSEC" ]
then
    # A template with an InclusiveNamespaces PrefixList in both c14n methods, signed by xmlsec1.
    sed -e 's#<ds:DigestValue>[^<]*</ds:DigestValue>#<ds:DigestValue></ds:DigestValue>#' \
        -e 's#<ds:SignatureValue>[^<]*</ds:SignatureValue>#<ds:SignatureValue></ds:SignatureValue>#' \
        -e "s|<ds:Transform Algorithm=\"$EXC\"/>|<ds:Transform Algorithm=\"$EXC\">$EC PrefixList=\"samlp\"/></ds:Transform>|" \
        -e "s|<ds:CanonicalizationMethod Algorithm=\"$EXC\"/>|<ds:CanonicalizationMethod Algorithm=\"$EXC\">$EC PrefixList=\"saml samlp\"/></ds:CanonicalizationMethod>|" \
        signed.xml > template.xml
    if [ "$(grep -o InclusiveNamespaces template.xml | wc -l | tr -d ' ')" != 2 ]
    then
        result FAIL "xmlsec1 template: the PrefixLists were not inserted, see $OUT/template.xml"
    elif xmlsec1 --sign --privkey-pem key.pem --id-attr:ID urn:oasis:names:tc:SAML:2.0:assertion:Assertion \
                 --output xmlsec_signed.xml template.xml > xmlsec_signed.err 2>&1
    then
        xverify verify_xmlsec ok xmlsec_signed.xml :verify "$A" --cert=cert.pem :to-xml
        sed 's/PrefixList="samlp"/PrefixList=""/' xmlsec_signed.xml > xmlsec_prefixes.xml
        xverify verify_xmlsec_prefixes fail xmlsec_prefixes.xml :verify "$A" --cert=cert.pem :to-xml
    else
        result FAIL "xmlsec1 cannot sign, see $OUT/xmlsec_signed.err"
    fi
else
    result SKIP "verify_xmlsec: xmlsec1 (not installed)"
fi

# A signature wrapping attack: the signed assertion is hidden in samlp:Extensions and a changed
# copy with the same ID and signature takes its place.
signed=$(cat signed.xml)
assertion=$(grep -o '<saml:Assertion .*</saml:Assertion>' signed.xml)
evil=${assertion/"fred@"/"admin@"}
# The parts before and after the assertion, not a ${signed/pattern/replacement}: bash 3.2 (macOS /bin/bash)
# keeps the quotes of a quoted replacement. wc -l pads the count with spaces on macOS.
before=${signed%%"$assertion"*}
after=${signed#*"$assertion"}
printf '%s<samlp:Extensions>%s</samlp:Extensions>%s%s\n' "$before" "$assertion" "$evil" "$after" > wrapped.xml
if [ "$(grep -o 'admin@' wrapped.xml | wc -l | tr -d ' ')" = 1 ] && [ "$(grep -o 'fred@' wrapped.xml | wc -l | tr -d ' ')" = 1 ]
then
    xverify verify_wrapped_any fail wrapped.xml :verify "$A" --cert=cert.pem :to-xml
    xverify verify_wrapped_child fail wrapped.xml :verify "/*/*[local-name()='Assertion']" --cert=cert.pem :to-xml
else
    result FAIL "wrapped.xml was not made, see $OUT/wrapped.xml"
fi

# The errors of :verify.
openssl req -x509 -newkey rsa:2048 -nodes -keyout other_key.pem -out other_cert.pem -days 3650 -subj "/CN=other" > /dev/null 2>&1
sed 's/xmldsig-more#rsa-sha256/xmldsig#rsa-sha1/' signed.xml > rsa_sha1.xml
sed 's/URI="#_a1"/URI="#_r1"/' signed.xml > other_uri.xml
sed 's#<ds:SignatureValue>#<ds:SignatureValue>!#' signed.xml > bad_base64.xml
"$X" saml.xmq :to-xml > unsigned.xml
xverify verify_other_cert fail signed.xml :verify "$A" --cert=other_cert.pem :to-xml
xverify verify_no_cert fail signed.xml :verify "$A" :to-xml
xverify verify_key_as_cert fail signed.xml :verify "$A" --cert=key.pem :to-xml
xverify verify_unsigned fail unsigned.xml :verify "$A" --cert=cert.pem :to-xml
xverify verify_rsa_sha1 fail rsa_sha1.xml :verify "$A" --cert=cert.pem :to-xml
xverify verify_other_uri fail other_uri.xml :verify "$A" --cert=cert.pem :to-xml
xverify verify_bad_base64 fail bad_base64.xml :verify "$A" --cert=cert.pem :to-xml
xverify verify_no_id fail signed.xml :verify "$A/*[local-name()='Subject']" --cert=cert.pem :to-xml

# The canonical xml of what is signed.
"$X" saml.xmq :select "$A" :to-xml --exclusive > c14n.txt
printf '<saml:Assertion xmlns:saml="urn:oasis:names:tc:SAML:2.0:assertion" ID="_a1" IssueInstant="2026-12-18T10:00:00Z" Version="2.0">' > c14n.expected
if head -c "$(wc -c < c14n.expected)" c14n.txt | cmp -s - c14n.expected
then result SAME "c14n: select and to-xml --exclusive"
else result FAIL "c14n: select and to-xml --exclusive (diff $OUT/c14n.txt $OUT/c14n.expected)"
fi

SKIPPED=$(grep -c '^SKIP' "$RESULTS")
if [ "$FAILED" != "0" ]
then
    printERROR "sign $FAILED of $NUM failed, see $RESULTS"
    exit 1
fi
printOK "sign $((NUM-SKIPPED)) of $NUM ($SKIPPED skipped)"

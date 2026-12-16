#!/bin/sh

if [ -z "$1" ]
then
    echo "Usage:"
    echo "fetch_and_build.sh libxml2      (only for the differential tests, make testdiff)"
    echo "fetch_and_build.sh libxslt      (only for the differential tests, make testdiff)"
    echo "fetch_and_build.sh rail         (the railroad diagrams of doc/xmq.tex, needs bison and flex)"
    echo "fetch_and_build.sh qt3tests     (the W3C XPath and XQuery test suite, for XPath 3.1)"
    echo "fetch_and_build.sh xslt30tests  (the W3C XSLT 3.0 test suite)"
    echo "fetch_and_build.sh qtspecs      (the F&O 3.1 function catalog, for scripts/generate_xml_xpath31_signatures.py)"
    echo "fetch_and_build.sh ucd          (the Unicode 15.1 data and DUCET, for the normalize and collation generators)"
    exit 0
fi

DIR=$(pwd)

# All cases operate in (and create files in) the directory containing this
# script, so if it was invoked from somewhere else (e.g.
# 'sh 3rdparty/fetch_and_build.sh ...' from the repo root), move there.
case "$(pwd)" in
  *) case "$0" in
       */*) SDIR=$(cd "$(dirname "$0")" 2>/dev/null && pwd)
          if [ -n "$SDIR" ] && [ "$SDIR" != "$DIR" ]
          then
              cd "$SDIR" || exit 1
              DIR=$(pwd)
          fi ;;
     esac ;;
esac

NPROC=2
if command -v nproc > /dev/null 2>&1
then
    NPROC=$(nproc)
fi

if [ "$1" = "libxml2" ]
then
    if [ ! -d libxml2 ]; then
        echo
        echo Fetching libxml2
        echo
        git clone https://github.com/libxmq/libxml2.git
    fi

    # ./.libs/libxml2.a
    cd libxml2
    if [ ! -f ./.libs/libxml2.a ]; then
        echo
        echo Building libxml2
        echo

        autoreconf -fi
        ./autogen.sh --enable-static=yes --with-zlib=no --with-lzma=no --with-python=no --with-http=no
        make -j${NPROC}
    fi
    cd ..
    exit 0
fi

if [ "$1" = "libxslt" ]
then
    if [ ! -d libxslt ]; then
        echo
        echo Fetching libxslt
        echo
        git clone https://github.com/libxmq/libxslt.git
    fi

    cd libxslt
    if [ ! -f ./libxslt/.libs/libxslt.a ]; then
        echo
        echo Building static libxslt
        echo

        # Do this autogen twice to workaround problem with ltmain.sh missing.
        autoreconf -fi
        ./autogen.sh --enable-static=yes --with-libxml-src=${DIR}/libxml2/ --with-python=no || true
        ./autogen.sh --enable-static=yes --with-libxml-src=${DIR}/libxml2/ --with-python=no
        make -j${NPROC}
    fi
    cd ..

    exit 0
fi

if [ "$1" = "rail" ]
then
    # The rail preprocessor of the rail LaTeX package (Rooijakkers/Barthelmann), not packaged
    # by Debian. Its rail.sty is the same as doc/rail.sty. The source is K&R C from 1998,
    # so it is built as gnu89: newer gcc versions reject its implicit int otherwise.
    if [ ! -d rail ]; then
        echo
        echo Fetching rail
        echo
        curl -sSfL -o rail.zip https://mirrors.ctan.org/support/rail.zip || exit 1
        unzip -q rail.zip || exit 1
        rm -f rail.zip
    fi

    cd rail
    if [ ! -x ./rail ] || [ ! -f ./rail.o ]; then
        echo
        echo Building rail
        echo
        make rail CFLAGS="-DYYDEBUG -O -std=gnu89 -w" || exit 1
    fi
    cd ..
    exit 0
fi

if [ "$1" = "qt3tests" ]
then
    # The W3C test suite of XPath and XQuery 1.0 to 3.1 (QT3), only test data, nothing to build.
    # The tests that apply to XPath 3.1 are selected by their dependencies (eg spec XP31+).
    if [ ! -d qt3tests ]; then
        echo
        echo Fetching qt3tests
        echo
        git clone --depth 1 https://github.com/w3c/qt3tests.git || exit 1
    fi
    exit 0
fi

if [ "$1" = "xslt30tests" ]
then
    # The W3C test suite of XSLT 3.0, only test data, nothing to build.
    if [ ! -d xslt30tests ]; then
        echo
        echo Fetching xslt30tests
        echo
        git clone --depth 1 https://github.com/w3c/xslt30-test.git xslt30tests || exit 1
    fi
    exit 0
fi

if [ "$1" = "qtspecs" ]
then
    # The function catalog of F&O 3.1 (the source of the specification), with the signatures
    # of the built-in functions, only data, nothing to build.
    if [ ! -f qtspecs/function-catalog.xml ]; then
        echo
        echo Fetching the F\&O 3.1 function catalog
        echo
        mkdir -p qtspecs
        curl -fsSL -o qtspecs/function-catalog.xml https://raw.githubusercontent.com/w3c/qtspecs/master/specifications/xpath-functions-31/src/function-catalog.xml || exit 1
    fi
    exit 0
fi

if [ "$1" = "ucd" ]
then
    # The Unicode Character Database 15.1.0 files of the normalization forms and of the
    # collation (DUCET allkeys.txt of UCA 15.1.0), and the conformance tests
    # NormalizationTest.txt and CollationTest_*_SHORT.txt, only data, nothing to build.
    mkdir -p ucd
    for f in UnicodeData.txt CompositionExclusions.txt NormalizationTest.txt PropList.txt
    do
        if [ ! -f ucd/$f ]; then
            echo Fetching $f
            curl -fsSL -o ucd/$f https://www.unicode.org/Public/15.1.0/ucd/$f || exit 1
        fi
    done
    if [ ! -f ucd/allkeys.txt ]; then
        echo Fetching allkeys.txt
        curl -fsSL -o ucd/allkeys.txt https://www.unicode.org/Public/UCA/15.1.0/allkeys.txt || exit 1
    fi
    if [ ! -f ucd/CollationTest_SHIFTED_SHORT.txt ]; then
        echo Fetching CollationTest.zip
        rm -rf ucd/collationtest
        mkdir -p ucd/collationtest
        curl -fsSL -o ucd/collationtest/CollationTest.zip https://www.unicode.org/Public/UCA/15.1.0/CollationTest.zip || exit 1
        (cd ucd/collationtest && unzip -q CollationTest.zip) || exit 1
        mv ucd/collationtest/CollationTest/CollationTest_SHIFTED_SHORT.txt ucd/collationtest/CollationTest/CollationTest_NON_IGNORABLE_SHORT.txt ucd/ || exit 1
        rm -rf ucd/collationtest
    fi
    exit 0
fi

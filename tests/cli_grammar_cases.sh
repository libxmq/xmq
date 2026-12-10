# Cases for tests/test_cli_grammar.sh: check "expected line" "expected tree" args...
# Print the actual values for new cases with: tests/test_cli_grammar.sh "" "" --print
check xmq\ -z\ :add-root\ gurka\ :to-json xmq\{option\(short=z\)command\(name=add-root\)\{arg=gurka\}command\(name=to-json\)\} -z :add-root gurka :to-json
check xmq\ --trim=none\ index.html\ :delete\ //script\ :select\ -c\ //a\[@x=1\]\ :to-html xmq\{option\(name=trim\ value=none\)arg=index.html\ command\(name=delete\)\{arg=\'//script\'\}command\(name=select\)\{option\(short=c\)arg=\'//a\[@x=1\]\'\}command\(name=to-html\)\} --trim=none index.html :delete //script :select -c //a\[@x=1\] :to-html
check xmq\ foo\ bar\ \"x\ \\\"y\" xmq\{arg=foo\ arg=bar\ arg=\'x\ \"y\'\} foo bar x\ \"y
check xmq\ pom.xml\ :to-json\ -p xmq\{arg=pom.xml\ command\(name=to-json\)\{option\(short=p\)\}\} pom.xml :to-json -p
check xmq\ :add\ h1=Welcome\ :add\ p=Howdy\ :to-xmq xmq\{command\(name=add\)\{arg=h1=Welcome\}command\(name=add\)\{arg=p=Howdy\}command\(name=to-xmq\)\} :add h1=Welcome :add p=Howdy :to-xmq
check xmq\ input.xmq\ :replace-entity\ id\ 4711\ :replace-entity\ color\ red\ :replace-entity\ welcome\ \"Welcome\ stranger\!\"\ :to-xmq\ --compact xmq\{arg=input.xmq\ command\(name=replace-entity\)\{arg=id\ arg=4711\}command\(name=replace-entity\)\{arg=color\ arg=red\}command\(name=replace-entity\)\{arg=welcome\ arg=\'Welcome\ stranger\!\'\}command\(name=to-xmq\)\{option\(name=compact\)\}\} input.xmq :replace-entity id 4711 :replace-entity color red :replace-entity welcome Welcome\ stranger\! :to-xmq --compact
check xmq\ input.xmq\ :replace\ /http/name=server\ :replace\ /http/port=44\ :to-xmq\ --compact xmq\{arg=input.xmq\ command\(name=replace\)\{arg=/http/name=server\}command\(name=replace\)\{arg=/http/port=44\}command\(name=to-xmq\)\{option\(name=compact\)\}\} input.xmq :replace /http/name=server :replace /http/port=44 :to-xmq --compact
check xmq\ in.xml\ :for-each\ /enter/test/name\ --shell=\"echo\ \$\{..\}=\\\"\$\{.\}\\\"\" xmq\{arg=in.xml\ command\(name=for-each\)\{arg=/enter/test/name\ option\(name=shell\ value=\'echo\ \$\{..\}=\"\$\{.\}\"\'\)\}\} in.xml :for-each /enter/test/name --shell=echo\ \$\{..\}=\"\$\{.\}\"
check xmq\ plumbing_products.html\ :select\ count\(//td\)\ :to-text xmq\{arg=plumbing_products.html\ command\(name=select\)\{arg=\'count\(//td\)\'\}command\(name=to-text\)\} plumbing_products.html :select count\(//td\) :to-text
check xmq\ foo.xml\ :select3\ //a\ :to-xml xmq\{arg=foo.xml\ command\(name=select3\)\{arg=\'//a\'\}command\(name=to-xml\)\} foo.xml :select3 //a :to-xml
check xmq\ foo.xml\ :replace3\ \"//a\[@x\ =\ 1\]\"\ \"new\ text\"\ --param=v=1\ :for-each3\ //b\ --shell=\"echo\ \$\{.\}\"\ :delete3\ //c\ :to-xml xmq\{arg=foo.xml\ command\(name=replace3\)\{arg=\'//a\[@x\ =\ 1\]\'arg=\'new\ text\'option\(name=param\ value=v=1\)\}command\(name=for-each3\)\{arg=\'//b\'option\(name=shell\ value=\'echo\ \$\{.\}\'\)\}command\(name=delete3\)\{arg=\'//c\'\}command\(name=to-xml\)\} foo.xml :replace3 //a\[@x\ =\ 1\] new\ text --param=v=1 :for-each3 //b --shell=echo\ \$\{.\} :delete3 //c :to-xml
check xmq\ ixml:data/csv\ tests/samples/plumbing_products.csv\ :xsl:data/table-to-web\ :to-html xmq\{arg=ixml:data/csv\ arg=tests/samples/plumbing_products.csv\ command\(name=xsl\ resource=data/table-to-web\)command\(name=to-html\)\} ixml:data/csv tests/samples/plumbing_products.csv :xsl:data/table-to-web :to-html
check xmq\ library/core/ixml.ixml\ library/core/ixml.ixml xmq\{arg=library/core/ixml.ixml\ arg=library/core/ixml.ixml\} library/core/ixml.ixml library/core/ixml.ixml
check xmq\ grammar.ixml xmq\{arg=grammar.ixml\} grammar.ixml
check xmq\ --lines\ --ixml-fail-silent\ grammar.ixml\ input.xmq xmq\{option\(name=lines\)option\(name=ixml-fail-silent\)arg=grammar.ixml\ arg=input.xmq\} --lines --ixml-fail-silent grammar.ixml input.xmq
check xmq\ --ixml=t.ixml\ -z xmq\{option\(name=ixml\ value=t.ixml\)option\(short=z\)\} --ixml=t.ixml -z
check xmq\ :load xmq\{command\(name=load\)\} :load
check xmq\ :load\ data.xml\ :to-xml xmq\{command\(name=load\)\{arg=data.xml\}command\(name=to-xml\)\} :load data.xml :to-xml
check xmq\ -i\ \"body\(name=1\)\{content=\'\'\'alfa\'\'\'\}\"\ :select\ //body/content xmq\{option\(short=i\ value=\"body\(name=1\)\{content=\'\'\'alfa\'\'\'\}\"\)command\(name=select\)\{arg=\'//body/content\'\}\} -i body\(name=1\)\{content=\'\'\'alfa\'\'\'\} :select //body/content
check $'xmq -i "alfa\nbeta"' xmq\{option\(short=i\ value=\(\'alfa\'\&#10\;\'beta\'\)\)\} -i $'alfa\nbeta'
check xmq\ -\ :to-xmq xmq\{arg=-\ command\(name=to-xmq\)\} - :to-xmq
check xmq\ :render-tex xmq\{command\(name=render-tex\)\} :render-tex
check xmq\ t.xmq\ :tokenize\ --type=debugtokens xmq\{arg=t.xmq\ command\(name=tokenize\)\{option\(name=type\ value=debugtokens\)\}\} t.xmq :tokenize --type=debugtokens
check xmq\ in.xml\ :transform\ --stringparam=\"title=Hello\ World\"\ cols.xslq\ :to-text xmq\{arg=in.xml\ command\(name=transform\)\{option\(name=stringparam\ value=\'title=Hello\ World\'\)arg=cols.xslq\}command\(name=to-text\)\} in.xml :transform --stringparam=title=Hello\ World cols.xslq :to-text
check xmq\ t.xmq\ :select\ -x\ --\ -x xmq\{arg=t.xmq\ command\(name=select\)\{option\(short=x\)arg=-x\}\} t.xmq :select -x -- -x
check xmq\ t.xmq\ :select\ --\ -x xmq\{arg=t.xmq\ command\(name=select\)\{arg=-x\}\} t.xmq :select -- -x
check xmq\ :help xmq\{command\(name=help\)\} :help
check xmq\ :help\ to-xml xmq\{command\(name=help\)\{arg=to-xml\}\} :help to-xml
check xmq\ --help xmq\{option\(name=help\)\} --help
check xmq\ -h xmq\{option\(short=h\)\} -h
check xmq\ t.xml\ :to-xml\ --add-decl\ -n xmq\{arg=t.xml\ command\(name=to-xml\)\{option\(name=add-decl\)option\(short=n\)\}\} t.xml :to-xml --add-decl -n
check xmq\ \"my\ file.xml\"\ :to-xmq xmq\{arg=\'my\ file.xml\'command\(name=to-xmq\)\} my\ file.xml :to-xmq
check xmq\ t.xml\ :save-to\ out.xmq xmq\{arg=t.xml\ command\(name=save-to\)\{arg=out.xmq\}\} t.xml :save-to out.xmq
check xmq\ t.xml\ :validate\ --silent\ schema.xsd xmq\{arg=t.xml\ command\(name=validate\)\{option\(name=silent\)arg=schema.xsd\}\} t.xml :validate --silent schema.xsd
check xmq\ t.xml\ :pa xmq\{arg=t.xml\ command\(name=pa\)\} t.xml :pa
check xmq\ t.xml\ :to-htmq\ --escape-non-7bit xmq\{arg=t.xml\ command\(name=to-htmq\)\{option\(name=escape-non-7bit\)\}\} t.xml :to-htmq --escape-non-7bit
check xmq\ t.xml\ --name=\ :to-xmq xmq\{arg=t.xml\ option\(name=name\ value\)command\(name=to-xmq\)\} t.xml --name= :to-xmq
check xmq\ \"back\\\\slash.xml\" xmq\{arg=back\\slash.xml\} back\\slash.xml
check xmq\ t.xml\ :select\ \"\" xmq\{arg=t.xml\ command\(name=select\)\{arg\}\} t.xml :select ''
check xmq\ t.xmq\ :select\ -s\ --gofast\ something xmq\{arg=t.xmq\ command\(name=select\)\{option\(short=s\)option\(name=gofast\)arg=something\}\} t.xmq :select -s --gofast something
check xmq\ -lx\ -l\ -lxx\ -zz\ -q\ t.xml\ :to-xml\ -co\ -x xmq\{option\(short=lx\)option\(short=l\)option\(short=lxx\)option\(short=zz\)option\(short=q\)arg=t.xml\ command\(name=to-xml\)\{option\(short=co\)option\(short=x\)\}\} -lx -l -lxx -zz -q t.xml :to-xml -co -x
check xmq\ t.xmq\ :replace-entity\ --a\ X\ --b\ Y\ --c xmq\{arg=t.xmq\ command\(name=replace-entity\)\{option\(name=a\)arg=X\ option\(name=b\)arg=Y\ option\(name=c\)\}\} t.xmq :replace-entity --a X --b Y --c
check xmq\ :check-library xmq\{command\(name=check-library\)\} :check-library
check xmq\ web/pre.htmq\ :replace-entity\ PRE\ --with-file=x.xml\ :to-html xmq\{arg=web/pre.htmq\ command\(name=replace-entity\)\{arg=PRE\ option\(name=with-file\ value=x.xml\)\}command\(name=to-html\)\} web/pre.htmq :replace-entity PRE --with-file=x.xml :to-html
check xmq\ t.htmq\ :replace-entity\ A\ --with-text-file=a.xml\ :replace-entity\ B\ 2024\ :render-html xmq\{arg=t.htmq\ command\(name=replace-entity\)\{arg=A\ option\(name=with-text-file\ value=a.xml\)\}command\(name=replace-entity\)\{arg=B\ arg=2024\}command\(name=render-html\)\} t.htmq :replace-entity A --with-text-file=a.xml :replace-entity B 2024 :render-html
check xmq\ README\ :to-text xmq\{arg=README\ command\(name=to-text\)\} README :to-text
check xmq\ data.xml\ :select\ delete\ :to-json xmq\{arg=data.xml\ command\(name=select\)\{arg=delete\}command\(name=to-json\)\} data.xml :select delete :to-json
check xmq\ data.xml\ :normalise\ :to-json xmq\{arg=data.xml\ command\(name=normalise\)command\(name=to-json\)\} data.xml :normalise :to-json
check xmq\ -z\ :add\ --\ :hello\ :to-xmq xmq\{option\(short=z\)command\(name=add\)\{arg=:hello\}command\(name=to-xmq\)\} -z :add -- :hello :to-xmq
check xmq\ data.xml\ :replace3\ //a\ --\ -42\ :to-xml xmq\{arg=data.xml\ command\(name=replace3\)\{arg=\'//a\'arg=-42\}command\(name=to-xml\)\} data.xml :replace3 //a -- -42 :to-xml
check xmq\ :parse\ --\ :filename\ :to-json xmq\{command\(name=parse\)\{arg=:filename\}command\(name=to-json\)\} :parse -- :filename :to-json
check xmq\ -i\ :x\ :to-xmq xmq\{option\(short=i\ value=:x\)command\(name=to-xmq\)\} -i :x :to-xmq
check xmq\ -i\ -x\ :to-xmq xmq\{option\(short=i\ value=-x\)command\(name=to-xmq\)\} -i -x :to-xmq
check xmq\ -i\ \"\"\ :to-xmq xmq\{option\(short=i\ value\)command\(name=to-xmq\)\} -i '' :to-xmq
check xmq\ :xsl:\"my\ lib/x\"\ :xsl:\"\" xmq\{command\(name=xsl\ resource=\'my\ lib/x\'\)command\(name=xsl\ resource\)\} :xsl:my\ lib/x :xsl:
check xmq\ t.xml\ :select\ \"\"\ --name=\ :to-xml xmq\{arg=t.xml\ command\(name=select\)\{arg\ option\(name=name\ value\)\}command\(name=to-xml\)\} t.xml :select '' --name= :to-xml
check xmq\ t.xml\ :select\ :x xmq\{arg=t.xml\ command\(name=select\)command\(name=x\)\} t.xml :select :x
check error:\ bad\ command\ :select\ x\,\ a\ command\ is\ :name\ or\ :name:resource\,\ write\ --\ before\ a\ value\ that\ starts\ with\ a\ colon '' t.xml :select\ x
check error:\ bad\ command\ :1x\,\ a\ command\ is\ :name\ or\ :name:resource\,\ write\ --\ before\ a\ value\ that\ starts\ with\ a\ colon '' t.xml :1x
check xmq\ t.xml\ :select:a:b xmq\{arg=t.xml\ command\(name=select\ resource=a:b\)\} t.xml :select:a:b
check error:\ bad\ option\ --=x\,\ an\ option\ is\ --name\ or\ --name=value\,\ write\ --\ before\ a\ value\ that\ starts\ with\ a\ minus '' t.xml --=x
check error:\ bad\ option\ --a\ b=c\,\ an\ option\ is\ --name\ or\ --name=value\,\ write\ --\ before\ a\ value\ that\ starts\ with\ a\ minus '' t.xml --a\ b=c
check xmq\ t.xml\ - xmq\{arg=t.xml\ arg=-\} t.xml -
check error:\ bad\ option\ -a.b\,\ a\ short\ option\ is\ -x\,\ write\ --\ before\ a\ value\ that\ starts\ with\ a\ minus '' t.xml -a.b
check error:\ -i\ must\ be\ followed\ by\ an\ argument '' t.xml -i
check error:\ --\ must\ be\ followed\ by\ an\ argument '' t.xml :select --
check xmq\ t.xml\ :select\ -1\ -p_x xmq\{arg=t.xml\ command\(name=select\)\{option\(short=1\)option\(short=p_x\)\}\} t.xml :select -1 -p_x
check xmq\ t.xml\ -ix\ --\ -- xmq\{arg=t.xml\ option\(short=ix\)arg=--\} t.xml -ix -- --
check xmq\ \"a\'b\"\ :to-xmq xmq\{arg=\"a\'b\"command\(name=to-xmq\)\} a\'b :to-xmq

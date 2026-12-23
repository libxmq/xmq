# Cases for tests/test_cli_plan.sh: plan "expected --show-cli output and rc" args...
# Print the actual values for new cases with: tests/test_cli_plan.sh "" "" --print
plan $'xmq {\n    command(name = parse)\n    {\n        arg = pom.xml\n    }\n    command(name = select)\n    {\n        arg = \'//a\'\n    }\n    command(name = to-json)\n    {\n        option(name = pretty)\n    }\n    command(name = print)\n}\nrc=0' pom.xml :select //a :to-json -p
plan $'xmq {\n    command(name = parse)\n    {\n        option(name  = trim\n               value = none)\n        option(name  = ixml\n               value = foo.ixml)\n        arg = foo.input\n    }\n    command(name = select)\n    {\n        arg = \'//a\'\n    }\n    command(name = to-json)\n    {\n        option(name = pretty)\n    }\n    command(name = print)\n}\nrc=0' --trim=none foo.ixml foo.input :select //a :to-json -p
plan $'xmq {\n    command(name = parse)\n    {\n        option(name  = ixml\n               value = ixml:data/csv)\n        arg = data.csv\n    }\n    command(name     = xsl\n            resource = data/table-to-web)\n    command(name = to-html)\n    command(name = print)\n}\nrc=0' :ixml:data/csv data.csv :xsl:data/table-to-web :to-html
plan $'xmq {\n    command(name = parse)\n    {\n        option(name  = content\n               value = a=2)\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' -i a=2
plan $'xmq {\n    command(name = parse)\n    {\n        arg = -\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' -
plan $'xmq {\n    command(name = parse)\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0'
plan $'xmq {\n    option(name = no-input)\n    command(name = parse)\n    command(name = add)\n    {\n        arg = x=1\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' -z :add x=1
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = to-json)\n    {\n        option(name = pretty)\n    }\n    command(name = save-to)\n    {\n        arg = out.json\n    }\n}\nrc=0' data.xml :to-json -p :save-to out.json
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = render-html)\n    command(name = browse)\n}\nrc=0' data.xml :browse
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = render-html)\n    command(name = browse)\n}\nrc=0' data.xml :br
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = to-html)\n    command(name = browse)\n}\nrc=0' data.xml :to-html :br
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = to-xmq)\n    command(name = page)\n}\nrc=0' data.xml :pa
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = for-each)\n    {\n        arg = \'//a\'\n        option(name  = shell\n               value = \'echo ${.}\')\n    }\n}\nrc=0' data.xml :for-each //a --shell=echo\ \$\{.\}
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = for-each)\n    {\n        arg = \'//a\'\n        option(name  = shell\n               value = x)\n    }\n    command(name = to-xml)\n    command(name = print)\n}\nrc=0' data.xml :for-each //a --shell=x :to-xml
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = no-output)\n}\nrc=0' data.xml :no-output
plan $'xmq {\n    command(name = help)\n}\nrc=0' :help
plan $'xmq {\n    command(name = help)\n    {\n        arg = select\n    }\n}\nrc=0' :help select
plan $'xmq {\n    command(name = list-library)\n}\nrc=0' :list-library
plan $'xmq {\n    command(name = describe-library)\n    {\n        arg = data/csv\n    }\n}\nrc=0' :describe-library data/csv
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = replace-entity)\n    {\n        arg = e\n        option(name  = with-file\n               value = f.xmq)\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' data.xml :replace-entity e --with-file=f.xmq
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = replace-entity)\n    {\n        option(name = with-file)\n        arg = e\n        arg = f.xmq\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' data.xml :replace-entity --with-file e f.xmq
plan $'xmq {\n    option(name = progress)\n    option(name = log-xmq)\n    command(name = parse)\n    {\n        option(name  = trim\n               value = none)\n        arg = data.xml\n    }\n    command(name = to-xml)\n    {\n        option(name = compact)\n        option(name = no-final-nl)\n        option(name = add-decl)\n    }\n    command(name = print)\n}\nrc=0' --progress --trim=none -lx data.xml :to-xml -c -n --add-decl
plan $'xmq {\n    command(name = parse)\n    {\n        option(name  = content\n               value = text)\n        option(name  = ixml\n               value = g.ixml)\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' g.ixml -i text
plan $'xmq {\n    command(name = parse)\n    {\n        option(name = no-merge)\n        option(name = xmq)\n        arg = data.xmq\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' --nomerge --htmq data.xmq
plan $'xmq {\n    command(name = parse)\n    {\n        option(name = ixml)\n        arg = data.ixml\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' --ixml data.ixml
plan $'xmq {\n    command(name = parse)\n    {\n        option(name  = ixml\n               value = g.ixml)\n        arg = data.txt\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' --ixml=g.ixml data.txt
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = select)\n    {\n        arg = -x\n    }\n    command(name = select)\n    {\n        arg = :x\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' data.xml :select -- -x :select -- :x
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = add)\n    {\n        arg = "a = \'x y\'"\n    }\n    command(name = add)\n    {\n        arg = \'b\n               c\'\n    }\n    command(name = select)\n    {\n        arg = \'//a[@x="<&>"]\'\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' data.xml :add a\ =\ \'x\ y\' :add $'b\nc' :select //a\[@x=\"\<\&\>\"\]
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = transform)\n    {\n        arg = s.xslq\n        option(name  = stringparam\n               value = t=Hello)\n    }\n    command(name = to-text)\n    command(name = print)\n}\nrc=0' data.xml :transform s.xslq t=Hello :to-text
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = select3)\n    {\n        arg = $v\n        option(name  = param\n               value = v=1)\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' data.xml :select3 \$v v:=1
plan $'xmq: unknown option --stringparam=t=Hello for :transform, a parameter is written NAME=VALUE, NAME:=VALUE or NAME@=FILE\nrc=1' data.xml :transform s.xslq --stringparam=t=Hello
plan $'xmq: unknown option --param=v=1 for :select3, a parameter is written NAME=VALUE, NAME:=VALUE or NAME@=FILE\nrc=1' data.xml :select3 \$v --param=v=1
plan $'xmq: no such file "no_such_file.xmq" for the parameter cfg\nrc=1' data.xml :transform s.xslq cfg@=no_such_file.xmq
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = select3)\n    {\n        arg = $c\n        option(name  = docparam\n               value = c=pom.xmq)\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' data.xml :select3 \$c c@=pom.xmq
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = replace3)\n    {\n        arg = \'//a\'\n        arg = x=1\n        option(name  = param\n               value = p:q=2)\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' data.xml :replace3 //a x=1 p:q:=2
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = transform)\n    {\n        arg = s.xslq\n        option(name  = stringparam\n               value = t=Hello)\n        option(name  = param\n               value = n=1+1)\n    }\n    command(name = to-text)\n    command(name = print)\n}\nrc=0' data.xml :transform s.xslq t=Hello n:=1+1 :to-text
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = transform)\n    {\n        arg = s.xslq\n        option(name  = stringparam\n               value = t=a=b)\n    }\n    command(name = to-text)\n    command(name = print)\n}\nrc=0' data.xml :transform s.xslq t=a=b :to-text
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name     = xsl\n            resource = lang/hilit-to-web)\n    {\n        option(name  = stringparam\n               value = title=x.c)\n        option(name  = stringparam\n               value = page=yes)\n    }\n    command(name = to-html)\n    command(name = print)\n}\nrc=0' data.xml :xsl:lang/hilit-to-web title=x.c page=yes :to-html
plan $'xmq: too many arguments for :transform: foo (a parameter is NAME=VALUE, NAME:=VALUE or NAME@=FILE)\nrc=1' data.xml :transform s.xslq foo
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = transform)\n    {\n        arg = t=1\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' data.xml :transform t=1
plan $'xmq {\n    option(name = check-cli)\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = to-xml)\n    command(name = print)\n}\nrc=0' --check-cli data.xml :to-xml
plan $'xmq: too many input files: //a, a command starts with a colon, eg :select\nrc=1' data.xml select //a
plan $'xmq: data.xml is not an ixml grammar (.ixml), only one input file can be given, a command starts with a colon, eg :to-json\nrc=1' data.xml to-json
plan $'xmq: too many input files: c\nrc=1' a b c
plan $'xmq: too many input files: c\nrc=1' a.ixml b c
plan $'xmq: unknown command :selec\nrc=1' data.xml :selec //a
plan $'xmq: unknown option -q for :to-json\nrc=1' data.xml :to-json -q
plan $'xmq: --trim=none must come before the first command\nrc=1' data.xml :to-json --trim=none
plan $'xmq: -lx must come before the first command\nrc=1' data.xml :to-json -lx
plan $'xmq: :select needs the argument xpath\nrc=1' data.xml :select
plan $'xmq: too many arguments for :select: b\nrc=1' data.xml :select a b
plan $'xmq: too many arguments for :select: to-xml, a command starts with a colon, eg :to-xml\nrc=1' data.xml :select a to-xml
plan $'xmq: :xsl needs a resource, eg :xsl:NAME\nrc=1' data.xml :xsl
plan $'xmq: :select takes no resource, got :select:x\nrc=1' data.xml :select:x //a
plan $'xmq: you can only use one to/render/tokenize command.\nrc=1' data.xml :to-json :to-xml
plan $'xmq: you can only use one print/save/pager/browse/noout command.\nrc=1' data.xml :print :print
plan $'xmq: :help reads no input\nrc=1' data.xml :help
plan $'xmq: :help must be the first command\nrc=1' :to-xml :help
plan $'xmq: :help must be the first command\nrc=1' :help :help
plan $'xmq: unknown option --bogus\nrc=1' --bogus data.xml
plan $'xmq: unknown option -q\nrc=1' -q data.xml
plan $'xmq: --trim needs a value, eg --trim=RULE\nrc=1' --trim data.xml
plan $'xmq: --lines=x takes no value\nrc=1' --lines=x data.xml
plan $'xmq: the content to parse is already given\nrc=1' -i a -i b
plan $'xmq: --pretty=x takes no value\nrc=1' data.xml :to-json --pretty=x
plan $'xmq: --type needs a value, eg --type=TYPE\nrc=1' data.xml :tokenize --type
plan $'xmq {\n    command(name = parse)\n    {\n        arg = a.xml\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' :parse a.xml
plan $'xmq {\n    command(name = parse)\n    {\n        option(name  = trim\n               value = none)\n        option(name = xml)\n        arg = a.xml\n    }\n    command(name = select)\n    {\n        arg = \'//a\'\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' :parse --trim=none --xml a.xml :select //a
plan $'xmq {\n    command(name = parse)\n    {\n        option(name  = content\n               value = a=1)\n    }\n    command(name = to-json)\n    command(name = print)\n}\nrc=0' :parse -i a=1 :to-json
plan $'xmq {\n    command(name = parse)\n    {\n        arg = -\n    }\n    command(name = to-json)\n    command(name = print)\n}\nrc=0' :parse - :to-json
plan $'xmq {\n    command(name = parse)\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' :parse
plan $'xmq {\n    command(name = parse)\n    {\n        arg = a.xml\n    }\n    command(name = parse)\n    {\n        option(name  = ixml\n               value = g.ixml)\n        arg = b.txt\n    }\n    command(name = to-json)\n    command(name = print)\n}\nrc=0' a.xml :parse --ixml=g.ixml b.txt :to-json
plan $'xmq {\n    command(name = parse)\n    {\n        option(name = lines)\n        arg = a.xmq\n    }\n    command(name = parse)\n    {\n        arg = b.xmq\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' --lines a.xmq :parse b.xmq
plan $'xmq {\n    command(name = parse)\n    {\n        option(name  = ixml\n               value = ixml:data/csv)\n        arg = a.csv\n    }\n    command(name = parse)\n    {\n        arg = b.xml\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' :ixml:data/csv a.csv :parse b.xml
plan $'xmq: --trim=none must come after :parse\nrc=1' --trim=none :parse a.xml
plan $'xmq: --lines can only be given to the first parse\nrc=1' a.xml :parse --lines b.xml
plan $'xmq: too many arguments for :parse: b.xml\nrc=1' :parse a.xml b.xml
plan $'xmq: :parse takes one input, a file, - or --content\nrc=1' :parse --content=x a.xml
plan $'xmq {\n    command(name = parse)\n    {\n        arg = a.xml\n    }\n    command(name = to-json)\n    {\n        option(name = pretty)\n    }\n    command(name = print)\n}\nrc=0' :parse a.xml :to-json -p
plan $'xmq: :tokenize tokenizes the first input, it cannot come after a second :parse\nrc=1' a.xml :parse b.xml :tokenize
plan $'xmq: unknown option --bogus for :parse\nrc=1' a.xml :parse b.xml --bogus
plan $'xmq: --progress must come before the first command\nrc=1' a.xml :parse b.xml --progress
plan $'xmq {\n    command(name = commands)\n    command(name = select)\n    {\n        arg = \'//command\'\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' :commands :select //command
plan $'xmq {\n    command(name = parse)\n    {\n        arg = a.xml\n    }\n    command(name = commands)\n    command(name = to-json)\n    command(name = print)\n}\nrc=0' a.xml :commands :to-json
plan $'xmq: --trim=none cannot be used with :commands\nrc=1' --trim=none :commands
plan $'xmq {\n    command(name = complete)\n    {\n        option(name  = line\n               value = \'xmq :to\')\n        option(name  = point\n               value = 10)\n    }\n}\nrc=0' :complete --line=xmq\ :to --point=10
plan $'xmq: :complete reads no input\nrc=1' a.xml :complete --line=x
plan $'xmq {\n    command(name = parse)\n    {\n        option(name  = content\n               value = a=1)\n    }\n    command(name = parse)\n    {\n        arg = b.xml\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' -i a=1 :parse b.xml
# A library grammar is the command :ixml:NAME (D140), the old first argument is an error.
plan $'xmq: a library grammar is a command, write :ixml:data/csv instead of ixml:data/csv\nrc=1' ixml:data/csv data.csv
plan $'xmq: a library grammar is a command, write :ixml:data/csv instead of ixml:data/csv\nrc=1' ixml:data/csv
plan $'xmq: :ixml:data/csv already gives the grammar, it takes no --ixml=g.ixml\nrc=1' :ixml:data/csv --ixml=g.ixml data.csv
plan $'xmq {\n    command(name = parse)\n    {\n        option(name  = ixml\n               value = ixml:data/csv)\n        option(name  = as\n               value = t)\n        arg = a.csv\n    }\n    command(name = parse)\n    {\n        option(name  = ixml\n               value = ixml:data/tsv)\n        arg = b.tsv\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' :ixml:data/csv --as=t a.csv :ixml:data/tsv b.tsv
plan $'xmq {\n    command(name = help)\n    {\n        arg = select\n    }\n}\nrc=0' data.xml :select //a -h :to-json
plan $'xmq {\n    command(name = help)\n    {\n        arg = generate-parser\n    }\n}\nrc=0' :generate-parser --help
plan $'xmq {\n    command(name = help)\n    {\n        arg = xsl\n    }\n}\nrc=0' data.xml :xsl:data/table-to-web -h
plan $'xmq {\n    command(name = parse)\n    {\n        arg = data.xml\n    }\n    command(name = select)\n    {\n        arg = -h\n    }\n    command(name = to-xmq)\n    command(name = print)\n}\nrc=0' data.xml :select -- -h

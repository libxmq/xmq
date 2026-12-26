/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

*/
package org.libxmq.imp;

import java.util.ArrayList;
import java.util.List;

import org.libxmq.XMQElement;
import org.libxmq.imp.xml.XmlDocument;

/**
 * Generate the command table of the xmq command line from the registry
 * src/main/internal_library/xmqcommands.xmq, as a C header (src/main/c/xmq-cli-commands.h)
 * or as the Java class XMQCliCommands. Both are committed, make generate_parsers
 * regenerates them.
 */
final class CliCommandsGenerator
{
    record Option(String name, String alias, String shortName, String value, boolean optional, String help) {}
    record Argument(String name, String type, boolean optional) {}
    /** An example command line, help says what it does, test is false when the test cannot run it. */
    record Example(String help, String command, boolean test) {}
    record Command(String name, String alias, String category, boolean inputNone, boolean resource,
                   boolean outputNone, String help, String text, List<Argument> arguments, List<Option> options,
                   List<Example> examples) {}

    final List<Option> global = new ArrayList<>();
    final List<Option> parse = new ArrayList<>();
    final List<Command> commands = new ArrayList<>();
    /** The registry as written, parsed by :commands. */
    String registry = "";

    static String attr(XMQElement e, String name)
    {
        if (e.attribute(name) == null) return null;
        return e.attributeValue(name);
    }

    static Option option(XMQElement e)
    {
        return new Option(attr(e, "name"), attr(e, "alias"), attr(e, "short"), attr(e, "value"),
                          "true".equals(attr(e, "optional")), attr(e, "help"));
    }

    static List<Option> options(XMQElement e)
    {
        List<Option> l = new ArrayList<>();
        for (XMQElement o : e.elements())
        {
            if (!o.name().equals("option")) throw new IllegalArgumentException("unexpected " + o.name() + " in " + e.name());
            l.add(option(o));
        }
        return l;
    }

    CliCommandsGenerator(XmlDocument doc)
    {
        for (XMQElement e : doc.rootElement().elements())
        {
            switch (e.name())
            {
            case "global" -> global.addAll(options(e));
            case "parse" -> parse.addAll(options(e));
            case "command" -> {
                List<Argument> args = new ArrayList<>();
                List<Option> opts = new ArrayList<>();
                List<Example> examples = new ArrayList<>();
                String text = null;
                for (XMQElement p : e.elements())
                {
                    if (p.name().equals("text")) text = p.textContent();
                    else if (p.name().equals("argument"))
                    {
                        args.add(new Argument(attr(p, "name"), attr(p, "type"), "true".equals(attr(p, "optional"))));
                    }
                    else if (p.name().equals("option")) opts.add(option(p));
                    else if (p.name().equals("example"))
                    {
                        examples.add(new Example(attr(p, "help"), p.textContent(), !"no".equals(attr(p, "test"))));
                    }
                    else throw new IllegalArgumentException("unexpected " + p.name() + " in command " + attr(e, "name"));
                }
                commands.add(new Command(attr(e, "name"), attr(e, "alias"), attr(e, "category"),
                                         "none".equals(attr(e, "input")), "required".equals(attr(e, "resource")),
                                         "none".equals(attr(e, "output")), attr(e, "help"), text, args, opts, examples));
            }
            default -> throw new IllegalArgumentException("unexpected " + e.name() + " in commands");
            }
        }
    }

    /** A C or Java string literal, or NULL / null. */
    static String lit(String s, boolean c)
    {
        if (s == null) return c ? "NULL" : "null";
        StringBuilder b = new StringBuilder("\"");
        for (char ch : s.toCharArray())
        {
            if (ch == '"' || ch == '\\') b.append('\\').append(ch);
            else if (ch == '\n') b.append("\\n");
            else if (ch == '\t') b.append("\\t");
            else if (ch == '?' && c && b.charAt(b.length() - 1) == '?') b.append("\\?"); // No trigraphs.
            else b.append(ch);
        }
        return b.append('"').toString();
    }

    /** A long text as one string literal per line, joined with + in Java. */
    static void lines(StringBuilder b, String text, boolean c, String indent)
    {
        String[] ls = text.split("\n", -1);
        for (int i = 0; i < ls.length; i++)
        {
            if (i == ls.length - 1 && ls[i].isEmpty()) break;
            boolean nl = i < ls.length - 1;
            if (i > 0) b.append('\n');
            b.append(indent).append(i > 0 && !c ? "+ " : "").append(lit(ls[i] + (nl ? "\n" : ""), c));
        }
    }

    static String ident(String s)
    {
        return s.replaceAll("[^A-Za-z0-9]", "_");
    }

    static void cOptions(StringBuilder b, String var, List<Option> opts)
    {
        if (opts.isEmpty()) return;
        b.append("static const XMQCliOptionDef ").append(var).append("[] = {\n");
        for (Option o : opts)
        {
            b.append("    { ").append(lit(o.name(), true)).append(", ").append(lit(o.alias(), true)).append(", ")
             .append(lit(o.shortName(), true)).append(", ").append(lit(o.value(), true)).append(", ")
             .append(o.optional()).append(", ").append(lit(o.help(), true)).append(" },\n");
        }
        b.append("};\n");
    }

    String generateC(String source)
    {
        StringBuilder b = new StringBuilder();
        b.append("/* Generated by xmqj :generate-cli-commands --c from ").append(source).append(", do not edit. */\n\n");
        b.append("#ifndef XMQ_CLI_COMMANDS_H\n#define XMQ_CLI_COMMANDS_H\n\n#include <stdbool.h>\n#include <stddef.h>\n\n");
        b.append("// An option: --name or --alias, -short, value is the name of the value (NULL if none),\n");
        b.append("// optional is true if the value can be left out.\n");
        b.append("typedef struct\n{\n    const char *name;\n    const char *alias;\n    const char *short_name;\n");
        b.append("    const char *value;\n    bool optional;\n    const char *help;\n} XMQCliOptionDef;\n\n");
        b.append("typedef struct\n{\n    const char *name;\n    const char *type;\n    bool optional;\n} XMQCliArgumentDef;\n\n");
        b.append("// An example command line, help says what it does, test is false when the test cannot run it.\n");
        b.append("typedef struct\n{\n    const char *help;\n    const char *command;\n    bool test;\n} XMQCliExampleDef;\n\n");
        b.append("// input_none: needs no document and must be the first command. resource: the command is\n");
        b.append("// :name:resource. output_none: nothing is printed after it unless asked for.\n");
        b.append("typedef struct\n{\n    const char *name;\n    const char *alias;\n    const char *category;\n");
        b.append("    bool input_none;\n    bool resource;\n    bool output_none;\n    const char *help;\n");
        b.append("    const char *text; // The full help, NULL if none.\n");
        b.append("    const XMQCliArgumentDef *arguments;\n    size_t num_arguments;\n");
        b.append("    const XMQCliOptionDef *options;\n    size_t num_options;\n");
        b.append("    const XMQCliExampleDef *examples;\n    size_t num_examples;\n} XMQCliCommandDef;\n\n");
        cOptions(b, "xmq_cli_global_options", global);
        b.append("#define XMQ_CLI_NUM_GLOBAL_OPTIONS ").append(global.size()).append("\n\n");
        cOptions(b, "xmq_cli_parse_options", parse);
        b.append("#define XMQ_CLI_NUM_PARSE_OPTIONS ").append(parse.size()).append("\n\n");
        for (Command c : commands)
        {
            if (!c.arguments().isEmpty())
            {
                b.append("static const XMQCliArgumentDef xmq_cli_args_").append(ident(c.name())).append("[] = {\n");
                for (Argument a : c.arguments())
                {
                    b.append("    { ").append(lit(a.name(), true)).append(", ").append(lit(a.type(), true)).append(", ")
                     .append(a.optional()).append(" },\n");
                }
                b.append("};\n");
            }
            cOptions(b, "xmq_cli_opts_" + ident(c.name()), c.options());
            if (!c.examples().isEmpty())
            {
                b.append("static const XMQCliExampleDef xmq_cli_examples_").append(ident(c.name())).append("[] = {\n");
                for (Example x : c.examples())
                {
                    b.append("    { ").append(lit(x.help(), true)).append(", ").append(lit(x.command(), true)).append(", ")
                     .append(x.test()).append(" },\n");
                }
                b.append("};\n");
            }
        }
        b.append("\nstatic const XMQCliCommandDef xmq_cli_commands[] = {\n");
        for (Command c : commands)
        {
            String id = ident(c.name());
            b.append("    { ").append(lit(c.name(), true)).append(", ").append(lit(c.alias(), true)).append(", ")
             .append(lit(c.category(), true)).append(", ").append(c.inputNone()).append(", ").append(c.resource())
             .append(", ").append(c.outputNone()).append(", ").append(lit(c.help(), true)).append(",\n      ")
             .append(lit(c.text(), true)).append(",\n      ")
             .append(c.arguments().isEmpty() ? "NULL" : "xmq_cli_args_" + id).append(", ").append(c.arguments().size())
             .append(", ").append(c.options().isEmpty() ? "NULL" : "xmq_cli_opts_" + id).append(", ")
             .append(c.options().size()).append(",\n      ")
             .append(c.examples().isEmpty() ? "NULL" : "xmq_cli_examples_" + id).append(", ")
             .append(c.examples().size()).append(" },\n");
        }
        b.append("};\n#define XMQ_CLI_NUM_COMMANDS ").append(commands.size()).append("\n\n");
        b.append("// The registry as written, the document of :commands.\n");
        b.append("static const char *xmq_cli_registry =\n");
        lines(b, registry, true, "    ");
        b.append(";\n\n#endif\n");
        return b.toString();
    }

    static void jOptions(StringBuilder b, List<Option> opts, String indent)
    {
        for (Option o : opts)
        {
            b.append(indent).append("new Option(").append(lit(o.name(), false)).append(", ").append(lit(o.alias(), false))
             .append(", ").append(lit(o.shortName(), false)).append(", ").append(lit(o.value(), false)).append(", ")
             .append(o.optional()).append(", ").append(lit(o.help(), false)).append("),\n");
        }
    }

    String generateJava(String source)
    {
        StringBuilder b = new StringBuilder();
        b.append("/* Generated by xmqj :generate-cli-commands --java from ").append(source).append(", do not edit. */\n\n");
        b.append("package org.libxmq.imp;\n\n");
        b.append("/** The commands and options of the xmq command line, like src/main/c/xmq-cli-commands.h. */\n");
        b.append("final class XMQCliCommands\n{\n");
        b.append("    private XMQCliCommands() {}\n\n");
        b.append("    /** --name or --alias, -shortName, value is the name of the value (null if none). */\n");
        b.append("    record Option(String name, String alias, String shortName, String value, boolean optional, String help) {}\n");
        b.append("    record Argument(String name, String type, boolean optional) {}\n");
        b.append("    /** An example command line, help says what it does, test is false when the test cannot run it. */\n");
        b.append("    record Example(String help, String command, boolean test) {}\n");
        b.append("    record Command(String name, String alias, String category, boolean inputNone, boolean resource,\n");
        b.append("                   boolean outputNone, String help, String text, Argument[] arguments, Option[] options,\n");
        b.append("                   Example[] examples) {}\n\n");
        b.append("    static final Option[] GLOBAL = {\n");
        jOptions(b, global, "        ");
        b.append("    };\n\n    static final Option[] PARSE = {\n");
        jOptions(b, parse, "        ");
        b.append("    };\n\n    static final Command[] COMMANDS = {\n");
        for (Command c : commands)
        {
            b.append("        new Command(").append(lit(c.name(), false)).append(", ").append(lit(c.alias(), false)).append(", ")
             .append(lit(c.category(), false)).append(", ").append(c.inputNone()).append(", ").append(c.resource())
             .append(", ").append(c.outputNone()).append(", ").append(lit(c.help(), false)).append(",\n");
            b.append("            ").append(lit(c.text(), false)).append(",\n");
            b.append("            new Argument[] {");
            for (Argument a : c.arguments())
            {
                b.append(" new Argument(").append(lit(a.name(), false)).append(", ").append(lit(a.type(), false))
                 .append(", ").append(a.optional()).append("),");
            }
            b.append(" },\n            new Option[] {\n");
            jOptions(b, c.options(), "                ");
            b.append("            },\n            new Example[] {\n");
            for (Example x : c.examples())
            {
                b.append("                new Example(").append(lit(x.help(), false)).append(", ")
                 .append(lit(x.command(), false)).append(", ").append(x.test()).append("),\n");
            }
            b.append("            }),\n");
        }
        b.append("    };\n\n    /** The registry as written, the document of :commands. */\n");
        b.append("    static final String REGISTRY =\n");
        lines(b, registry, false, "        ");
        b.append(";\n}\n");
        return b.toString();
    }
}

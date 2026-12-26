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
import org.libxmq.imp.XMQCliCommands.Command;
import org.libxmq.imp.XMQCliCommands.Option;

/**
 * Normalize the parsed command line into a plan with the command registry
 * XMQCliCommands (generated from src/main/internal_library/xmqcommands.xmq): the global
 * options, the implicit parse of the input (the options and arguments before the
 * first command) and the commands, with every option given its long name. This
 * must be identical to cli_build_plan in src/main/c/xmq-cli.c, including the
 * error messages.
 */
final class CliNormalize
{
    /** An option (name is the long name, value null if none) or an argument (value is the text). */
    record Part(boolean isArg, String name, String value)
    {
        /** The option as written, --name or --name=value, or the argument. */
        String string()
        {
            if (isArg) return value;
            return value == null ? "--" + name : "--" + name + "=" + value;
        }
    }

    static final class Cmd
    {
        final String name;
        String resource;
        final Command def; // null for the implicit parse.
        final List<Part> parts = new ArrayList<>();

        Cmd(String name, Command def)
        {
            this.name = name;
            this.def = def;
        }
    }

    static final class Bad extends Exception
    {
        private static final long serialVersionUID = 1L;

        Bad(String message)
        {
            super(message);
        }
    }

    final List<Part> globals = new ArrayList<>();
    final List<Cmd> cmds = new ArrayList<>();

    static Command findCommand(String name)
    {
        for (Command d : XMQCliCommands.COMMANDS)
        {
            if (d.name().equals(name) || name.equals(d.alias())) return d;
        }
        return null;
    }

    /** Find an option by its long name (or alias) or, when name is null, by its short name. */
    // The options of :parse --select, they can only be given to a later :parse.
    static boolean isSelectOption(String name)
    {
        return name.equals("select") || name.equals("replace") || name.equals("replace-content") ||
               name.equals("unwrap") || name.equals("on-error");
    }

    // Which select options a :parse got, to check that they fit together.
    static class SelectOptions
    {
        boolean select, replace, replace_content, unwrap, on_error;
        String other; // An option that cannot be used with --select, eg lines.
    }

    static void checkSelectOptions(SelectOptions sel, int num_inputs) throws Bad
    {
        if (!sel.select)
        {
            String o = sel.replace ? "--replace" : sel.replace_content ? "--replace-content" :
                       sel.unwrap ? "--unwrap" : sel.on_error ? "--on-error" : null;
            if (o != null) throw new Bad("xmq: " + o + " needs --select");
            return;
        }
        if (num_inputs > 0) throw new Bad("xmq: :parse --select parses the selected elements, it takes no file or --content");
        if (sel.replace && sel.replace_content) throw new Bad("xmq: give either --replace or --replace-content");
        if (sel.unwrap && !sel.replace_content) throw new Bad("xmq: --unwrap needs --replace-content");
        if (sel.other != null) throw new Bad("xmq: --" + sel.other + " cannot be used with --select");
    }

    static Option findOption(Option[] opts, String name, String shortName)
    {
        for (Option o : opts)
        {
            if (name != null && (o.name().equals(name) || name.equals(o.alias()))) return o;
            if (name == null && shortName.equals(o.shortName())) return o;
        }
        return null;
    }

    static boolean isGrammar(String s)
    {
        return s.length() > 5 && s.endsWith(".ixml");
    }

    /** :transform, :xsl:NAME and the XPath 3.1 commands take their parameters after their
        arguments: NAME=VALUE (a string), NAME:=VALUE (an XPath expression) and NAME@=FILE (the
        document in FILE). */
    static boolean takesNamedParams(Command def)
    {
        return switch (def.name())
        {
        case "transform", "xsl", "select3", "delete3", "replace3", "for-each3" -> true;
        default -> false;
        };
    }

    /** The length of the xml name, with an optional prefix, at the start of a, 0 if none. */
    static int paramNameLength(String a)
    {
        int i = 0;
        for (int part = 0; part < 2; part++)
        {
            if (i >= a.length() || !(isAsciiLetter(a.charAt(i)) || a.charAt(i) == '_')) return part == 0 ? 0 : i - 1;
            while (i < a.length())
            {
                char ch = a.charAt(i);
                if (!(isAsciiLetter(ch) || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.')) break;
                i++;
            }
            if (part == 0 && i + 1 < a.length() && a.charAt(i) == ':' &&
                (isAsciiLetter(a.charAt(i + 1)) || a.charAt(i + 1) == '_'))
            {
                i++;
            }
            else
            {
                break;
            }
        }
        return i;
    }

    /** The parameter a of the command def as an option: stringparam for NAME=VALUE, param for
        NAME:=VALUE and docparam for NAME@=FILE (an internal option, not in the registry). null if a
        is not a parameter. */
    static Part namedParam(Command def, String a) throws Bad
    {
        int n = paramNameLength(a);
        if (n == 0) return null;
        String name = a.substring(0, n);
        String rest = a.substring(n);
        if (rest.startsWith("=")) return new Part(false, "stringparam", a);
        if (rest.startsWith(":=")) return new Part(false, "param", name + rest.substring(1));
        if (rest.startsWith("@="))
        {
            String file = rest.substring(2);
            if (file.isEmpty() || !new java.io.File(file).isFile())
            {
                throw new Bad("xmq: no such file \"" + file + "\" for the parameter " + name);
            }
            return new Part(false, "docparam", name + rest.substring(1));
        }
        return null;
    }

    static boolean isAsciiLetter(char ch)
    {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
    }

    /** A hint when an argument is the name of a command, ie the old syntax without colon. */
    static String colonHint(String arg)
    {
        return findCommand(arg) != null ? ", a command starts with a colon, eg :" + arg : "";
    }

    static void checkValue(Option o, String shown, String value) throws Bad
    {
        if (o.value() != null && value == null && !o.optional())
        {
            throw new Bad("xmq: " + shown + " needs a value, eg --" + o.name() + "=" + o.value());
        }
        if (o.value() == null && value != null) throw new Bad("xmq: " + shown + " takes no value");
    }

    static String shown(String name, String shortName, String value)
    {
        if (name == null) return "-" + shortName;
        return value == null ? "--" + name : "--" + name + "=" + value;
    }

    static String attr(XMQElement e, String name)
    {
        if (e.attribute(name) == null) return null;
        return e.attributeValue(name);
    }

    static boolean categoryIs(Command d, String category)
    {
        return d != null && category.equals(d.category());
    }

    CliNormalize(XMQElement root) throws Bad
    {
        List<XMQElement> top = root.elements();
        int k = 0;

        // A command given -h or --help prints its help instead, the plan is :help COMMAND whatever
        // else the command line holds.
        for (XMQElement n : top)
        {
            if (!n.name().equals("command")) continue;
            Command d = findCommand(n.attributeValue("name"));
            if (d == null) continue;
            boolean help = false;
            for (XMQElement p : n.elements())
            {
                if (p.name().equals("arg")) continue;
                if ("help".equals(attr(p, "name")) || "h".equals(attr(p, "short"))) help = true;
            }
            if (!help) continue;
            // The global options before the first command are kept, eg --show-cli prints this plan.
            for (XMQElement g : top)
            {
                if (g.name().equals("command")) break;
                if (g.name().equals("arg")) continue;
                Option o = findOption(XMQCliCommands.GLOBAL, attr(g, "name"), attr(g, "short"));
                if (o != null) globals.add(new Part(false, o.name(), attr(g, "value")));
            }
            Cmd c = new Cmd("help", findCommand("help"));
            c.parts.add(new Part(true, null, d.name()));
            cmds.add(c);
            return;
        }

        // The options and arguments before the first command.
        Cmd parse = new Cmd("parse", null);
        List<String> args = new ArrayList<>();
        boolean has_content = false;
        boolean later_parse_seen = false;
        String first_parse_option = null; // The first parse option before the first command, as written.
        for (; k < top.size(); k++)
        {
            XMQElement n = top.get(k);
            if (n.name().equals("command")) break;
            if (n.name().equals("arg"))
            {
                args.add(n.textContent());
                continue;
            }
            String name = attr(n, "name"), short_name = attr(n, "short"), value = attr(n, "value");
            String shown = shown(name, short_name, value);
            Option o = findOption(XMQCliCommands.GLOBAL, name, short_name);
            if (o != null)
            {
                checkValue(o, shown, value);
                globals.add(new Part(false, o.name(), value));
                continue;
            }
            o = findOption(XMQCliCommands.PARSE, name, short_name);
            if (o == null) throw new Bad("xmq: unknown option " + shown);
            checkValue(o, shown, value);
            if (o.name().equals("content"))
            {
                if (has_content) throw new Bad("xmq: the content to parse is already given");
                has_content = true;
            }
            if (isSelectOption(o.name())) throw new Bad("xmq: " + shown + " can only be given to a later :parse");
            if (first_parse_option == null) first_parse_option = shown;
            parse.parts.add(new Part(false, o.name(), value));
        }

        Command first = k < top.size() ? findCommand(top.get(k).attributeValue("name")) : null;
        int first_k = k;

        if (first != null && first.inputNone())
        {
            if (!args.isEmpty() || !parse.parts.isEmpty()) throw new Bad("xmq: :" + first.name() + " reads no input");
        }
        else if (categoryIs(first, "parse") && args.isEmpty() && !has_content)
        {
            // The explicit :parse is the first parse, its options come after it.
            if (!parse.parts.isEmpty() && first.name().equals("commands"))
            {
                throw new Bad("xmq: " + first_parse_option + " cannot be used with :commands");
            }
            if (!parse.parts.isEmpty()) throw new Bad("xmq: " + first_parse_option + " must come after :" + first.name());
        }
        else
        {
            // The input file, or a grammar and the input file. With content (-i) only a grammar.
            // A library grammar is the command :ixml:NAME (D140), not an argument.
            for (String a : args)
            {
                if (a.startsWith("ixml:")) throw new Bad("xmq: a library grammar is a command, write :" + a + " instead of " + a);
            }
            int max = has_content ? 1 : 2;
            if (args.size() > max || (args.size() == max && !isGrammar(args.get(0))))
            {
                // The hint is for the first argument that is a command name.
                String hint = "";
                for (int i = 0; i < args.size() && hint.isEmpty(); i++) hint = colonHint(args.get(i));
                if (args.size() > max) throw new Bad("xmq: too many input files: " + args.get(max) + hint);
                throw new Bad("xmq: " + args.get(0) + " is not an ixml grammar (.ixml), only one input file can be given" + hint);
            }
            int file = 0;
            if (args.size() == max)
            {
                parse.parts.add(new Part(false, "ixml", args.get(0)));
                file = 1;
            }
            if (file < args.size()) parse.parts.add(new Part(true, null, args.get(file)));
            cmds.add(parse);
        }

        for (; k < top.size(); k++)
        {
            XMQElement n = top.get(k);
            String cname = n.attributeValue("name");
            String resource = attr(n, "resource");
            Command def = findCommand(cname);
            if (def == null) throw new Bad("xmq: unknown command :" + cname);
            if (def.inputNone() && k != first_k) throw new Bad("xmq: :" + def.name() + " must be the first command");
            if (def.resource() && resource == null)
            {
                throw new Bad("xmq: :" + def.name() + " needs a resource, eg :" + def.name() + ":NAME");
            }
            if (!def.resource() && resource != null)
            {
                throw new Bad("xmq: :" + def.name() + " takes no resource, got :" + cname + ":" + resource);
            }
            if (categoryIs(def, "tokenize") && later_parse_seen)
            {
                throw new Bad("xmq: :" + def.name() + " tokenizes the first input, it cannot come after a second :parse");
            }
            // :ixml:NAME is :parse --ixml=ixml:NAME (D140).
            String library_grammar = null;
            if (def.name().equals("ixml"))
            {
                library_grammar = "ixml:" + resource;
                def = findCommand("parse");
                resource = null;
            }
            boolean is_parse = def.name().equals("parse");
            // The options of :parse are the parse options.
            Option[] options = is_parse ? XMQCliCommands.PARSE : def.options();
            boolean later_parse = categoryIs(def, "parse") && !cmds.isEmpty();
            Cmd c = new Cmd(def.name(), def);
            c.resource = resource;
            if (library_grammar != null) c.parts.add(new Part(false, "ixml", library_grammar));
            cmds.add(c);
            int nargs = 0;
            int num_content = 0;
            SelectOptions sel = new SelectOptions();
            for (XMQElement p : n.elements())
            {
                if (p.name().equals("arg"))
                {
                    String a = p.textContent();
                    // After the arguments, NAME=VALUE NAME:=VALUE and NAME@=FILE are the parameters of
                    // :transform, :xsl:NAME and the XPath 3.1 commands.
                    if (nargs == def.arguments().length && takesNamedParams(def))
                    {
                        Part param = namedParam(def, a);
                        if (param != null)
                        {
                            c.parts.add(param);
                            continue;
                        }
                    }
                    if (nargs == def.arguments().length)
                    {
                        throw new Bad("xmq: too many arguments for :" + def.name() + ": " + a + colonHint(a) +
                                      (takesNamedParams(def) ? " (a parameter is NAME=VALUE, NAME:=VALUE or NAME@=FILE)" : ""));
                    }
                    nargs++;
                    c.parts.add(new Part(true, null, a));
                    continue;
                }
                String name = attr(p, "name"), short_name = attr(p, "short"), value = attr(p, "value");
                String shown = shown(name, short_name, value);
                Option o = findOption(options, name, short_name);
                if (o == null)
                {
                    if (findOption(XMQCliCommands.GLOBAL, name, short_name) != null ||
                        findOption(XMQCliCommands.PARSE, name, short_name) != null)
                    {
                        throw new Bad("xmq: " + shown + " must come before the first command");
                    }
                    // The parameters were --stringparam=NAME=VALUE and --param=NAME=VALUE (D154).
                    boolean old_param = name != null && takesNamedParams(def) && (name.equals("stringparam") || name.equals("param"));
                    throw new Bad("xmq: unknown option " + shown + " for :" + def.name() +
                                  (old_param ? ", a parameter is written NAME=VALUE, NAME:=VALUE or NAME@=FILE" : ""));
                }
                checkValue(o, shown, value);
                if (library_grammar != null && o.name().equals("ixml"))
                {
                    throw new Bad("xmq: :" + library_grammar + " already gives the grammar, it takes no " + shown);
                }
                if (is_parse && o.name().equals("content")) num_content++;
                if (is_parse && isSelectOption(o.name()))
                {
                    if (!later_parse) throw new Bad("xmq: " + shown + " can only be given to a later :parse");
                    switch (o.name())
                    {
                    case "select" -> sel.select = true;
                    case "replace" -> sel.replace = true;
                    case "replace-content" -> sel.replace_content = true;
                    case "unwrap" -> sel.unwrap = true;
                    default -> {
                        if (!value.equals("fail") && !value.equals("keep") && !value.equals("remove"))
                        {
                            throw new Bad("xmq: --on-error takes fail, keep or remove, got " + value);
                        }
                        sel.on_error = true;
                    }
                    }
                }
                if (is_parse && (o.name().equals("lines") || o.name().equals("ixml-engine") ||
                                 o.name().equals("complete") || o.name().equals("traceixml")))
                {
                    sel.other = o.name();
                }
                if (later_parse && o.name().equals("lines")) throw new Bad("xmq: --lines can only be given to the first parse");
                c.parts.add(new Part(false, o.name(), value));
            }
            if (is_parse) checkSelectOptions(sel, num_content + nargs);
            if (is_parse && num_content + nargs > 1) throw new Bad("xmq: :parse takes one input, a file, - or --content");
            if (later_parse) later_parse_seen = true;
            for (int a = nargs; a < def.arguments().length; a++)
            {
                if (!def.arguments()[a].optional())
                {
                    throw new Bad("xmq: :" + def.name() + " needs the argument " + def.arguments()[a].name());
                }
            }
        }

        if (first == null || !first.inputNone())
        {
            // Add to-xmq when there is no to/render/tokenize command and print when there is no
            // output command, unless a for-each or no-output makes the printing unnecessary.
            int to = -1, output = -1;
            boolean do_print = true;
            for (int i = 0; i < cmds.size(); i++)
            {
                Command d = cmds.get(i).def;
                if (d == null) continue;
                if (categoryIs(d, "to") || categoryIs(d, "render") || categoryIs(d, "tokenize"))
                {
                    if (to >= 0) throw new Bad("xmq: you can only use one to/render/tokenize command.");
                    to = i;
                    do_print = true;
                }
                if (d.outputNone()) do_print = false;
                if (categoryIs(d, "output"))
                {
                    if (output >= 0) throw new Bad("xmq: you can only use one print/save/pager/browse/noout command.");
                    output = i;
                }
            }
            if (to < 0 && do_print)
            {
                String name = output >= 0 && cmds.get(output).name.equals("browse") ? "render-html" : "to-xmq";
                cmds.add(output >= 0 ? output : cmds.size(), new Cmd(name, findCommand(name)));
                if (output >= 0) output++;
            }
            if (output < 0 && do_print) cmds.add(new Cmd("print", findCommand("print")));
        }
    }

    static void xmlEscape(StringBuilder b, String s)
    {
        for (char c : s.toCharArray())
        {
            switch (c)
            {
            case '<' -> b.append("&lt;");
            case '>' -> b.append("&gt;");
            case '&' -> b.append("&amp;");
            case '"' -> b.append("&quot;");
            case '\n' -> b.append("&#10;");
            case '\r' -> b.append("&#13;");
            case '\t' -> b.append("&#9;");
            default -> b.append(c);
            }
        }
    }

    static void xmlParts(StringBuilder b, List<Part> parts)
    {
        for (Part p : parts)
        {
            if (p.isArg())
            {
                b.append("<arg>");
                xmlEscape(b, p.value());
                b.append("</arg>");
                continue;
            }
            b.append("<option name=\"").append(p.name()).append('"');
            if (p.value() != null)
            {
                b.append(" value=\"");
                xmlEscape(b, p.value());
                b.append('"');
            }
            b.append("/>");
        }
    }

    /** The plan as xml, printed by --show-cli, like cli_plan_to_xml in xmq-cli.c. */
    String toXml()
    {
        StringBuilder b = new StringBuilder("<xmq>");
        for (Part g : globals)
        {
            if (!g.name().equals("show-cli")) xmlParts(b, List.of(g));
        }
        for (Cmd c : cmds)
        {
            b.append("<command name=\"").append(c.name).append('"');
            if (c.resource != null)
            {
                b.append(" resource=\"");
                xmlEscape(b, c.resource);
                b.append('"');
            }
            b.append('>');
            xmlParts(b, c.parts);
            b.append("</command>");
        }
        return b.append("</xmq>").toString();
    }

    boolean hasGlobal(String name)
    {
        for (Part g : globals)
        {
            if (g.name().equals(name)) return true;
        }
        return false;
    }
}

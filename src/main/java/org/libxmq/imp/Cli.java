/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;

import org.libxmq.OutputSettings;
import org.libxmq.ParseException;
import org.libxmq.XMQ;
import org.libxmq.XMQElement;
import org.libxmq.XMQNode;
import org.libxmq.imp.ixml.IXMLAnalyzer;
import org.libxmq.imp.ixml.earley.Earley;
import org.libxmq.imp.ixml.earley.EarleyTrace;
import org.libxmq.imp.xml.HtmlSave;
import org.libxmq.imp.xml.XPath;
import org.libxmq.imp.xml.XPathException;
import org.libxmq.imp.xml.XPathSettings;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlEntityRef;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.XMQNodeType;
import org.libxmq.imp.xml.XmlSave;
import org.libxmq.imp.xml.XmlText;
import org.libxmq.imp.xml.XmlTrim;

/**
 * The xmqj command line, parsed with the grammar library/xmq-utils/xmqcli.ixml
 * like the C command line.
 *
 * The arguments are joined into a single line (CliJoin), parsed by the
 * generated XMQCliParser and the tree is walked into the global settings and
 * a list of commands, which are then performed on the loaded document like
 * perform_command in xmq-cli.c.
 */
final class Cli
{
    /** Thrown to stop with an exit code, after printing an error message. */
    static final class Exit extends Exception
    {
        private static final long serialVersionUID = 1L;
        final int code;
        Exit(int code) { super(null, null, false, false); this.code = code; }
    }

    /** A command with its options and arguments, in the order given. */
    static final class Command
    {
        String name;
        final List<String[]> options = new ArrayList<>(); // {name, value or null}
        final List<String> args = new ArrayList<>();

        // Output settings of to/render commands.
        boolean compact, escape_tabs, escape_newlines, escape_non7bit, prefer_double_quotes, no_final_nl;
        boolean add_decl, render_raw, add_nl;
        int indent = 4;
        // The coloring, like the C XMQCliCommand use_color, bg_dark_mode, bg_forced
        // and truecolor. Copied from the environment, then changed by --bg=.
        boolean use_color, bg_dark_mode, bg_forced, truecolor;
        String theme_spec;        // --theme= or XMQ_THEME
        String use_id, use_class;  // --id= --class= of render-html
        boolean only_style;       // --onlystyle
        // --use-is= --use-es= --use-et= --use-cr= --use-nl= of the render commands.
        String use_is, use_es, use_et, use_cr, use_nl;
        String tokenize_type;
        Cli parse; // The settings of a later :parse.
        int with_file; // replace-entity --with-file (1) or --with-text-file (2)
        // transform: the compiled stylesheet and the --stringparam/--param values (xpath expressions).
        org.libxmq.imp.xml.libxslt1.Stylesheet xslt;
        final java.util.LinkedHashMap<String, String> xslt_params = new java.util.LinkedHashMap<>();
        // validate: the compiled xsd, its file name and --silent.
        Validate xsd;
        String xsd_name;
        boolean silent;
    }

    /** exit(code) called deep inside a library callback in the C version (the xsd messages). */
    static final class ExitNow extends RuntimeException
    {
        private static final long serialVersionUID = 1L;
        final int code;
        ExitNow(int code) { super(null, null, false, false); this.code = code; }
    }

    // Global settings.
    boolean trim_none, trim_heuristic, no_merge, lines, no_input, in_is_content;
    /** --ixml-fail-silent: a rejected ixml input gives an empty document. */
    boolean ixml_fail_silent;
    boolean check_cli;       // --check-cli, stop after the command line is checked and prepared.
    /** --default-element-namespace=URI, null when not given (D95, D96). */
    String default_element_namespace;
    /** An ixml input was rejected, the failure document was output and xmq exits with 1. */
    boolean ixml_failed;
    /** --traceixml=file: parse with the Earley parser and write a trace of the parse to the file. */
    String ixml_trace_file;
    /** --we-should-stop-using-yaml: no reminder comment before the to-yaml output. */
    boolean we_should_stop_using_yaml;
    String in_format;        // null = detect, else xmq xml html text
    String in;              // file name, "-" for stdin, or the content with -i
    String ixml_source;      // --ixml=grammar.ixml or a positional grammar
    org.libxmq.imp.ixml.earley.Grammar earley_grammar; // The Earley grammar for --traceixml, shared by the lines.
    // The Earley grammar of the recovery pass, shared by the lines.
    org.libxmq.imp.ixml.earley.Grammar recovery_grammar;
    final List<Command> commands = new ArrayList<>();
    boolean yaml_input;      // The input was loaded as yaml.
    String loaded_content;   // The content of the current document.
    byte[] input_bytes;      // The undecoded input file or stdin, null for -i content.

    static final String[] NOT_IMPLEMENTED = {
        "for-each", "statistics",
        "substitute-entity", "substitute-char-entities", "page", "pa", "browse", "br", "heu",
        "load", "xsl", "replace", "check-library", "refresh-library", "list-library", "describe-library",
    };

    /**
     * Run the command line.
     * @param args The command line arguments.
     * @return The exit code.
     */
    static int run(String[] args)
    {
        Cli cli = new Cli();
        try
        {
            cli.parse(args);
            if (cli.check_cli) return 0;
            cli.perform();
            return 0;
        }
        catch (Exit e)
        {
            return e.code;
        }
        catch (ExitNow e)
        {
            return e.code;
        }
    }

    static Exit fail(String message)
    {
        System.err.println(message);
        return new Exit(1);
    }

    // ------------------------------------------------------------ the tree

    void parse(String[] args) throws Exit
    {
        String line;
        try
        {
            line = CliJoin.join(args);
        }
        catch (CliJoin.BadArgument e)
        {
            throw fail("xmq: bad command line, " + e.getMessage() + "\nTry 'xmq --help' for more information");
        }
        XmlDocument tree;
        try
        {
            tree = XMQCliParser.parse(line);
        }
        catch (XMQCliParser.ParseError e)
        {
            StringBuilder b = new StringBuilder("xmq: bad command line, " + e.getMessage() + "\n");
            if (line.indexOf('\n') < 0 && line.length() < 200)
            {
                b.append(line).append('\n').append(" ".repeat(Math.max(0, e.col - 1))).append("^\n");
            }
            b.append("Try 'xmq --help' for more information");
            throw fail(b.toString());
        }
        CliNormalize plan;
        try
        {
            plan = new CliNormalize(tree.rootElement());
        }
        catch (CliNormalize.Bad e)
        {
            throw fail(e.getMessage());
        }
        if (plan.hasGlobal("show-cli"))
        {
            // Print the plan, it is loaded as xml content and printed with to-xmq, like C.
            in = plan.toXml();
            in_is_content = true;
            in_format = "xml";
            trim_none = true;
            command("to-xmq", null, List.of());
            command("print", null, List.of());
            return;
        }
        for (CliNormalize.Part g : plan.globals) globalOption(g.name(), g.value());
        for (int i = 0; i < plan.cmds.size(); i++)
        {
            CliNormalize.Cmd c = plan.cmds.get(i);
            if (!c.name.equals("parse"))
            {
                command(c.name, c.resource, c.parts);
                continue;
            }
            if (i == 0)
            {
                // The first parse, implicit or explicit, is the input.
                setupParse(c.parts);
                continue;
            }
            // A later :parse replaces the document, it has its own parse settings.
            Command pc = new Command();
            pc.name = "parse";
            pc.parse = new Cli();
            pc.parse.setupParse(c.parts);
            if (pc.parse.ixml_trace_file != null) throw fail("xmq: --traceixml in a later :parse is not implemented in xmqj yet");
            commands.add(pc);
        }
    }

    /** The input and the parse settings of a parse in the plan. */
    void setupParse(List<CliNormalize.Part> parts) throws Exit
    {
        for (CliNormalize.Part p : parts)
        {
            if (p.isArg()) in = p.value();
            else if (p.name().equals("content")) { in_is_content = true; in = p.value(); }
            else globalOption(p.name(), p.value());
        }
    }

    /** Parse the input of a later :parse, null when it could not be parsed. */
    XmlDocument parseNow() throws Exit
    {
        String content = readInput();
        IXMLAnalyzer ixml = null;
        if (ixml_source != null)
        {
            try
            {
                ixml = IXMLAnalyzer.compileParser(ixml_source);
            }
            catch (IllegalArgumentException e)
            {
                throw fail("xmq: the ixml grammar is not LL(*), xmqj can only use LL(*) grammars for now.\n" + e.getMessage());
            }
        }
        loaded_content = content;
        return load(content, source(), ixml);
    }

    /** The name of the input in messages. */
    String source()
    {
        return in == null || (!in_is_content && in.equals("-")) ? "stdin" : in_is_content ? "-i argument" : in;
    }

    // The value attribute, null if not present (an empty value is "").
    static String value(XMQElement e)
    {
        if (e.attribute("value") == null) return null;
        return e.attributeValue("value");
    }

    static String optionString(String name, String value)
    {
        return value == null ? "--" + name : "--" + name + "=" + value;
    }

    void globalOption(String name, String value) throws Exit
    {
        switch (name)
        {
        case "help" -> { Main.printHelp(); throw new Exit(0); }
        case "no-input" -> no_input = true;
        case "trim" -> {
            if ("none".equals(value)) trim_none = true;
            else if ("heuristic".equals(value)) { trim_none = false; trim_heuristic = true; }
            else throw fail("No such trim rule \"" + value + "\"!");
        }
        case "no-merge", "nomerge" -> no_merge = true;
        case "we-should-stop-using-yaml" -> we_should_stop_using_yaml = true;
        case "lines" -> lines = true;
        case "xmq", "htmq" -> in_format = "xmq";
        case "xml" -> in_format = "xml";
        case "html" -> in_format = "html";
        case "text" -> in_format = "text";
        case "ixml" -> {
            if (value == null) throw fail("xmq: --ixml as an input format is not implemented in xmqj yet");
            grammar(value);
        }
        case "json" -> in_format = "json";
        case "clines" -> in_format = "text"; // Like C, clines input is loaded as text.
        case "yaml" -> in_format = "yaml";
        case "root", "ixml-engine", "list-library", "xml-of-ixml" ->
            throw fail("xmq: the global option " + optionString(name, value) + " is not implemented in xmqj yet");
        // Logging and things that do not change the result.
        // default-collation is for the XPath 3.1 commands, which xmqj does not have.
        case "debug", "verbose", "trace", "log-xmq", "progress", "yes", "force-download", "default-collation",
             "ixml-all-parses" -> { }
        case "default-element-namespace" -> default_element_namespace = value == null ? "" : value;
        case "ixml-fail-silent" -> ixml_fail_silent = true;
        case "traceixml" -> {
            if (value == null) throw fail("xmq: --traceixml needs a file name, eg --traceixml=trace.xmq");
            ixml_trace_file = value;
        }
        case "check-cli" -> check_cli = true;
        case "version" -> { System.out.println("xmqj"); throw new Exit(0); }
        // Like the C version built without any XMQ_NO_... define.
        case "features" -> { System.out.println("xmq-printing json yaml xslt xsd ixml html"); throw new Exit(0); }
        default -> throw fail("xmq: unrecognized global option: '" + optionString(name, value)
                              + "'\nTry 'xmq --help' for more information");
        }
    }

    void grammar(String g) throws Exit
    {
        if (ixml_source != null) throw fail("You have already specified an ixml grammar!");
        if (g.startsWith("ixml:")) throw fail("xmq: library grammars (" + g + ") are not implemented in xmqj yet");
        try
        {
            ixml_source = Files.readString(Path.of(g), StandardCharsets.UTF_8);
        }
        catch (IOException e)
        {
            throw fail("xmq: " + g + ": No such file or directory");
        }
    }

    void command(String name, String resource, List<CliNormalize.Part> parts) throws Exit
    {
        Command c = new Command();
        c.name = name;
        c.use_color = env_use_color;
        c.bg_dark_mode = env_bg_dark_mode;
        c.bg_forced = env_bg_forced;
        c.truecolor = env_truecolor;
        c.theme_spec = System.getenv("XMQ_THEME");
        for (String n : NOT_IMPLEMENTED)
        {
            if (n.equals(c.name)) throw fail("xmq: the command " + c.name + " is not implemented in xmqj yet");
        }
        if (c.name.equals("to-json")) { c.compact = true; c.indent = 0; }
        if (c.name.equals("to-yaml")) c.indent = 2; // The default yaml output indentation.
        for (CliNormalize.Part p : parts)
        {
            if (c.name.equals("validate"))
            {
                // Like handle_option of the validate group in the C version.
                boolean is_option = !p.isArg();
                String arg = p.string();
                if (!validateArg(c, arg, is_option))
                {
                    if (is_option) System.out.print("xmq: option \"" + arg + "\" not available for command \"validate\"\n");
                    else System.out.print("xmq: bad argument \"" + arg + "\" for command \"validate\"\n");
                    throw new Exit(1);
                }
                continue;
            }
            if (!p.isArg()) commandOption(c, p.name(), p.value());
            else c.args.add(p.value());
        }
        if (c.name.equals("transform") && !c.args.isEmpty())
        {
            // Like C, the stylesheet is loaded and compiled when the command line is read.
            String f = c.args.get(0);
            if (!loadXslt(c, f)) throw fail("xmq: bad argument \"" + f + "\" for command \"transform\"");
        }
        commands.add(c);
    }

    static boolean isTo(String n)
    {
        return n.startsWith("to-") || n.startsWith("render-") || n.equals("tokenize");
    }

    void commandOption(Command c, String name, String value) throws Exit
    {
        c.options.add(new String[] { name, value });
        boolean to = isTo(c.name);
        boolean render = c.name.startsWith("render-");
        if (to && value == null)
        {
            switch (name)
            {
            case "compact" -> { c.compact = true; c.indent = 0; return; }
            case "pretty" -> { c.compact = false; c.indent = c.name.equals("to-json") || c.name.equals("to-yaml") ? 2 : 4; return; }
            case "no-final-nl" -> { c.no_final_nl = true; return; }
            default -> { }
            }
        }
        if ((c.name.equals("to-xmq") || c.name.equals("to-htmq") || render) && value == null)
        {
            switch (name)
            {
            case "escape-tabs" -> { c.escape_tabs = true; return; }
            case "escape-newlines" -> { c.escape_newlines = true; return; }
            case "escape-non-7bit" -> { c.escape_non7bit = true; return; }
            case "prefer-double-quotes" -> { c.prefer_double_quotes = true; return; }
            default -> { }
            }
        }
        if ((c.name.equals("to-xmq") || c.name.equals("to-htmq") || render) && name.equals("indent") && value != null)
        {
            if (!value.matches("[0-9]+")) throw fail("xmq: indent must be a positive integer");
            c.indent = Integer.parseInt(value);
            return;
        }
        if (c.name.equals("to-xml") && name.equals("add-decl") && value == null) { c.add_decl = true; return; }
        if (render)
        {
            if (name.equals("nostyle") && value == null) { c.render_raw = true; return; }
            if (name.equals("onlystyle") && value == null) { c.only_style = true; return; }
            if (value != null)
            {
                switch (name)
                {
                case "theme" -> { c.theme_spec = value; return; }
                case "class" -> { c.use_class = value; return; }
                case "id" -> { c.use_id = value; return; }
                case "use-is" -> { c.use_is = value; return; }
                case "use-es" -> { c.use_es = value; return; }
                case "use-et" -> { c.use_et = value; return; }
                case "use-cr" -> { c.use_cr = value; return; }
                case "use-nl" -> { c.use_nl = value; return; }
                default -> { }
                }
            }
            if (name.equals("bg") && value != null)
            {
                switch (value)
                {
                case "light" -> { c.use_color = true; c.bg_dark_mode = false; c.bg_forced = true; }
                case "dark" -> { c.use_color = true; c.bg_dark_mode = true; c.bg_forced = true; }
                case "mono" -> { c.use_color = false; c.bg_dark_mode = false; }
                default -> throw fail("xmq: unknown bg setting \"" + value + "\"");
                }
                return;
            }
        }
        if (c.name.equals("transform") && (name.equals("stringparam") || name.equals("param")) && value != null)
        {
            String arg = "--" + name + "=" + value;
            int eq = value.indexOf('=');
            if (eq < 0)
            {
                throw fail("Invalid: " + arg + "\nUsage: --stringparam=key=value");
            }
            String key = value.substring(0, eq);
            String val = value.substring(eq + 1);
            if (name.equals("stringparam"))
            {
                boolean sq = val.indexOf('\'') >= 0, dq = val.indexOf('"') >= 0;
                if (sq && dq)
                {
                    throw fail("Invalid: " + arg + "\nA string param cannot contain both single and double quotes.");
                }
                char q = sq ? '"' : '\'';
                val = q + val + q;
            }
            c.xslt_params.put(key, val);
            return;
        }
        if (c.name.equals("tokenize") && name.equals("type") && value != null)
        {
            // Like the C version, an unknown type is an error.
            switch (value)
            {
            case "terminal": case "html": case "tex": case "debugtokens": case "debugcontent":
                c.tokenize_type = value;
                return;
            }
            throw fail("No such tokenize " + optionString(name, value));
        }
        if (c.name.equals("quote-c") && name.equals("add-nl") && value == null) { c.add_nl = true; return; }
        if (c.name.equals("replace-entity") && value == null)
        {
            if (name.equals("with-file")) { c.with_file = 1; return; }
            if (name.equals("with-text-file")) { c.with_file = 2; return; }
        }
        throw fail("xmq: option \"" + optionString(name, value) + "\" not available for command \"" + c.name + "\"");
    }

    // ------------------------------------------------------------ performing

    // The command of a name, like cmd_from in xmq-cli.c, null when unknown.
    static String cmdFrom(String s)
    {
        if (s == null) return null;
        return switch (s)
        {
        case "add" -> "XMQ_CLI_CMD_ADD";
        case "add-root" -> "XMQ_CLI_CMD_ADD_ROOT";
        case "br" -> "XMQ_CLI_CMD_BROWSER";
        case "browse" -> "XMQ_CLI_CMD_BROWSER";
        case "delete" -> "XMQ_CLI_CMD_DELETE";
        case "delete-entity" -> "XMQ_CLI_CMD_DELETE_ENTITY";
        case "for-each" -> "XMQ_CLI_CMD_FOR_EACH";
        case "help" -> "XMQ_CLI_CMD_HELP";
        case "check-library" -> "XMQ_CLI_CMD_CHECK_LIBRARY";
        case "refresh-library" -> "XMQ_CLI_CMD_REFRESH_LIBRARY";
        case "list-library" -> "XMQ_CLI_CMD_LIST_LIBRARY";
        case "describe-library" -> "XMQ_CLI_CMD_DESCRIBE_LIBRARY";
        case "load" -> "XMQ_CLI_CMD_LOAD";
        case "parse" -> "XMQ_CLI_CMD_PARSE";
        case "no-output" -> "XMQ_CLI_CMD_NO_OUTPUT";
        case "pa" -> "XMQ_CLI_CMD_PAGER";
        case "page" -> "XMQ_CLI_CMD_PAGER";
        case "print" -> "XMQ_CLI_CMD_PRINT";
        case "render-html" -> "XMQ_CLI_CMD_RENDER_HTML";
        case "render-terminal" -> "XMQ_CLI_CMD_RENDER_TERMINAL";
        case "render-tex" -> "XMQ_CLI_CMD_RENDER_TEX";
        case "replace" -> "XMQ_CLI_CMD_REPLACE";
        case "replace-entity" -> "XMQ_CLI_CMD_REPLACE_ENTITY";
        case "save-to" -> "XMQ_CLI_CMD_SAVE_TO";
        case "select" -> "XMQ_CLI_CMD_SELECT";
        case "select3" -> "XMQ_CLI_CMD_SELECT3";
        case "delete3" -> "XMQ_CLI_CMD_DELETE3";
        case "replace3" -> "XMQ_CLI_CMD_REPLACE3";
        case "for-each3" -> "XMQ_CLI_CMD_FOR_EACH3";
        case "statistics" -> "XMQ_CLI_CMD_STATISTICS";
        case "substitute-char-entities" -> "XMQ_CLI_CMD_SUBSTITUTE_CHAR_ENTITIES";
        case "expand-entities" -> "XMQ_CLI_CMD_EXPAND_ENTITIES";
        case "substitute-entity" -> "XMQ_CLI_CMD_SUBSTITUTE_ENTITY";
        case "to-html" -> "XMQ_CLI_CMD_TO_HTML";
        case "to-htmq" -> "XMQ_CLI_CMD_TO_HTMQ";
        case "to-json" -> "XMQ_CLI_CMD_TO_JSON";
        case "to-yaml" -> "XMQ_CLI_CMD_TO_YAML";
        case "to-text" -> "XMQ_CLI_CMD_TO_TEXT";
        case "to-xml" -> "XMQ_CLI_CMD_TO_XML";
        case "to-xmq" -> "XMQ_CLI_CMD_TO_XMQ";
        case "to-clines" -> "XMQ_CLI_CMD_TO_CLINES";
        case "tokenize" -> "XMQ_CLI_CMD_TOKENIZE";
        case "transform" -> "XMQ_CLI_CMD_TRANSFORM";
        case "validate" -> "XMQ_CLI_CMD_VALIDATE";
        case "quote-c" -> "XMQ_CLI_CMD_QUOTE_C";
        case "unquote-c" -> "XMQ_CLI_CMD_UNQUOTE_C";
        case "heu" -> "XMQ_CLI_CMD_HEU";
        default -> null;
        };
    }

    // The help of one command, like print_command_help in xmq-cli.c.
    static String commandHelp(String cmd)
    {
        return switch (cmd)
        {
        case "XMQ_CLI_CMD_PARSE" ->
            "Usage: xmq :parse [options] <file>|-|--content=<text>\n"
            + "Parse the file, stdin (-) or the content, the result replaces the document. Without a\n"
            + "file or content stdin is parsed. The options are those before the first command, eg\n"
            + "--trim=none --xml --ixml=grammar.ixml, they apply to this parse only. --lines can only\n"
            + "be given to the first parse.\n"
            + "Example: xmq :parse --trim=none --xml page.xml :select //a\n";
        case "XMQ_CLI_CMD_LOAD" ->
            "Usage: xmq <input> :load <file>\n"
            + "       xmq <input> :load --alias=WORK <file>\n"
            + "Load a second document and store it under the alias. If no alias is given, then the first document is replaced.\n";
        case "XMQ_CLI_CMD_ADD" ->
            "Usage: xmq <input> :add <xmq>\n"
            + "Append the xmq to the DOM.\n";
        case "XMQ_CLI_CMD_ADD_ROOT" ->
            "Usage: xmq <input> :add-root <root-element-name>\n"
            + "Place a new root node below all existing nodes. Useful after a select.\n";
        case "XMQ_CLI_CMD_CHECK_LIBRARY" ->
            "Usage: xmq :check-library\n"
            + "List the library files (ixml grammars and xsl transforms) that refresh-library would\n"
            + "download: new on https://libxmq.org/library or changed there more recently. The files\n"
            + "are compared with the library xmq uses (see :refresh-library) using the sha256 and\n"
            + "modification time listed in https://libxmq.org/library/index.xmq\n";
        case "XMQ_CLI_CMD_REFRESH_LIBRARY" ->
            "Usage: xmq :refresh-library\n"
            + "Download the library files (ixml grammars and xsl transforms) that are new on\n"
            + "https://libxmq.org/library or changed there more recently, into ~/.local/share/xmq/library.\n"
            + "Files there are used before the library installed with xmq (share/xmq/library), so\n"
            + "after make install the library can be refreshed without reinstalling.\n";
        case "XMQ_CLI_CMD_LIST_LIBRARY" ->
            "Usage: xmq :list-library\n"
            + "List the ixml grammars and xsl transforms in the library on https://libxmq.org/library\n"
            + "(or the installed library index, if libxmq.org cannot be reached) with their versions:\n"
            + "  ixml:data/csv   v2abcd v1abc\n"
            + "A version is a major number and a minor letter, v2c is 2.3.0. ixml:data/csv is the\n"
            + "latest version, ixml:data/csv_v2 the latest 2.x and ixml:data/csv_v2c exactly 2c.\n"
            + "A published version only changes in its comments, for example:\n"
            + "  xmq ixml:data/csv data.csv :xsl:work/report_v2 :to-text\n"
            + "uses the latest csv grammar and the latest version 2 of the report.\n";
        case "XMQ_CLI_CMD_DESCRIBE_LIBRARY" ->
            "Usage: xmq :describe-library <ixml:name|xsl:name>\n"
            + "Print the description (the first comment) of a library grammar or transform and its\n"
            + "versions, for example: xmq :describe-library ixml:data/csv\n";
        case "XMQ_CLI_CMD_HELP" ->
            "Usage: xmq :help <command>\n"
            + "Print more detailed help about the command.\n";
        case "XMQ_CLI_CMD_HEU" ->
            "Usage: xmq <input.yml|input.json> :heu [:to-xmq :to-yaml ...]\n"
            + "Guess using a heuristic, names of unnamed elements (elements named _) by using the name of the parent:\n"
            + "an unnamed child of an element named for example 'branches' is renamed 'branch'\n"
            + "(steps -> step, branches -> branch, houses -> house, cities -> city)\n"
            + "and an unnamed root is named with the --root=<name>\n"
            + "option if given, or after the input file name if not.\n";
        case "XMQ_CLI_CMD_SELECT3" ->
            "Usage: xmq <input> :select3 <xpath> [options]\n"
            + "Select with an XPath 3.1 expression (select uses XPath 1.0), the context item is the\n"
            + "document. Not finished: paths, sequences, arithmetic, comparisons, ! || to, the\n"
            + "atomic types, cast, castable, instance of, treat, the xs: constructor functions,\n"
            + "for, let, some, every and if work, with the F&O 3.1 functions on sequences, strings\n"
            + "(with regex), numbers, math, aggregates, QNames, nodes, dates, times and\n"
            + "durations, and format-number, format-integer and format-date/time (English).\n"
            + "Inline functions, function references, maps, arrays, the lookup ? and the map,\n"
            + "array and higher order functions work. A map or an array in the result becomes\n"
            + "elements as when json is read (to-json prints it as json), a function is an error.\n"
            + "Parse-json, json-doc, json-to-xml, xml-to-json, serialize, doc, collection,\n"
            + "unparsed-text, parse-xml, the uri functions, the environment variables and\n"
            + "random-number-generator work; documents and texts are read from local files, the\n"
            + "static base URI is the current directory. Normalize-unicode works (NFC, NFD, NFKC\n"
            + "and NFKD), the collations are codepoint, html-ascii-case-insensitive and UCA (no\n"
            + "tailorings); transform and load-xquery-module give \"select3 does not implement ...\n"
            + "yet\".\n"
            + "Options:\n"
            + "  --param=NAME=VALUE        Bind $NAME to the XPath 3.1 expression VALUE.\n"
            + "  --stringparam=NAME=VALUE  Bind $NAME to the string VALUE.\n";
        case "XMQ_CLI_CMD_DELETE3" ->
            "Usage: xmq <input> :delete3 <xpath> [options]\n"
            + "Delete the nodes selected by the XPath 3.1 expression, like delete. The result must be\n"
            + "nodes; the document node is kept. The options and the evaluation are those of select3.\n"
            + "Options:\n"
            + "  --param=NAME=VALUE        Bind $NAME to the XPath 3.1 expression VALUE.\n"
            + "  --stringparam=NAME=VALUE  Bind $NAME to the string VALUE.\n";
        case "XMQ_CLI_CMD_REPLACE3" ->
            "Usage: xmq <input> :replace3 <xpath> <text> [options]\n"
            + "Replace the content of every node selected by the XPath 3.1 expression with the text, eg\n"
            + "  xmq pom.xml :replace3 '//dependency[artifactId = \"junit\"]/version' 4.13 :to-xml\n"
            + "The result must be nodes. The options and the evaluation are those of select3.\n"
            + "Options:\n"
            + "  --param=NAME=VALUE        Bind $NAME to the XPath 3.1 expression VALUE.\n"
            + "  --stringparam=NAME=VALUE  Bind $NAME to the string VALUE.\n";
        case "XMQ_CLI_CMD_FOR_EACH3" ->
            "Usage: xmq <input> :for-each3 <xpath> --shell=<command> [options]\n"
            + "Run the command for each node selected by the XPath 3.1 expression, in the order of the\n"
            + "result, like for-each. The result must be nodes. The options and the evaluation are\n"
            + "those of select3.\n"
            + "Options:\n"
            + "  --param=NAME=VALUE        Bind $NAME to the XPath 3.1 expression VALUE.\n"
            + "  --stringparam=NAME=VALUE  Bind $NAME to the string VALUE.\n";
        case "XMQ_CLI_CMD_DELETE" ->
            "Usage: xmq <input> :delete <xpath>\n"
            + "Delete all nodes matching xpath.\n";
        case "XMQ_CLI_CMD_VALIDATE" ->
            "Usage: xmq <input> :validate <xsd>\n"
            + "Validate document against the supplied xsd. Exit with error if validation fails.\n";
        case "XMQ_CLI_CMD_NO_OUTPUT" ->
            "Usage: xmq <input> :no-output\n"
            + "Do not print any output, can be used after for example :validate.\n";
        case "XMQ_CLI_CMD_BROWSER" ->
            "Usage: xmq <input> :browse\n"
            + "       xmq <input> :br\n"
            + "Render the document as html and open it in the default web browser.\n";
        case "XMQ_CLI_CMD_PAGER" ->
            "Usage: xmq <input> :page\n"
            + "       xmq <input> :pa\n"
            + "Render the document for the terminal and show it in the built-in pager. The output\n"
            + "must be a terminal. Keys: q or esc quits, space/pagedown and pageup page, the arrow\n"
            + "keys and enter move a line, < and > jump to the start and the end.\n";
        case "XMQ_CLI_CMD_PRINT" ->
            "Usage: xmq <input> :to-xml :print\n"
            + "Print the output of the previous to/render/tokenize command on stdout. This is what\n"
            + "happens when no output command is given.\n";
        case "XMQ_CLI_CMD_SAVE_TO" ->
            "Usage: xmq <input> :to-xml :save-to <file>\n"
            + "Write the output of the previous to/render/tokenize command to the file.\n";
        case "XMQ_CLI_CMD_DELETE_ENTITY" ->
            "Usage: xmq <input> :delete-entity <name>\n"
            + "Delete the entity, its declaration and its references.\n";
        case "XMQ_CLI_CMD_REPLACE" ->
            "Usage: xmq <input> :replace <xpath>=<text>\n"
            + "Replace the content of the nodes matching xpath with the text, eg\n"
            + "  xmq pom.xml :replace '//version=1.2' :to-xml\n";
        case "XMQ_CLI_CMD_REPLACE_ENTITY" ->
            "Usage: xmq <input> :replace-entity <name> <xmq>\n"
            + "       xmq <input> :replace-entity --with-file <name> <file>\n"
            + "       xmq <input> :replace-entity --with-text-file <name> <file>\n"
            + "Replace the references to the entity with the xmq content, or with the parsed content of\n"
            + "the file (xmq, xml, html, json...), or with the content of the file as text.\n";
        case "XMQ_CLI_CMD_SUBSTITUTE_ENTITY" ->
            "Usage: xmq <input> :substitute-entity <name>\n"
            + "Expand the references to the entity declared in the doctype with its replacement text,\n"
            + "parsed as content, also inside attribute values.\n";
        case "XMQ_CLI_CMD_EXPAND_ENTITIES" ->
            "Usage: xmq <input> :expand-entities\n"
            + "Expand the references to all entities declared in the doctype, like substitute-entity.\n"
            + "Character references, undeclared and external entities are kept.\n";
        case "XMQ_CLI_CMD_SUBSTITUTE_CHAR_ENTITIES" ->
            "Usage: xmq <input> :substitute-char-entities\n"
            + "Replace the character references (&#65; and &#x41;) with the characters.\n";
        case "XMQ_CLI_CMD_SELECT" ->
            "Usage: xmq <input> :select <xpath>\n"
            + "Keep only the nodes matching the XPath 1.0 expression, in document order. A selected\n"
            + "document node keeps its children.\n";
        case "XMQ_CLI_CMD_FOR_EACH" ->
            "Usage: xmq <input> :for-each <xpath> --shell=<command>\n"
            + "Run the command with /bin/sh for each node matching xpath. In the command ${.} is the\n"
            + "text of the node, ${..} its name and ${name} the text of its child element name, eg\n"
            + "  xmq pom.xml :for-each //dependency --shell='echo ${artifactId} ${version}'\n";
        case "XMQ_CLI_CMD_STATISTICS" ->
            "Usage: xmq <input> :statistics\n"
            + "Print statistics about the document: the size of the source, the number of elements and\n"
            + "text nodes and their sizes.\n";
        case "XMQ_CLI_CMD_TOKENIZE" ->
            "Usage: xmq <input> :tokenize --type=terminal|html|tex|debugtokens|debugcontent\n"
            + "Print the tokens of the xmq input, without building a document: colored for the\n"
            + "terminal, as html or tex markup, or one token per line for debugging.\n";
        case "XMQ_CLI_CMD_TRANSFORM" ->
            "Usage: xmq <input> :transform <file.xslq|file.xslt|xsl:name> [options]\n"
            + "Transform the document with the xsl transform (XSLT 1.0), a file or a library\n"
            + "transform, eg :xsl:data/table-to-web.\n"
            + "Options:\n"
            + "  --param=NAME=VALUE        Set the parameter to the XPath expression VALUE.\n"
            + "  --stringparam=NAME=VALUE  Set the parameter to the string VALUE.\n";
        case "XMQ_CLI_CMD_QUOTE_C" ->
            "Usage: xmq <input> :quote-c [--add-nl]\n"
            + "Replace the document with its text content quoted as a C string literal.\n"
            + "--add-nl adds a newline after the literal.\n";
        case "XMQ_CLI_CMD_UNQUOTE_C" ->
            "Usage: xmq <input> :unquote-c\n"
            + "Replace the document, whose text content is a quoted C string literal, with the\n"
            + "unquoted string.\n";
        case "XMQ_CLI_CMD_TO_XMQ" ->
            "Usage: xmq <input> :to-xmq [options]\n"
            + "Print the document as xmq. This is the default when no to/render command is given.\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n"
            + "  --indent=NUM        Indent with NUM spaces.\n"
            + "  --escape-newlines   Escape newlines inside quotes.\n"
            + "  --escape-tabs       Escape tabs.\n"
            + "  --escape-non-7bit   Escape all characters that are not 7 bit ascii.\n"
            + "  --prefer-double-quotes  Use double quotes where possible.\n";
        case "XMQ_CLI_CMD_TO_HTMQ" ->
            "Usage: xmq <input> :to-htmq [options]\n"
            + "Print the document as htmq.\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n"
            + "  --indent=NUM        Indent with NUM spaces.\n"
            + "  --escape-newlines   Escape newlines inside quotes.\n"
            + "  --escape-tabs       Escape tabs.\n"
            + "  --escape-non-7bit   Escape all characters that are not 7 bit ascii.\n"
            + "  --prefer-double-quotes  Use double quotes where possible.\n";
        case "XMQ_CLI_CMD_TO_XML" ->
            "Usage: xmq <input> :to-xml [options]\n"
            + "Print the document as xml.\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n"
            + "  --add-decl          Start with the <?xml ...?> declaration.\n";
        case "XMQ_CLI_CMD_TO_HTML" ->
            "Usage: xmq <input> :to-html [options]\n"
            + "Print the document as html, compact unless --pretty is given.\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n";
        case "XMQ_CLI_CMD_TO_JSON" ->
            "Usage: xmq <input> :to-json [options]\n"
            + "Print the document as json, compact unless --pretty is given.\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n";
        case "XMQ_CLI_CMD_TO_YAML" ->
            "Usage: xmq <input> :to-yaml [options]\n"
            + "Print the document as yaml, starting with the comment # we should stop using yaml\n"
            + "unless the global option --we-should-stop-using-yaml is given.\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n"
            + "  --indent=NUM        Indent with NUM spaces.\n"
            + "  --escape-newlines   Escape newlines inside quotes.\n"
            + "  --escape-tabs       Escape tabs.\n"
            + "  --escape-non-7bit   Escape all characters that are not 7 bit ascii.\n"
            + "  --prefer-double-quotes  Use double quotes where possible.\n";
        case "XMQ_CLI_CMD_TO_TEXT" ->
            "Usage: xmq <input> :to-text [options]\n"
            + "Print the text content of the document.\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n";
        case "XMQ_CLI_CMD_TO_CLINES" ->
            "Usage: xmq <input> :to-clines [options]\n"
            + "Print the document as clines, one path=value per line, eg /r/a=\"1\".\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n";
        case "XMQ_CLI_CMD_RENDER_TERMINAL" ->
            "Usage: xmq <input> :render-terminal [options]\n"
            + "Render the document as colored xmq for the terminal. This is the default when the\n"
            + "output is a terminal.\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n"
            + "  --indent=NUM        Indent with NUM spaces.\n"
            + "  --escape-newlines   Escape newlines inside quotes.\n"
            + "  --escape-tabs       Escape tabs.\n"
            + "  --escape-non-7bit   Escape all characters that are not 7 bit ascii.\n"
            + "  --prefer-double-quotes  Use double quotes where possible.\n"
            + "  --theme=light|dark|SPEC  Use a light, dark or custom theme.\n"
            + "  --bg=light|dark|mono     Force the background color, mono turns off the colors.\n"
            + "  --class=NAME --id=NAME   (render-html) The css class and the id of the rendered element.\n"
            + "  --nostyle                Leave out the style (css or latex preamble).\n"
            + "  --onlystyle              Print only the style.\n"
            + "  --use-cr= --use-es= --use-et= --use-is= --use-nl=  The strings that show a carriage\n"
            + "                           return, an explicit space, a tab, an indentation space and a newline.\n";
        case "XMQ_CLI_CMD_RENDER_HTML" ->
            "Usage: xmq <input> :render-html [options]\n"
            + "Render the document as colored xmq in a html page with css for a light and a dark theme.\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n"
            + "  --indent=NUM        Indent with NUM spaces.\n"
            + "  --escape-newlines   Escape newlines inside quotes.\n"
            + "  --escape-tabs       Escape tabs.\n"
            + "  --escape-non-7bit   Escape all characters that are not 7 bit ascii.\n"
            + "  --prefer-double-quotes  Use double quotes where possible.\n"
            + "  --theme=light|dark|SPEC  Use a light, dark or custom theme.\n"
            + "  --bg=light|dark|mono     Force the background color, mono turns off the colors.\n"
            + "  --class=NAME --id=NAME   (render-html) The css class and the id of the rendered element.\n"
            + "  --nostyle                Leave out the style (css or latex preamble).\n"
            + "  --onlystyle              Print only the style.\n"
            + "  --use-cr= --use-es= --use-et= --use-is= --use-nl=  The strings that show a carriage\n"
            + "                           return, an explicit space, a tab, an indentation space and a newline.\n";
        case "XMQ_CLI_CMD_RENDER_TEX" ->
            "Usage: xmq <input> :render-tex [options]\n"
            + "Render the document as colored xmq in a LaTeX document.\n"
            + "Options:\n"
            + "  -p --pretty         Pretty print.\n"
            + "  -c --compact        Print on a single line.\n"
            + "  -n --no-final-nl    Do not end the output with a newline.\n"
            + "  --indent=NUM        Indent with NUM spaces.\n"
            + "  --escape-newlines   Escape newlines inside quotes.\n"
            + "  --escape-tabs       Escape tabs.\n"
            + "  --escape-non-7bit   Escape all characters that are not 7 bit ascii.\n"
            + "  --prefer-double-quotes  Use double quotes where possible.\n"
            + "  --theme=light|dark|SPEC  Use a light, dark or custom theme.\n"
            + "  --bg=light|dark|mono     Force the background color, mono turns off the colors.\n"
            + "  --class=NAME --id=NAME   (render-html) The css class and the id of the rendered element.\n"
            + "  --nostyle                Leave out the style (css or latex preamble).\n"
            + "  --onlystyle              Print only the style.\n"
            + "  --use-cr= --use-es= --use-et= --use-is= --use-nl=  The strings that show a carriage\n"
            + "                           return, an explicit space, a tab, an indentation space and a newline.\n";
        default -> "Help not written yet.\n";
        };
    }


    void perform() throws Exit
    {
        // The implicit to-xmq and print are already in the commands, see CliNormalize.
        for (Command c : commands)
        {
            if (c.name.equals("help"))
            {
                // Like cmd_help in xmq-cli.c: xmq :help <command> prints the help of the command.
                if (c.args.isEmpty()) { Main.printHelp(); return; }
                String cmd = cmdFrom(c.args.get(0));
                if (cmd == null)
                {
                    System.out.println("xmq: Unknown command " + c.args.get(0));
                    throw new Exit(1);
                }
                System.out.print(commandHelp(cmd));
                return;
            }
        }

        if (ixml_source != null && ixml_trace_file != null)
        {
            performOnBytes();
            return;
        }
        String content = readInput();
        IXMLAnalyzer ixml = null;
        // With --traceixml the Earley parser is used instead (see load), it takes any grammar.
        if (ixml_source != null && ixml_trace_file == null)
        {
            try
            {
                ixml = IXMLAnalyzer.compileParser(ixml_source);
            }
            catch (IllegalArgumentException e)
            {
                throw fail("xmq: the ixml grammar is not LL(*), xmqj can only use LL(*) grammars for now.\n" + e.getMessage());
            }
        }
        if (!lines)
        {
            performOn(content, ixml);
            if (ixml_failed) throw new Exit(1);
            return;
        }
        int start = 0;
        while (start < content.length())
        {
            int eol = content.indexOf('\n', start);
            int stop = eol < 0 ? content.length() : eol;
            performOn(content.substring(start, stop), ixml);
            start = stop + 1;
        }
        if (ixml_failed) throw new Exit(1);
    }

    /** With --traceixml the input is parsed by the Earley parser, which decodes the code points
     * directly from the UTF-8 bytes of the input, the input is not turned into a String. With
     * --lines each line is a slice of the bytes, and all lines are parsed with the same grammar,
     * which keeps the tokens of the code points of the earlier lines (like C). */
    void performOnBytes() throws Exit
    {
        byte[] b = no_input ? null : in_is_content ? in.getBytes(StandardCharsets.UTF_8) : readInputBytes();
        if (b == null || !lines)
        {
            performOn(null, b, 0, b == null ? 0 : b.length, null);
            if (ixml_failed) throw new Exit(1);
            return;
        }
        int start = 0;
        while (start < b.length)
        {
            int stop = start;
            while (stop < b.length && b[stop] != '\n') stop++;
            performOn(null, b, start, stop, null);
            start = stop + 1;
        }
        if (ixml_failed) throw new Exit(1);
    }

    String readInput() throws Exit
    {
        if (no_input) return null;
        if (in_is_content) return in;
        // Invalid UTF-8 becomes U+FFFD, the xml parser gets the bytes and reports it.
        return new String(readInputBytes(), StandardCharsets.UTF_8);
    }

    /** Read the input file or stdin, the bytes are also kept in input_bytes. */
    byte[] readInputBytes() throws Exit
    {
        try
        {
            byte[] b = (in == null || in.equals("-")) ? System.in.readAllBytes() : Files.readAllBytes(Path.of(in));
            if (b.length > 2 && (((b[0] & 0xFF) == 0xFF && (b[1] & 0xFF) == 0xFE) || ((b[0] & 0xFF) == 0xFE && (b[1] & 0xFF) == 0xFF)))
            {
                // Like skip_any_potential_bom in the C version: UTF-16 with a bom cannot be handled.
                throw new Exit(1);
            }
            input_bytes = b;
            return b;
        }
        catch (IOException e)
        {
            throw fail("xmq: " + in + ": No such file or directory");
        }
    }

    void performOn(String content, IXMLAnalyzer ixml) throws Exit
    {
        performOn(content, null, 0, 0, ixml);
    }

    /** Load the content and run the commands on it. The content is a String, or for the
     * Earley parser (--traceixml) the UTF-8 bytes start to stop of buf, then content is null
     * and is only decoded if a command needs the text. */
    void performOn(String content, byte[] buf, int start, int stop, IXMLAnalyzer ixml) throws Exit
    {
        if (content == null && buf != null && commandsNeedText())
        {
            content = new String(buf, start, stop - start, StandardCharsets.UTF_8);
        }
        String source = source();
        loaded_content = content;
        // Like C, tokenize works on the content and nothing is loaded before it.
        for (Command c : commands)
        {
            if (c.name.equals("tokenize"))
            {
                tokenize(content, source, c);
                return;
            }
        }
        XmlDocument doc = buf != null ? loadWithEarleyTrace(buf, start, stop) : load(content, source, ixml);
        if (doc == null) throw new Exit(1);
        String output = null;
        for (Command c : commands)
        {
            switch (c.name)
            {
            case "parse" -> {
                doc = c.parse.parseNow();
                if (c.parse.ixml_failed) ixml_failed = true;
                if (doc == null) throw new Exit(1);
                content = c.parse.loaded_content;
                loaded_content = content;
                source = c.parse.source();
                yaml_input = c.parse.yaml_input;
            }
            case "delete" -> delete(doc, c.args.get(0));
            case "delete-entity" -> deleteEntity(doc, c.args.get(0));
            case "select" -> doc = select(doc, c.args.get(0));
            case "add-root" -> doc = addRoot(doc, c.args.get(0));
            case "add" -> add(doc, c.args.get(0));
            case "replace-entity" -> replaceEntity(doc, c);
            case "expand-entities" -> expandEntities(doc, content, source);
            case "quote-c", "unquote-c" -> doc = quote(doc, c);
            case "transform" -> doc = transform(doc, c, source);
            case "validate" -> { if (!validate(doc, c)) throw new Exit(1); }
            case "no-output" -> { }
            case "print" -> { if (output != null) System.out.print(output); }
            case "save-to" -> save(output, c.args.get(0));
            default -> {
                if (!isTo(c.name)) throw fail("xmq: the command " + c.name + " is not implemented in xmqj yet");
                if (c.name.equals("tokenize"))
                {
                    tokenize(content, source, c);
                    return;
                }
                output = to(doc, c);
            }
            }
        }
    }

    /** The commands that work on the text of the content: tokenize and expand-entities. */
    boolean commandsNeedText()
    {
        for (Command c : commands)
        {
            if (c.name.equals("tokenize") || c.name.equals("expand-entities")) return true;
        }
        return false;
    }

    /** Parse the UTF-8 bytes start to stop of buf with the Earley parser and write the trace to
     * the --traceixml file, as xml if the file ends with .xml, else as xmq. A rejected input
     * gives the failure document. */
    XmlDocument loadWithEarleyTrace(byte[] buf, int start, int stop) throws Exit
    {
        Earley.Result[] result = new Earley.Result[1];
        // Composing the tree recurses as deep as the tree, use a large stack.
        Thread t = new Thread(null, () -> {
            if (earley_grammar == null) earley_grammar = Earley.grammar(ixml_source);
            result[0] = Earley.parse(earley_grammar, buf, start, stop);
        }, "earley", 1L << 30);
        t.start();
        try
        {
            t.join();
        }
        catch (InterruptedException e)
        {
            throw new Exit(1);
        }
        Earley.Result r = result[0];
        if (r.chart() == null)
        {
            // Invalid UTF-8, like C nothing is parsed and no trace is written.
            ixml_failed = true;
            if (ixml_fail_silent) return new XmlDocument();
            return IXMLAnalyzer.failureDocument(buf, start, stop, r.position(), r.error(), r.expected());
        }
        XmlDocument trace = EarleyTrace.toXml(r.grammar(), r.chart(), r.steps());
        String text = ixml_trace_file.endsWith(".xml") ? XmlSave.docDump(trace, "utf-8", false, false) : XMQPrinter.toXmq(trace) + "\n";
        try
        {
            Files.writeString(Path.of(ixml_trace_file), text, StandardCharsets.UTF_8);
        }
        catch (IOException e)
        {
            throw fail("xmq: could not write the ixml trace to " + ixml_trace_file);
        }
        if (r.error() == null) return r.doc();
        ixml_failed = true;
        if (ixml_fail_silent) return new XmlDocument();
        return IXMLAnalyzer.failureDocument(buf, start, stop, r.position(), r.error(), r.expected());
    }

    /** The recovery pass, like ixml_read_grammar_and_parse in C: parse the rejected content with the
     * Earley parser where %error matches the skipped text, each skipped character costs 1, so the
     * cheapest tree skips the least. The result gets ixml:state="recovered".
     * @return the recovered document, or null if the grammar has no %error or the content is
     *         rejected also with it */
    XmlDocument recover(String content) throws Exit
    {
        if (recovery_grammar == null)
        {
            recovery_grammar = org.libxmq.imp.ixml.earley.Earley.recoveryGrammar(ixml_source);
            if (recovery_grammar == null) return null;
        }
        byte[] buf = content.getBytes(StandardCharsets.UTF_8);
        Earley.Result[] result = new Earley.Result[1];
        // Composing the tree recurses as deep as the tree, use a large stack.
        Thread t = new Thread(null, () -> result[0] = Earley.parse(recovery_grammar, buf, 0, buf.length), "earley", 1L << 30);
        t.start();
        try
        {
            t.join();
        }
        catch (InterruptedException e)
        {
            Thread.currentThread().interrupt();
            return null;
        }
        XmlDocument doc = result[0] == null ? null : result[0].doc();
        if (doc == null || doc.rootElement() == null) return null;
        XmlElement root = doc.rootElement();
        org.libxmq.imp.xml.XmlNs ns = root.searchNs("ixml");
        if (ns == null) ns = root.declareNs("ixml", org.libxmq.imp.ixml.earley.XmlWriter.IXML_NS);
        org.libxmq.imp.xml.XmlAttr state = root.attributeByFullName("ixml:state");
        if (state != null) root.removeAttribute(state);
        String value = state != null ? state.value() + " recovered" : "recovered";
        root.addAttribute(new org.libxmq.imp.xml.XmlAttr("state", value)).setNs(ns);
        return doc;
    }

    XmlDocument load(String content, String source, IXMLAnalyzer ixml) throws Exit
    {
        if (content == null) return new XmlDocument();
        if (ixml != null)
        {
            // A rejected input is output as a failure document, ixml(ixml:state=failed){info=...},
            // like in the C version, and xmq exits with 1.
            XmlDocument d = ixml.parseInputOrFailure(content, ixml_fail_silent);
            if (IXMLAnalyzer.isFailure(d) || (ixml_fail_silent && d.rootElement() == null))
            {
                XmlDocument recovered = recover(content);
                if (recovered != null) return recovered;
                ixml_failed = true;
            }
            return d;
        }
        if ("text".equals(in_format))
        {
            XmlDocument d = new XmlDocument();
            d.appendRaw(new XmlText(content));
            return d;
        }
        try
        {
            String format = in_format;
            // A file with a .yml or .yaml extension is yaml, like in C.
            if (in_format == null && in != null && !in_is_content)
            {
                String lower = in.toLowerCase(java.util.Locale.ROOT);
                if (lower.endsWith(".yml") || lower.endsWith(".yaml")) format = "yaml";
            }
            yaml_input = "yaml".equals(format);
            // The xml parser detects the encoding from the bytes, unless the input is split into lines.
            byte[] raw = !lines && input_bytes != null ? input_bytes : null;
            XmlDocument d = Main.load(content, raw, source, trim_none, no_merge, format);
            // Like C, an explicit --trim=heuristic trims any input, not only xml and html
            // (which Main.load already trims). Trimming twice changes nothing.
            if (d != null && trim_heuristic) XmlTrim.trimWhitespace(d);
            return d;
        }
        catch (ParseException e)
        {
            System.err.print(XMQ.printException(e));
            return null;
        }
    }

    // ------------------------------------------------------------ validate

    /** Like cli_xsd_put: a 4096 byte buffer (snprintf) and puts. */
    static void xsdPut(String message)
    {
        byte[] b = message.getBytes(StandardCharsets.UTF_8);
        int n = Math.min(b.length, 4095);
        System.out.write(b, 0, n);
        System.out.write('\n');
    }

    /** Like cli_xsd_parse_message: the schema cannot be parsed, print the first error and exit. */
    static void xsdParseMessage(Object ctx, String message, boolean is_warning)
    {
        if (is_warning)
        {
            System.err.print("xmq: " + ctx + " parse warning\n");
            xsdPut(message);
            return;
        }
        System.err.print("xmq: " + ctx + " parse error\n");
        xsdPut(message);
        throw new ExitNow(1);
    }

    /** Like cli_xsd_validate_message: the document is not valid, print the first error and exit. */
    static void xsdValidateMessage(Object ctx, String message, boolean is_warning)
    {
        if (is_warning)
        {
            System.out.print("xmq: validation warning\n");
            xsdPut(message);
            return;
        }
        System.out.print("xmq: Document cannot be validated against " + ctx + "\n");
        xsdPut(message);
        throw new ExitNow(1);
    }

    /** Like cli_xsd_silent_message: exit at the first error without a message. */
    static void xsdSilentMessage(Object ctx, String message, boolean is_warning)
    {
        if (!is_warning) throw new ExitNow(1);
    }

    /** Like the validate group of handle_option in the C version: the xsd is loaded and compiled here. */
    boolean validateArg(Command c, String arg, boolean is_option)
    {
        if (arg.startsWith("--silent"))
        {
            c.silent = true;
            return true;
        }
        if (!is_option && c.xsd == null)
        {
            String[] error = new String[1];
            XmlDocument doq = loadForXslt(arg, null, error);
            if (doq == null)
            {
                System.err.print((error[0] != null ? error[0] : "xmq: parse error") + "\n");
                return false;
            }
            c.xsd_name = arg;
            c.xsd = Validate.compile(doq, Cli::xsdParseMessage, arg);
            return true;
        }
        return false;
    }

    /** Like cmd_validate in the C version. */
    boolean validate(XmlDocument doc, Command c)
    {
        if (c.xsd == null)
        {
            System.err.print("xmq: Schema xsd not valid, cannot be used to validate document.\n");
            throw new ExitNow(1);
        }
        c.xsd.setMessageCallback(c.silent ? Cli::xsdSilentMessage : Cli::xsdValidateMessage, c.xsd_name);
        int status = c.xsd.validate(doc);
        if (status == Validate.ERROR_XSD_COMPILE)
        {
            System.err.print("xmq: Schema xsd not valid, cannot be used to validate document.\n");
            throw new ExitNow(1);
        }
        if (status != Validate.OK)
        {
            System.out.print("xmq: Document failed validation agains " + in + "\n");
            return false;
        }
        c.xsd = null;
        return true;
    }

    // ------------------------------------------------------------ xslt

    /** Load a document for xslt like xmqParseFileWithType(doc, path, NULL, XMQ_CONTENT_DETECT, XMQ_FLAG_TRIM_NONE). */
    static XmlDocument loadForXslt(String path, boolean[] is_xmq, String[] error)
    {
        byte[] b;
        try
        {
            b = Files.readAllBytes(Path.of(path));
        }
        catch (IOException | java.nio.file.InvalidPathException e)
        {
            // The error of the document (xmqDocError) in the C version.
            error[0] = "xmq: " + path + ": No such file or directory\n";
            return null;
        }
        String content = new String(b, StandardCharsets.UTF_8);
        if (is_xmq != null) is_xmq[0] = isXmqContent(content);
        try
        {
            XmlDocument d = Main.load(content, b, path, true, false, null);
            // The url is the base of the relative uris in a stylesheet or schema, in the C
            // version the source name that xmqParseFileWithType sets (xmq_doc_base_url).
            // Stdin has none, then they are relative to the current directory.
            if (d != null) d.setUrl("-".equals(path) ? null : path);
            return d;
        }
        catch (ParseException e)
        {
            System.err.print(XMQ.printException(e));
            return null;
        }
    }

    /** Like load_xslt in the C version. */
    boolean loadXslt(Command c, String file) throws Exit
    {
        boolean[] xmq = new boolean[1];
        String[] error = new String[1];
        XmlDocument src = loadForXslt(file, xmq, error);
        if (src == null)
        {
            System.err.print((error[0] != null ? error[0] : "xmq: parse error") + "\n");
            return false;
        }
        if (xmq[0])
        {
            // We want to be able to use char entities in the xslq by default.
            // So we replace any explicit &#10; with actual newlines etc.
            XmlNode root = src.firstChild();
            if (root != null) XsltSupport.substituteCharEntities(src, root);
        }
        c.xslt = compileXslt(src);
        return c.xslt != null;
    }

    /** Like xmqCompileXslt(stylesheet, NULL) in the C version. */
    static org.libxmq.imp.xml.libxslt1.Stylesheet compileXslt(XmlDocument src)
    {
        // A copy of the stylesheet, the compiler changes it.
        XmlDocument dom = new XmlDocument();
        if (src.version() != null) dom.setVersion(src.version());
        if (src.encoding() != null) dom.setEncoding(src.encoding());
        if (src.url() != null) dom.setUrl(src.url());
        for (XmlNode n = src.firstChild(); n != null; n = n.next())
        {
            XmlNode copy = org.libxmq.imp.xml.XmlDomApi.nodeCopy(dom, n, true);
            org.libxmq.imp.xml.XmlDomApi.nodeAppendChild(dom, copy);
        }
        for (XmlNode n = dom.firstChild(); n != null; n = n.next())
        {
            if (n instanceof XmlElement) org.libxmq.imp.xml.XmlDomApi.nodeReconcileNs(n);
        }
        org.libxmq.imp.xml.libxslt1.Stylesheet[] style = new org.libxmq.imp.xml.libxslt1.Stylesheet[1];
        org.libxmq.imp.xml.libxslt1.Settings settings = new org.libxmq.imp.xml.libxslt1.Settings();
        settings.message_callback = m -> System.err.print(m);
        settings.loader = (uri, type) -> xsltLoader(style[0], uri, type);
        style[0] = org.libxmq.imp.xml.libxslt1.Xslt.compile(dom, settings);
        return style[0];
    }

    /** Like xmq_xslt_loader in the C version. */
    static XmlDocument xsltLoader(org.libxmq.imp.xml.libxslt1.Stylesheet style, String uri, int type)
    {
        // document('') of a stylesheet without url: the stylesheet itself.
        if (type == org.libxmq.imp.xml.libxslt1.Settings.LOAD_DOCUMENT && (uri == null || uri.isEmpty()) && style != null)
        {
            return org.libxmq.imp.xml.libxslt1.Transform.copyStylesheetDoc(style);
        }
        String path = uri;
        if (path.startsWith("file://"))
        {
            path = path.substring(7);
            if (path.startsWith("localhost/")) path = path.substring(9);
        }
        // Like libxml2, an uri reference with %XX escapes is a file name once unescaped.
        if (path.indexOf(':') < 0 && path.indexOf('%') >= 0 && !Files.isRegularFile(Path.of(path)))
        {
            String u = org.libxmq.imp.xml.XmlUri.unescapeString(path, -1);
            if (u != null) path = u;
        }
        String[] error = new String[1];
        XmlDocument d = loadForXslt(path, null, error);
        if (d == null)
        {
            if (error[0] != null) System.err.print(error[0]);
            return null;
        }
        d.setUrl(uri);
        return d;
    }

    /** Like cmd_transform in the C version. */
    XmlDocument transform(XmlDocument doc, Command c, String source)
    {
        String[] params = new String[2 * c.xslt_params.size()];
        int k = 0;
        for (var e : c.xslt_params.entrySet())
        {
            params[k++] = e.getKey();
            params[k++] = e.getValue();
        }
        // Documents parsed by xmq have no url in the C version, relative uris in document()
        // are resolved against the current directory.
        String url = doc.url();
        doc.setUrl(null);
        XmlDocument result = org.libxmq.imp.xml.libxslt1.Transform.applyStylesheet(c.xslt, doc, params.length == 0 ? null : params, null);
        doc.setUrl(url);
        if (result == null) result = new XmlDocument();
        // Replace the xmq marker elements, eg xmq:entity(name=nbsp), that the
        // transform may have generated.
        XsltSupport.replaceTransformMarkers(result, source);
        return result;
    }

    void save(String output, String file) throws Exit
    {
        try
        {
            Files.writeString(Path.of(file), output == null ? "" : output, StandardCharsets.UTF_8);
        }
        catch (IOException e)
        {
            throw fail("xmq: could not write " + file);
        }
    }

    /** Compile the xpath of a command with the default element namespace of the command line:
        --default-element-namespace=URI when given ("" for none), else the default namespace of
        the root element, like cli_xpath in xmq-cli.c. */
    XPath compileXPath(XmlDocument doc, String xpath) throws XPathException
    {
        String den = default_element_namespace;
        XmlElement root = doc.rootElement();
        if (den == null && root != null)
        {
            for (XmlNs ns : root.nsDefs())
            {
                if (ns.prefix() == null || ns.prefix().isEmpty())
                {
                    den = ns.uri();
                    break;
                }
            }
        }
        if (den == null || den.isEmpty()) return XPath.compile(xpath);
        XPathSettings settings = new XPathSettings();
        settings.default_element_namespace = den;
        return XPath.compile(xpath, settings);
    }

    List<XmlNode> xpath(XmlDocument doc, String xpath) throws Exit
    {
        try
        {
            return compileXPath(doc, xpath).selectNodes(doc);
        }
        catch (XPathException e)
        {
            throw fail("xmq: bad xpath " + xpath + ": " + e.getMessage());
        }
    }

    static void unlink(XmlNode n)
    {
        if (n instanceof XmlAttr a)
        {
            if (a.parent() instanceof XmlElement e) e.removeAttribute(a);
        }
        else n.unlink();
    }

    // delete xpath: unlink in reverse order, ie deeper nodes first.
    void delete(XmlDocument doc, String xpath) throws Exit
    {
        List<XmlNode> nodes = xpath(doc, xpath);
        for (int i = nodes.size() - 1; i >= 0; i--) unlink(nodes.get(i));
    }

    void deleteEntity(XmlDocument doc, String entity)
    {
        List<XmlNode> refs = new ArrayList<>();
        collectEntities(doc, entity, refs);
        for (XmlNode n : refs) n.unlink();
    }

    static void collectEntities(XmlNode n, String entity, List<XmlNode> out)
    {
        if (n instanceof XmlEntityRef && entity.equals(n.name())) out.add(n);
        if (n instanceof XmlElement e)
        {
            for (XmlAttr a : e.attributes()) collectEntities(a, entity, out);
        }
        for (XmlNode c = n.firstChild(); c != null; c = c.next()) collectEntities(c, entity, out);
    }

    // select xpath: a new document with the selected nodes, like cmd_select in
    // xmq-cli.c, which adds them in reverse document order. An attribute
    // becomes an element with its name and value.
    XmlDocument select(XmlDocument doc, String xpath) throws Exit
    {
        XmlDocument out = new XmlDocument();
        Object result;
        try
        {
            result = compileXPath(doc, xpath).evaluate(doc, null);
        }
        catch (XPathException e)
        {
            throw fail("xmq: bad xpath " + xpath + ": " + e.getMessage());
        }
        if (result instanceof Double d)
        {
            out.appendRaw(new XmlText(String.format("%.0f", d)));
            return out;
        }
        if (result instanceof Boolean b)
        {
            out.appendRaw(new XmlText(b ? "1" : "0"));
            return out;
        }
        if (!(result instanceof List<?> list)) throw fail("xmq: unknown xpath select result for " + xpath);
        // Unlink in reverse order, ie deeper nodes first, so that a selected node is taken
        // out of a selected ancestor before the ancestor is moved. The nodes are collected
        // backwards and then added to the new document in document order.
        List<XmlNode> nodes = new ArrayList<>();
        for (int i = list.size() - 1; i >= 0; i--)
        {
            XmlNode n = (XmlNode)list.get(i);
            if (n instanceof XmlAttr a)
            {
                XmlElement e = new XmlElement(a.name());
                e.addChild(new XmlText(a.textContent()));
                unlink(a);
                nodes.add(e);
            }
            else if (n instanceof XmlDocument d)
            {
                // The document node gives its children, like C cli_copy_backwards, the
                // last child is collected first.
                XmlNode c = d.lastChild();
                while (c != null)
                {
                    XmlNode prev = c.prev();
                    c.unlink();
                    nodes.add(c);
                    c = prev;
                }
            }
            else
            {
                n.unlink();
                nodes.add(n);
            }
        }
        for (int i = nodes.size() - 1; i >= 0; i--)
        {
            out.appendRaw(nodes.get(i));
        }
        return out;
    }

    // add-root name: a new document whose root element holds the old top nodes.
    XmlDocument addRoot(XmlDocument doc, String name)
    {
        XmlDocument out = new XmlDocument();
        XmlElement root = new XmlElement(name);
        out.setRootElement(root);
        for (XMQNode n : doc.children())
        {
            n.unlink();
            root.appendRaw(n);
        }
        return out;
    }

    // add xmq: parse the xmq and add its top nodes last to the document.
    void add(XmlDocument doc, String xmq) throws Exit
    {
        XmlDocument a;
        try
        {
            a = Main.load(xmq, "add", true, false);
        }
        catch (ParseException e)
        {
            System.err.print(XMQ.printException(e));
            throw new Exit(1);
        }
        if (a == null) throw new Exit(1);
        for (XMQNode n : a.children())
        {
            n.unlink();
            doc.appendRaw(n);
        }
    }

    /** Expand the entities declared in the doctype, like xmqExpandEntities. */
    void expandEntities(XmlDocument doc, String content, String source) throws Exit
    {
        long size = content == null ? 0 : content.getBytes(java.nio.charset.StandardCharsets.UTF_8).length;
        try
        {
            org.libxmq.imp.xml.XmlEntityExpander.expand(doc, null, size, org.libxmq.imp.xml.XmlParser.NOCDATA, source);
        }
        catch (org.libxmq.imp.xml.XmlParseException e)
        {
            throw fail("xmq: " + e.error);
        }
    }

    void replaceEntity(XmlDocument doc, Command c) throws Exit
    {
        String entity = c.args.get(0);
        String arg = c.args.get(1);
        String text = arg;
        XmlNode tree = null;
        try
        {
            if (c.with_file == 2) text = Files.readString(Path.of(arg), StandardCharsets.UTF_8);
            if (c.with_file == 1)
            {
                XmlDocument d = Main.load(Files.readString(Path.of(arg), StandardCharsets.UTF_8), arg, true, false);
                if (d == null) throw new Exit(1);
                tree = d.firstChild();
                text = null;
            }
        }
        catch (IOException e)
        {
            throw fail("xmq: " + arg + ": No such file or directory");
        }
        catch (ParseException e)
        {
            System.err.print(XMQ.printException(e));
            throw new Exit(1);
        }
        if (text != null) doc.replaceEntity(entity, text);
        else doc.replaceEntity(entity, tree);
    }

    // quote-c / unquote-c: replace the document with its text content quoted or unquoted.
    XmlDocument quote(XmlDocument doc, Command c)
    {
        StringBuilder text = new StringBuilder();
        for (XmlNode n = doc.firstChild(); n != null; n = n.next()) text.append(n.textContent());
        String value = c.name.equals("quote-c") ? quoteC(text.toString()) : unquoteC(text.toString());
        if (c.add_nl) value += "\n";
        XmlDocument out = new XmlDocument();
        out.appendRaw(new XmlText(value));
        return out;
    }

    // Like xmq_quote_as_c with quotes in text.c.
    static String quoteC(String s)
    {
        return JsonPrinter.quote(s, true);
    }

    // Like xmq_unquote_as_c removing the quotes in text.c.
    static String unquoteC(String s)
    {
        int i = 0;
        while (i < s.length() && (s.charAt(i) == ' ' || s.charAt(i) == '\t' || s.charAt(i) == '\n' || s.charAt(i) == '\r')) i++;
        if (i >= s.length() || s.charAt(i) != '"') return "[Not a valid C escaped string]";
        i++;
        StringBuilder b = new StringBuilder();
        for (; i < s.length() && s.charAt(i) != '"'; i++)
        {
            char c = s.charAt(i);
            if (c != '\\')
            {
                b.append(c);
                continue;
            }
            if (++i >= s.length()) break;
            switch (s.charAt(i))
            {
            case '"' -> b.append('"');
            case 'n' -> b.append('\n');
            case 'a' -> b.append((char)7);
            case 'b' -> b.append('\b');
            case 't' -> b.append('\t');
            case 'v' -> b.append((char)11);
            case 'f' -> b.append('\f');
            case 'r' -> b.append('\r');
            default -> { }
            }
        }
        if (i >= s.length()) return "[Not a valid C escaped string]";
        return b.toString();
    }

    void tokenize(String content, String source, Command c) throws Exit
    {
        if (!isXmqContent(content))
        {
            // Like C xmqTokenizeFile and xmqTokenizeBuffer.
            System.err.println(in_is_content ? "xmq: you can only tokenize the xmq format" : "You can only tokenize xmq!");
            throw new Exit(1);
        }
        if (!lines && input_bytes != null)
        {
            // The xmq source must be valid UTF-8, like xmqTokenizeBuffer in the C version.
            ParseException bad = Main.invalidUtf8(input_bytes, source);
            if (bad != null)
            {
                System.err.print(tokenizeError(bad));
                throw new Exit(1);
            }
        }
        String type = c.tokenize_type;
        if (type == null || type.equals("terminal") || type.equals("html") || type.equals("tex"))
        {
            colorTokens(content, source, c);
            return;
        }
        XMQParseIntoTokens t = new XMQParseIntoTokens();
        if ("debugtokens".equals(c.tokenize_type)) t.debugTokens();
        else if ("debugcontent".equals(c.tokenize_type)) t.debugContent();
        // The debug tokens are printed while parsing. Like C, which buffers the
        // output, nothing is printed when the parse fails.
        java.io.PrintStream stdout = System.out;
        java.io.ByteArrayOutputStream buf = new java.io.ByteArrayOutputStream();
        System.setOut(new java.io.PrintStream(buf, true, StandardCharsets.UTF_8));
        try
        {
            t.parse(content, source);
        }
        catch (ParseException e)
        {
            System.setOut(stdout);
            // Like C cmd_tokenize the message is not followed by an empty line.
            System.err.print(tokenizeError(e));
            throw new Exit(1);
        }
        finally
        {
            System.setOut(stdout);
        }
        System.out.print(buf.toString(StandardCharsets.UTF_8));
        System.out.println("");
    }

    /** The parse error of a tokenize, like C cmd_tokenize without the empty line after it. */
    static String tokenizeError(ParseException e)
    {
        String m = XMQ.printException(e);
        return m.endsWith("\n\n") ? m.substring(0, m.length() - 1) : m;
    }

    /** Like C xmqDetectContentType: neither xml/html (starts with <) nor json. */
    static boolean isXmqContent(String content)
    {
        if (content.startsWith("\uFEFF")) content = content.substring(1);
        int i = 0;
        while (i < content.length() && " \t\n\r".indexOf(content.charAt(i)) >= 0) i++;
        if (i < content.length() && content.charAt(i) == '<') return false;
        return !Main.is_json(content, i);
    }

    /**
     * Mirrors the C cmd_tokenize for no --type and --type=terminal/html/tex:
     * every token is printed wrapped in the theme strings of its color.
     * Like C, --type=terminal colors even when the output is not a terminal,
     * and the XMQ_THEME is only used when the output is a terminal.
     */
    void colorTokens(String content, String source, Command c) throws Exit
    {
        XMQPrintState.RenderTo to = XMQPrintState.RenderTo.TERMINAL;
        if ("html".equals(c.tokenize_type)) to = XMQPrintState.RenderTo.HTML;
        if ("tex".equals(c.tokenize_type)) to = XMQPrintState.RenderTo.TEX;
        if ("terminal".equals(c.tokenize_type)) c.use_color = true;
        c.theme_spec = env_use_color ? System.getenv("XMQ_THEME") : null;
        XMQPrintState ps = new XMQPrintState();
        setupRender(ps, c, to);
        XMQParseIntoColoredTokens t = new XMQParseIntoColoredTokens(ps.theme, to);
        XMQThemeStrings content_strings = ps.theme.content;
        if (content_strings != null && content_strings.pre() != null) t.out.append(content_strings.pre());
        try
        {
            t.parse(content, source);
        }
        catch (ParseException e)
        {
            // Like C cmd_tokenize the message is not followed by an empty line.
            System.err.print(tokenizeError(e));
            throw new Exit(1);
        }
        if (content_strings != null && content_strings.post() != null) t.out.append(content_strings.post());
        if (t.out.isEmpty())
        {
            // Like C, where an empty tokenize output is no output at all.
            System.err.println("xmq: no output found, please add a to/render/tokenize command");
            throw new Exit(1);
        }
        System.out.print(t.out);
        System.out.flush();
    }

    // The output of a to/render command.
    String to(XmlDocument doc, Command c)
    {
        OutputSettings os = new OutputSettings()
            .setIndentAmount(c.indent)
            .setCompact(c.compact)
            .setEscapeTabs(c.escape_tabs)
            // Compact mode always escapes newlines (see C xmq.c).
            .setEscapeNewlines(c.escape_newlines || c.compact)
            .setEscapeNon7bit(c.escape_non7bit)
            .setPreferDoubleQuotes(c.prefer_double_quotes)
            .setHtmq(c.name.equals("to-htmq"));
        // A yaml input that does not end with a newline is written without a final newline, like C.
        boolean no_final_nl = c.no_final_nl
            || (yaml_input && loaded_content != null && !loaded_content.isEmpty() && !loaded_content.endsWith("\n"));
        String nl = no_final_nl ? "" : "\n";
        switch (c.name)
        {
        case "to-html" -> {
            // Like C xmq_print_html, fixup the dom and then use the html serializer.
            XmlTrim.fixupHtmlBeforeWriteout(doc);
            return HtmlSave.docContentDump(doc, true);
        }
        case "to-xml" -> {
            XmlTrim.fixupHtmlBeforeWriteout(doc);
            return XmlSave.docDump(doc, "utf-8", false, c.add_decl);
        }
        case "to-clines" -> {
            return Clines.print(doc);
        }
        case "to-json" -> {
            return new JsonPrinter().toJson(doc, os, !no_final_nl);
        }
        case "to-yaml" -> {
            String yaml = YamlPrinter.print(doc, c.indent, !no_final_nl);
            // Like C: the reminder first, unless --we-should-stop-using-yaml or it is already there.
            String note = "# we should stop using yaml\n";
            if (!we_should_stop_using_yaml && !yaml.startsWith(note)) yaml = note + yaml;
            return yaml;
        }
        case "to-text" -> {
            StringBuilder b = new StringBuilder();
            for (XmlNode n = doc.firstChild(); n != null; n = n.next()) text(b, n);
            return b.toString();
        }
        case "render-html", "render-terminal", "render-tex" -> {
            XMQPrintState ps = new XMQPrintState();
            ps.output_settings = os;
            setupRender(ps, c, null);
            if (c.only_style)
            {
                // Like C xmqSetupDefaultColors, print the style and exit.
                XMQThemeStrings st = ps.theme.style;
                System.out.println(st != null && st.pre() != null ? st.pre() : "(null)");
                System.out.flush();
                System.exit(0);
            }
            // Like C xmq_print_xmq, a document without nodes renders nothing, not even the
            // page or the pre element.
            if (doc.firstChild() == null) return "";
            new XMQPrinter().print_rendered(ps, doc);
            return ps.buffer + nl;
        }
        default -> {
            // Like C xmq_print_xmq, a document without nodes prints nothing, not even the
            // final newline.
            if (doc.firstChild() == null) return "";
            XMQPrintState ps = new XMQPrintState();
            ps.output_settings = os;
            if (c.use_color)
            {
                // Like C, xmq printed to a terminal is colored with the theme.
                setupRender(ps, c, XMQPrintState.RenderTo.TERMINAL);
                new XMQPrinter().print_rendered(ps, doc);
                return ps.buffer + nl;
            }
            ps.defaultTheme();
            new XMQPrinter().print_node(ps, doc, 0);
            return ps.buffer + nl;
        }
        }
    }

    // The coloring found in the environment, like C lookup_bg and detect_truecolor,
    // turned off when the output is not a terminal.
    boolean env_use_color, env_bg_dark_mode, env_bg_forced, env_truecolor;
    {
        lookupBg();
        env_truecolor = detectTruecolor();
        if (!isTerminal()) env_use_color = false;
    }

    /** True if the output is a terminal, like C isatty(1). */
    static boolean isTerminal()
    {
        java.io.Console con = System.console();
        if (con == null) return false;
        try
        {
            // Console.isTerminal exists from Java 22, where a console is also returned for redirected output.
            return (Boolean)java.io.Console.class.getMethod("isTerminal").invoke(con);
        }
        catch (ReflectiveOperationException e)
        {
            return true;
        }
    }

    static boolean contains(String s, String p) { return s != null && s.contains(p); }

    /** Mirrors C lookup_bg. An xterm is not queried, a dark background is assumed. */
    void lookupBg()
    {
        String term = System.getenv("TERM");
        if (term == null) term = "NULL";
        env_bg_forced = false;
        String bg = System.getenv("XMQ_BG");
        if (bg != null)
        {
            if (bg.equals("mono")) { env_use_color = false; env_bg_dark_mode = false; return; }
            env_use_color = true;
            if (bg.equals("light")) { env_bg_dark_mode = false; env_bg_forced = true; return; }
            if (bg.equals("dark")) { env_bg_dark_mode = true; env_bg_forced = true; return; }
            env_use_color = false;
            env_bg_dark_mode = false;
            return;
        }
        env_use_color = true;
        env_bg_dark_mode = true;
        if (term.equals("linux") || term.equals("xterm-256color") || term.equals("xterm")) return;
        String colorfgbg = System.getenv("COLORFGBG");
        if (colorfgbg != null)
        {
            // If the string ends with ;0 then it is dark mode.
            int p = colorfgbg.lastIndexOf(';');
            env_bg_dark_mode = p < 0 || colorfgbg.substring(p + 1).equals("0");
        }
    }

    /** Mirrors C detect_truecolor. */
    static boolean detectTruecolor()
    {
        String override = System.getenv("XMQ_TERM");
        if (override != null) return override.equals("truecolor");
        String colorterm = System.getenv("COLORTERM");
        if (contains(colorterm, "truecolor") || contains(colorterm, "24bit")) return true;
        String term = System.getenv("TERM");
        String term_prog = System.getenv("TERM_PROGRAM");
        if (System.getenv("WT_SESSION") != null) return true;
        if ("iTerm.app".equals(term_prog)) return true;
        if ("Apple_Terminal".equals(term_prog)) return false;
        if (contains(term, "xterm-truecolor") || contains(term, "tmux-truecolor") || contains(term, "screen-truecolor")) return true;
        if (System.getenv("KONSOLE_PROFILE_NAME") != null) return true;
        return contains(term, "xterm") || contains(term, "screen") || contains(term, "tmux")
            || contains(term, "rxvt") || contains(term, "alacritty") || contains(term, "kitty");
    }

    /**
     * Mirrors C compute_color_mode and xmqSetupDefaultColors for the render
     * commands, and for to-xmq/to-htmq printed to a terminal: installs the
     * theme, the coloring of the render format and the --use-is=... overrides.
     * The render format is given by the command name when to is null.
     */
    static void setupRender(XMQPrintState ps, Command c, XMQPrintState.RenderTo to)
    {
        if (to == null) to = switch (c.name)
        {
            case "render-html" -> XMQPrintState.RenderTo.HTML;
            case "render-tex" -> XMQPrintState.RenderTo.TEX;
            default -> XMQPrintState.RenderTo.TERMINAL;
        };
        // compute_color_mode: 0 mono, 1 dark, 2 light, 3 auto (html follows the browser).
        int mode;
        if (c.bg_forced) mode = c.bg_dark_mode ? 1 : 2;
        else if (!c.use_color) mode = 0;
        else if (to == XMQPrintState.RenderTo.HTML) mode = 3;
        else mode = c.bg_dark_mode ? 1 : 2;

        boolean use_color = mode != 0;
        boolean dark_mode = mode == 1 || mode == 3;
        String spec = c.theme_spec;
        if (spec == null)
        {
            if (to == XMQPrintState.RenderTo.TEX) dark_mode = false;
            spec = dark_mode ? "dark" : "light";
        }
        else
        {
            if (spec.endsWith("-dark")) dark_mode = true;
            if (spec.endsWith("-light")) dark_mode = false;
        }

        XMQTheme theme = new XMQTheme();
        theme.installDefault();
        theme.installTheme(spec);
        ps.theme = theme;
        ps.render_to = to;
        ps.indentation_space = theme.indentation_space;
        ps.explicit_space = theme.explicit_space;
        ps.explicit_nl = theme.explicit_nl;
        ps.explicit_tab = theme.explicit_tab;
        ps.explicit_cr = theme.explicit_cr;

        switch (to)
        {
        // Like C, where the detected truecolor is not passed on to the output
        // settings, the 256 color palette is used.
        case TERMINAL -> theme.setupTerminalColoring(dark_mode, use_color, false);
        case HTML -> {
            ps.indentation_space = " ";
            ps.explicit_nl = "\n";
            theme.setupHtmlColoring(c.render_raw, mode == 1 ? 1 : mode == 2 ? 2 : 0, c.use_id, c.use_class);
        }
        case TEX -> {
            ps.indentation_space = "\\xmqI ";
            ps.explicit_space = " ";
            ps.explicit_nl = "\\linebreak\n";
            theme.setupTexColoring(dark_mode, c.render_raw);
        }
        default -> { }
        }

        // Like C xmqOverrideSettings.
        if (c.use_is != null) ps.indentation_space = c.use_is;
        if (c.use_es != null) ps.explicit_space = c.use_es;
        if (c.use_et != null) ps.explicit_tab = c.use_et;
        if (c.use_cr != null) ps.explicit_cr = c.use_cr;
        if (c.use_nl != null) ps.explicit_nl = c.use_nl;
    }

    // Like text_print_node in xmq.c.
    static void text(StringBuilder b, XmlNode n)
    {
        if (n instanceof XmlEntityRef) b.append("<ENTITY>").append(n.name());
        else if (n instanceof XmlElement) for (XmlNode c = n.firstChild(); c != null; c = c.next()) text(b, c);
        else if (n.type() == XMQNodeType.TEXT || n.type() == XMQNodeType.CDATA) b.append(n.content());
    }
}

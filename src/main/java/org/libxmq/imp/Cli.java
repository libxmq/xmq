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
import org.libxmq.imp.ixml.glr.IxmlFailure;
import org.libxmq.imp.ixml.glr.IxmlParser;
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
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.FilePermissions;
import org.libxmq.imp.xml.xpath31.XPath31Query;
import static org.libxmq.imp.xml.XmlDomApi.*;

/**
 * The xmqj command line, parsed with the grammar src/main/internal_library/xmqcli.ixml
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
        int c14n_mode = -1;               // to-xml --c14n: XmlC14n.MODE_*, -1 prints as usual.
        boolean c14n_with_comments;       // to-xml --with-comments
        String c14n_inclusive_prefixes;   // to-xml --inclusive-prefixes=LIST
        String sign_key, sign_cert, sign_after, sign_id_attr; // sign --key --cert --after --id-attr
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
        String with_file_value; // The file of the older form --with-file=FILE.
        // transform: the compiled stylesheet and the parameters NAME=VALUE NAME:=VALUE NAME@=FILE (xpath expressions).
        // One of xslt (version 1.0) and xslt30 (version 2.0 and later) is set.
        org.libxmq.imp.xml.libxslt1.Stylesheet xslt;
        org.libxmq.imp.xml.xslt30.Xslt30Command xslt30;
        /** What xslt can read and write. */
        FilePermissions xslt_permissions;
        final java.util.LinkedHashMap<String, String> xslt_params = new java.util.LinkedHashMap<>();
        // The documents of the parameters NAME@=FILE of the XPath 3.1 commands, by their uri xmq-param:NAME.
        final java.util.LinkedHashMap<String, XmlDocument> param_docs = new java.util.LinkedHashMap<>();
        String shell; // for-each3 --shell=COMMAND
        // Where xsl:result-document writes its files, which only XSLT 3.0 has.
        String output_dir;
        // The packages of --package that xsl:use-package can use, and the names of those of --package=xmq:NAME.
        final List<XmlDocument> packages = new ArrayList<>();
        final List<String> package_refs = new ArrayList<>();
        // A stylesheet that refers to named documents is compiled when the transform runs: the
        // parsed file and its name, or the name of the document of xmq:NAME.
        XmlDocument xslt_src;
        String xslt_file, xslt_ref;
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
    String implicit_root; // --root=NAME
    boolean trim_none, trim_heuristic, no_merge, lines, no_input, in_is_content;
    /** --ixml-fail-silent: a rejected ixml input gives an empty document. */
    boolean ixml_fail_silent;
    /** --ixml-all-parses: write all parses of an ambiguous input. */
    boolean ixml_all_parses;
    String select_xpath;              // :parse --select=XPATH parses the text of these elements.
    boolean select_replace_content;   // --replace-content, else the result replaces the whole element.
    boolean select_unwrap;            // --unwrap, the children of the generated root replace the content.
    int select_on_error;              // --on-error=fail (0), keep (1) or remove (2).
    boolean check_cli;       // --check-cli, stop after the command line is checked and prepared.
    /** --default-element-namespace=URI, null when not given (D95, D96). */
    String default_element_namespace;
    /** --permit-reading-files, --permit-writing-files and --permit-env-var. */
    final FilePermissions permissions = new FilePermissions();
    /** --default-collation=URI of the XPath 3.1 commands, null when not given. */
    String default_collation;
    /** An ixml input was rejected, the failure document was output and xmq exits with 1. */
    boolean ixml_failed;
    /** --we-should-stop-using-yaml: no reminder comment before the to-yaml output. */
    boolean we_should_stop_using_yaml;
    String in_format;        // null = detect, else xmq xml html text
    String loaded_format;    // The format of the loaded input, for the trimming hint of verify.
    String in;              // file name, "-" for stdin, or the content with -i
    String ixml_source;      // --ixml=grammar.ixml or a positional grammar
    final List<Command> commands = new ArrayList<>();
    boolean yaml_input;      // The input was loaded as yaml.
    String loaded_content;   // The content of the current document.
    String as_name;          // :parse --as=NAME keeps the document with this name.
    boolean uses_names;      // --as is given, so the transforms after it compile when they run.

    /** A document kept with :parse --as=NAME, like CliNamedDoc in the C version. */
    static final class Named
    {
        XmlDocument doc;
        final String source; // The name of the input, the base of the uris in a stylesheet.
        final boolean xmq;   // It was parsed from xmq, a stylesheet then gets its char entities replaced.
        Named(XmlDocument doc, String source, boolean xmq) { this.doc = doc; this.source = source; this.xmq = xmq; }
    }
    final java.util.Map<String, Named> named = new java.util.HashMap<>();
    String current_name;     // The name of the current document, null when it has none.
    byte[] input_bytes;      // The undecoded input file or stdin, null for -i content.

    static final String[] NOT_IMPLEMENTED = {
        "for-each", "statistics",
        "substitute-entity", "substitute-char-entities", "pa", "br", "heu",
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
            if (c.def != null && "xmqj".equals(c.def.category()) && !plan.hasGlobal("check-cli"))
            {
                // The commands only xmqj has (the parser generators) take the rest of the command
                // line, it was checked against the registry, they read their own arguments.
                List<String> tool = new ArrayList<>();
                tool.add(":" + c.name);
                for (CliNormalize.Part p : c.parts) tool.add(p.string());
                throw new Exit(Main.runTool(tool.toArray(new String[0])));
            }
            if (c.name.equals("complete"))
            {
                String complete_line = null, complete_point = null;
                for (CliNormalize.Part p : c.parts)
                {
                    if (p.name().equals("line")) complete_line = p.value();
                    else complete_point = p.value();
                }
                System.out.print(complete(complete_line, complete_point));
                throw new Exit(0);
            }
            if (!c.name.equals("parse") && !c.name.equals("commands"))
            {
                command(c.name, c.resource, c.parts);
                continue;
            }
            if (i == 0)
            {
                // The first parse, implicit or explicit, is the input.
                setupParse(c);
                if (as_name != null) uses_names = true;
                continue;
            }
            // A later :parse replaces the document, it has its own parse settings.
            Command pc = new Command();
            pc.name = "parse";
            pc.parse = new Cli();
            pc.parse.setupParse(c);
            if (pc.parse.as_name != null) uses_names = true;
            commands.add(pc);
        }
    }

    /** The input and the parse settings of a parse in the plan. */
    void setupParse(CliNormalize.Cmd c) throws Exit
    {
        if (c.name.equals("commands"))
        {
            // :commands parses the registry of the commands.
            in = XMQCliCommands.REGISTRY;
            in_is_content = true;
            in_format = "xmq";
            return;
        }
        for (CliNormalize.Part p : c.parts)
        {
            if (p.isArg()) in = p.value();
            else if (p.name().equals("content")) { in_is_content = true; in = p.value(); }
            else globalOption(p.name(), p.value());
        }
    }

    /** Compile the grammar of --ixml. */
    IxmlParser compileIxml() throws Exit
    {
        try
        {
            return IxmlParser.compile(ixml_source, ixml_all_parses);
        }
        catch (IllegalArgumentException e)
        {
            throw fail("xmq: " + e.getMessage());
        }
    }

    /** Parse the input of a later :parse, null when it could not be parsed. */
    XmlDocument parseNow() throws Exit
    {
        if (ixml_source == null)
        {
            loaded_content = readInput();
            return load(loaded_content, source());
        }
        byte[] b = readIxmlInput();
        IxmlParser ixml = compileIxml();
        if (b == null) return new XmlDocument();
        loaded_content = new String(b, StandardCharsets.UTF_8);
        return loadIxml(b, 0, b.length, ixml);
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

    // Like xmq_parse_buffer_text, the text is the document or the content of the implicit root.
    static void appendText(XmlDocument d, String text, String implicit_root)
    {
        XmlNode parent = d;
        if (implicit_root != null && !implicit_root.isEmpty())
        {
            XmlElement root = new XmlElement(implicit_root);
            d.setRootElement(root);
            parent = root;
        }
        parent.appendRaw(new XmlText(text));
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
        case "as" -> {
            if (!validName(value))
            {
                throw fail("xmq: the document name \"" + value + "\" must start with a letter, followed by letters, digits, - and _");
            }
            as_name = value;
        }
        case "xmq", "htmq" -> in_format = "xmq";
        case "xml" -> in_format = "xml";
        case "html" -> in_format = "html";
        case "text" -> in_format = "text";
        case "ixml" -> {
            if (value == null) throw fail("xmq: --ixml as an input format is not implemented in xmqj yet");
            grammar(value);
        }
        case "json" -> in_format = "json";
        case "clines" -> in_format = "clines";
        case "yaml" -> in_format = "yaml";
        case "root" -> implicit_root = value;
        case "ixml-engine", "list-library", "xml-of-ixml" ->
            throw fail("xmq: the global option " + optionString(name, value) + " is not implemented in xmqj yet");
        // Logging and things that do not change the result.
        case "debug", "verbose", "trace", "log-xmq", "progress", "yes", "force-download" -> { }
        case "ixml-all-parses" -> ixml_all_parses = true;
        case "permit-reading-files" -> permit(value, java.io.File.pathSeparatorChar, permissions::permitReading);
        case "permit-writing-files" -> permit(value, java.io.File.pathSeparatorChar, permissions::permitWriting);
        case "permit-env-var" -> permit(value, ',', permissions::permitEnvVar);
        case "default-collation" -> default_collation = value;
        case "default-element-namespace" -> default_element_namespace = value == null ? "" : value;
        case "ixml-fail-silent" -> ixml_fail_silent = true;
        case "select" -> select_xpath = value;
        case "replace" -> select_replace_content = false;
        case "replace-content" -> select_replace_content = true;
        case "unwrap" -> select_unwrap = true;
        case "on-error" -> select_on_error = value.equals("keep") ? 1 : value.equals("remove") ? 2 : 0;
        // The trace shows how the Earley parser of xmq works, xmqj has another parser.
        case "traceixml" -> throw fail("xmq: --traceixml is not implemented in xmqj, only in xmq");
        case "check-cli" -> check_cli = true;
        case "version" -> { System.out.println("xmqj"); throw new Exit(0); }
        // Like the C version built without any XMQ_NO_... define.
        case "features" -> { System.out.println("xmq-printing json yaml xslt xsd ixml html xpath31 xslt30"); throw new Exit(0); }
        default -> throw fail("xmq: unrecognized global option: '" + optionString(name, value)
                              + "'\nTry 'xmq --help' for more information");
        }
    }

    /** Permit every part of the list, an empty part is nothing. */
    private static void permit(String list, char separator, java.util.function.Consumer<String> permit)
    {
        for (String part : list.split(java.util.regex.Pattern.quote(String.valueOf(separator)))) if (!part.isEmpty()) permit.accept(part);
    }

    void grammar(String g) throws Exit
    {
        if (ixml_source != null) throw fail("You have already specified an ixml grammar!");
        if (g.startsWith("ixml:")) throw fail("xmq: library grammars (" + g + ") are not implemented in xmqj yet");
        try
        {
            ixml_source = Files.readString(Path.of(g), StandardCharsets.UTF_8);
        }
        catch (java.nio.charset.CharacterCodingException e)
        {
            // The file is there, but it is not utf8.
            throw fail("xmq: " + g + ": broken utf8");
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
        c.theme_spec = Env.get("XMQ_THEME");
        for (String n : NOT_IMPLEMENTED)
        {
            if (n.equals(c.name)) throw fail("xmq: the command " + c.name + " is not implemented in xmqj yet");
        }
        if (c.name.equals("to-json")) { c.compact = true; c.indent = 0; }
        if (c.name.equals("to-yaml")) c.indent = 2; // The default yaml output indentation.
        // The packages are needed when the stylesheet is compiled, wherever the options are.
        for (CliNormalize.Part p : parts)
        {
            if (!c.name.equals("transform") || p.isArg() || !p.name().equals("package")) continue;
            if (p.value() != null && !p.value().isEmpty()) loadPackages(c, p.value());
        }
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
            // Like C, the stylesheet is loaded and compiled when the command line is read,
            // unless it can refer to named documents, then it is compiled when it runs.
            String f = c.args.get(0);
            if (f.startsWith("xmq:")) c.xslt_ref = f.substring(4);
            else if (uses_names || !c.package_refs.isEmpty())
            {
                c.xslt_src = loadXsltSource(f);
                if (c.xslt_src == null) throw fail("xmq: bad argument \"" + f + "\" for command \"transform\"");
                c.xslt_file = f;
            }
            else if (!loadXslt(c, f)) throw fail("xmq: bad argument \"" + f + "\" for command \"transform\"");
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
        if (c.name.equals("to-xml") && value == null)
        {
            switch (name)
            {
            case "c14n" -> { if (c.c14n_mode < 0) c.c14n_mode = org.libxmq.imp.xml.XmlC14n.MODE_1_0; return; }
            case "exclusive" -> { c.c14n_mode = org.libxmq.imp.xml.XmlC14n.MODE_EXCLUSIVE_1_0; return; }
            case "c14n11" -> { c.c14n_mode = org.libxmq.imp.xml.XmlC14n.MODE_1_1; return; }
            case "with-comments" ->
            {
                if (c.c14n_mode < 0) c.c14n_mode = org.libxmq.imp.xml.XmlC14n.MODE_1_0;
                c.c14n_with_comments = true;
                return;
            }
            default -> { }
            }
        }
        if (c.name.equals("to-xml") && name.equals("inclusive-prefixes") && value != null)
        {
            c.c14n_inclusive_prefixes = value;
            return;
        }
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
        if (isXPath3(c.name) && value != null && xpath3Option(c, name, value)) return;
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
        if (c.name.equals("transform") && name.equals("docparam") && value != null)
        {
            // NAME@=FILE: the stylesheet reads the file with document() of its absolute path,
            // relative to the current directory and not to the stylesheet.
            int eq = value.indexOf('=');
            String key = value.substring(0, eq);
            String file = value.substring(eq + 1);
            boolean absolute = file.startsWith("/") || file.startsWith("\\") || (file.length() > 1 && file.charAt(1) == ':');
            String path = absolute ? file : System.getProperty("user.dir") + "/" + file;
            boolean sq = path.indexOf('\'') >= 0, dq = path.indexOf('"') >= 0;
            if (sq && dq)
            {
                throw fail("xmq: the file name of the parameter " + key + " cannot contain both single and double quotes");
            }
            char q = sq ? '"' : '\'';
            c.xslt_params.put(key, "document(" + q + path + q + ")");
            return;
        }
        if (c.name.equals("transform") && name.equals("output-dir") && value != null && !value.isEmpty())
        {
            c.output_dir = value;
            return;
        }
        if (c.name.equals("transform") && name.equals("package") && value != null && !value.isEmpty())
        {
            // They were read before the stylesheet, see loadPackages.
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
        if ((c.name.equals("quote-c") || c.name.equals("quote-json")) && name.equals("add-nl") && value == null) { c.add_nl = true; return; }
        if (c.name.equals("replace-entity") && (name.equals("with-file") || name.equals("with-text-file")))
        {
            // The file is the second argument, or in the older form the value: NAME --with-file=FILE
            c.with_file = name.equals("with-file") ? 1 : 2;
            c.with_file_value = value;
            return;
        }
        if ((c.name.equals("sign") || c.name.equals("verify")) && value != null)
        {
            switch (name)
            {
            case "key" -> { c.sign_key = value; return; }
            case "cert" -> { c.sign_cert = value; return; }
            case "after" -> { c.sign_after = value; return; }
            case "id-attr" -> { c.sign_id_attr = value; return; }
            default -> { }
            }
        }
        throw fail("xmq: option \"" + optionString(name, value) + "\" not available for command \"" + c.name + "\"");
    }

    // ------------------------------------------------------------ performing

    /** The options of a command, the parse options for :parse, like cli_command_options. */
    static XMQCliCommands.Option[] commandOptions(XMQCliCommands.Command d)
    {
        return d.name().equals("parse") ? XMQCliCommands.PARSE : d.options();
    }

    /** An option as shown in the help, like cli_option_left. */
    static String optionLeft(XMQCliCommands.Option o)
    {
        String s = o.shortName() != null ? "-" + o.shortName() + ", " : "";
        s += "--" + o.name();
        if (o.value() != null) s += o.optional() ? "[=" + o.value() + "]" : "=" + o.value();
        return s;
    }

    static String usage(XMQCliCommands.Command d, String name, String prefix)
    {
        boolean no_input = d.inputNone() || d.category().equals("parse");
        StringBuilder b = new StringBuilder(prefix + "xmq " + (no_input ? "" : "<input> ") + ":" + name + (d.resource() ? ":<name>" : ""));
        for (XMQCliCommands.Argument a : d.arguments()) b.append(a.optional() ? " [<" + a.name() + ">]" : " <" + a.name() + ">");
        if (CliNormalize.takesNamedParams(d)) b.append(" [NAME=VALUE|NAME:=VALUE|NAME@=FILE ...]");
        b.append(commandOptions(d).length > 0 ? " [options]" : "").append('\n');
        return b.toString();
    }

    /** The help of a command from the registry, like cli_print_command_help in xmq-cli.c. */
    static String commandHelp(XMQCliCommands.Command d)
    {
        StringBuilder b = new StringBuilder(usage(d, d.name(), "Usage: "));
        if (d.alias() != null) b.append(usage(d, d.alias(), "       "));
        b.append(d.text() != null ? d.text() : d.help()).append('\n');
        XMQCliCommands.Option[] options = commandOptions(d);
        if (options.length > 0)
        {
            b.append("Options:\n");
            int width = 0;
            for (XMQCliCommands.Option o : options) width = Math.max(width, optionLeft(o).length());
            for (XMQCliCommands.Option o : options)
            {
                String left = optionLeft(o);
                b.append("  ").append(left).append(" ".repeat(width - left.length())).append("  ").append(o.help()).append('\n');
            }
        }
        // The examples: what it does, then the command line indented below it.
        if (d.examples().length > 0) b.append("Examples:\n");
        for (XMQCliCommands.Example x : d.examples())
        {
            b.append("  ").append(x.help()).append("\n    ").append(x.command().replace("\n", "\n    ")).append('\n');
        }
        return b.toString();
    }

    /** The list of the commands in the general help, like cli_print_command_list. */
    static String commandList()
    {
        int width = 0;
        for (XMQCliCommands.Command d : XMQCliCommands.COMMANDS) width = Math.max(width, listLeft(d).length());
        StringBuilder b = new StringBuilder();
        for (XMQCliCommands.Command d : XMQCliCommands.COMMANDS)
        {
            String left = listLeft(d);
            b.append("  ").append(left).append(" ".repeat(width - left.length())).append("  ").append(d.help()).append('\n');
        }
        return b.toString();
    }

    static String listLeft(XMQCliCommands.Command d)
    {
        return ":" + d.name() + (d.resource() ? ":NAME" : "") + (d.alias() != null ? " :" + d.alias() : "");
    }

    /** Print an option for :complete, like cli_complete_options. */
    static void completeOptions(XMQCliCommands.Option[] options, String word, StringBuilder out)
    {
        for (XMQCliCommands.Option o : options)
        {
            String s = "--" + o.name() + (o.value() != null && !o.optional() ? "=" : "");
            if (s.startsWith(word)) out.append(s).append('\n');
        }
        for (XMQCliCommands.Option o : options)
        {
            if (o.shortName() == null) continue;
            String s = "-" + o.shortName();
            if (s.startsWith(word)) out.append(s).append('\n');
        }
    }

    /** :complete --line=LINE --point=N, like cli_complete in xmq-cli.c. */
    static String complete(String line, String point)
    {
        if (line == null) line = "";
        byte[] bytes = line.getBytes(StandardCharsets.UTF_8);
        long at = point != null ? atol(point) : bytes.length;
        if (at > bytes.length || at < 0) at = bytes.length;
        String prefix = new String(bytes, 0, (int)at, StandardCharsets.UTF_8);
        String word = "";
        String command = null;
        boolean first = true;
        int p = 0;
        while (p < prefix.length())
        {
            while (p < prefix.length() && prefix.charAt(p) == ' ') p++;
            if (p == prefix.length()) { word = ""; break; }
            int start = p;
            while (p < prefix.length() && prefix.charAt(p) != ' ') p++;
            if (p == prefix.length()) { word = prefix.substring(start); break; }
            String w = prefix.substring(start, p);
            if (!first && w.startsWith(":")) command = w.substring(1);
            first = false;
            p++;
            word = "";
        }
        StringBuilder out = new StringBuilder();
        if (word.startsWith(":"))
        {
            for (XMQCliCommands.Command d : XMQCliCommands.COMMANDS)
            {
                String s = ":" + d.name() + (d.resource() ? ":" : "");
                if (s.startsWith(word)) out.append(s).append('\n');
                if (d.alias() == null) continue;
                s = ":" + d.alias();
                if (s.startsWith(word)) out.append(s).append('\n');
            }
        }
        else if (word.startsWith("-"))
        {
            XMQCliCommands.Command d = null;
            if (command != null)
            {
                int colon = command.indexOf(':');
                d = CliNormalize.findCommand(colon >= 0 ? command.substring(0, colon) : command);
            }
            if (d != null) completeOptions(commandOptions(d), word, out);
            else if (command == null)
            {
                completeOptions(XMQCliCommands.GLOBAL, word, out);
                completeOptions(XMQCliCommands.PARSE, word, out);
            }
        }
        return out.toString();
    }

    /** Like atol: the leading digits, 0 if none. */
    static long atol(String s)
    {
        int i = 0;
        while (i < s.length() && s.charAt(i) == ' ') i++;
        boolean neg = i < s.length() && s.charAt(i) == '-';
        if (i < s.length() && (s.charAt(i) == '-' || s.charAt(i) == '+')) i++;
        long v = 0;
        while (i < s.length() && Character.isDigit(s.charAt(i))) v = v * 10 + (s.charAt(i++) - '0');
        return neg ? -v : v;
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
                XMQCliCommands.Command cmd = CliNormalize.findCommand(c.args.get(0));
                if (cmd == null)
                {
                    System.out.println("xmq: Unknown command " + c.args.get(0));
                    throw new Exit(1);
                }
                System.out.print(commandHelp(cmd));
                return;
            }
        }

        if (ixml_source != null)
        {
            performOnIxml();
            return;
        }
        String content = readInput();
        if (!lines)
        {
            performOn(content, null, 0, 0, null);
            return;
        }
        int start = 0;
        while (start < content.length())
        {
            int eol = content.indexOf('\n', start);
            int stop = eol < 0 ? content.length() : eol;
            performOn(content.substring(start, stop), null, 0, 0, null);
            start = stop + 1;
        }
        if (ixml_failed) throw new Exit(1);
    }

    /** Parse the input with the grammar of --ixml and run the commands. The parser reads the UTF-8
     * bytes of the input, so it can tell where they are invalid. With --lines each line is a slice
     * of the bytes. */
    void performOnIxml() throws Exit
    {
        byte[] b = readIxmlInput();
        IxmlParser ixml = compileIxml();
        if (b == null || !lines)
        {
            performOn(null, b, 0, b == null ? 0 : b.length, ixml);
        }
        else
        {
            // Like C, an empty input is one empty line.
            int start = 0;
            do
            {
                int stop = start;
                while (stop < b.length && b[stop] != '\n') stop++;
                performOn(null, b, start, stop, ixml);
                start = stop + 1;
            }
            while (start < b.length);
        }
        if (ixml_failed) throw new Exit(1);
    }

    /** The input as UTF-8, null if there is none. */
    byte[] readIxmlInput() throws Exit
    {
        if (no_input) return null;
        return in_is_content ? in.getBytes(StandardCharsets.UTF_8) : readInputBytes();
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

    /** Load the content and run the commands on it. The content is a String, or for ixml the
     * UTF-8 bytes start to stop of buf, then content is null and is only decoded if a command
     * needs the text. */
    void performOn(String content, byte[] buf, int start, int stop, IxmlParser ixml) throws Exit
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
        if (as_name != null && lines) throw fail("xmq: --as cannot be used with --lines");
        XmlDocument doc = buf != null ? loadIxml(buf, start, stop, ixml) : load(content, source);
        if (doc == null) throw new Exit(1);
        keepNamed(this, doc, content, source, ixml_source != null);
        String output = null;
        for (Command c : commands)
        {
            switch (c.name)
            {
            case "parse" -> {
                if (c.parse.select_xpath != null)
                {
                    if (!parseSelect(doc, c.parse)) throw new Exit(1);
                    continue;
                }
                doc = c.parse.parseNow();
                if (c.parse.ixml_failed) ixml_failed = true;
                if (doc == null) throw new Exit(1);
                content = c.parse.loaded_content;
                loaded_content = content;
                source = c.parse.source();
                yaml_input = c.parse.yaml_input;
                keepNamed(c.parse, doc, content, source, c.parse.ixml_source != null);
            }
            case "use" -> {
                // Like cmd_use in the C version.
                String name = c.args.isEmpty() ? "" : c.args.get(0);
                Named n = named.get(name);
                if (n == null) throw fail("xmq: there is no document named " + name);
                doc = n.doc;
                current_name = name;
                source = n.source;
            }
            case "delete" -> delete(doc, c.args.get(0));
            case "delete-entity" -> deleteEntity(doc, c.args.get(0));
            case "select" -> doc = select(doc, c.args.get(0));
            case "select3" -> doc = select3(doc, c, source);
            case "delete3" -> delete3(doc, c, source);
            case "replace3" -> replace3(doc, c, source);
            case "for-each3" -> forEach3(doc, c, source);
            case "add-root" -> doc = addRoot(doc, c.args.get(0));
            case "add" -> add(doc, c.args.get(0));
            case "replace-entity" -> replaceEntity(doc, c);
            case "expand-entities" -> expandEntities(doc, content, source);
            case "quote-c", "unquote-c", "quote-json", "unquote-json" -> doc = quote(doc, c);
            case "transform" -> doc = transform(doc, c, source);
            case "validate" -> { if (!validate(doc, c)) throw new Exit(1); }
            case "sign" -> sign(doc, c);
            case "verify" -> verify(doc, c);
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
                if (c.name.equals("to-xml") && c.c14n_mode >= 0)
                {
                    output = toCanonical(doc, c, content, source);
                }
                else
                {
                    output = to(doc, c);
                }
            }
            }
            // A command that makes a new document changes the named document, as in C where
            // the commands change the current document in place.
            if (current_name != null) named.get(current_name).doc = doc;
        }
    }

    /** After a parse: keep the document if the parse has --as, it becomes the current name. */
    void keepNamed(Cli p, XmlDocument doc, String content, String source, boolean ixml) throws Exit
    {
        current_name = p.as_name;
        if (p.as_name == null) return;
        if (named.containsKey(p.as_name)) throw fail("xmq: there is already a document named " + p.as_name);
        boolean xmq = !ixml && ("xmq".equals(p.in_format) || (p.in_format == null && content != null && isXmqContent(content)));
        named.put(p.as_name, new Named(doc, source, xmq));
    }

    /** The commands that work on the text of the content: tokenize and expand-entities. The
     * canonical xml needs the size of it. */
    boolean commandsNeedText()
    {
        for (Command c : commands)
        {
            if (c.name.equals("tokenize") || c.name.equals("expand-entities") || c.c14n_mode >= 0) return true;
        }
        return false;
    }

    /** Parse the UTF-8 bytes start to stop of buf with the grammar of --ixml. A rejected input is
     * output as a failure document, ixml(ixml:state=failed){info=...}, like in the C version, and
     * xmq exits with 1. */
    XmlDocument loadIxml(byte[] buf, int start, int stop, IxmlParser ixml) throws Exit
    {
        XmlDocument d = ixml.parseInputOrFailure(buf, start, stop, ixml_fail_silent);
        if (IxmlFailure.isFailure(d) || (ixml_fail_silent && d.rootElement() == null)) ixml_failed = true;
        return d;
    }

    XmlDocument load(String content, String source) throws Exit
    {
        if (content == null) return new XmlDocument();
        if ("text".equals(in_format))
        {
            XmlDocument d = new XmlDocument();
            appendText(d, content, implicit_root);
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
            XmlDocument d = Main.load(content, raw, source, trim_none, no_merge, format, implicit_root);
            loaded_format = format != null ? format : Main.detect_content_type(content);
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

    // ------------------------------------------------------------ parse --select

    /** The parse of the text of one element selected by :parse --select. */
    static class SelectParse
    {
        XmlNode node;        // The selected element.
        XmlDocument result;  // The parsed text, null if the parse failed.
        String error;        // Why the parse failed, or why the result cannot replace the element.
    }

    /** The nodes of a parse result that are put into the document: the children of the
     *  document node, without a doctype. Returns {the number of nodes, the number of elements}. */
    static int[] resultNodes(XmlDocument result, XmlNode[] first_element)
    {
        int n = 0, num_elements = 0;
        first_element[0] = null;
        for (XmlNode c = nodeFirstChild(result); c != null; c = nodeNext(c))
        {
            if (nodeKind(c) == DTD) continue;
            if (nodeKind(c) == ELEMENT)
            {
                if (first_element[0] == null) first_element[0] = c;
                num_elements++;
            }
            n++;
        }
        return new int[] { n, num_elements };
    }

    /** Why the parse result cannot replace the element (or its content), null if it can. */
    static String checkSelectResult(Cli p, XmlNode node, XmlDocument result)
    {
        XmlNode[] root = new XmlNode[1];
        int[] num = resultNodes(result, root);
        if (p.select_unwrap)
        {
            if (num[1] != 1 || num[0] != 1) return "--unwrap needs exactly one generated root element";
            // The attributes of the parser, eg ixml:state=ambiguous, tell about the parse and are not content.
            for (org.libxmq.imp.xml.XmlAttr a : ((org.libxmq.imp.xml.XmlElement)root[0]).attributes())
            {
                org.libxmq.imp.xml.XmlNs ns = nodeNs(attrNode(a));
                if (ns == null || !"http://invisiblexml.org/NS".equals(nsHref(ns)))
                {
                    return "--unwrap would lose the attributes of the generated root";
                }
            }
            return null;
        }
        if (!p.select_replace_content && nodeKind(nodeParent(node)) == DOCUMENT)
        {
            if (num[1] != 1) return "the root element can only be replaced by one element";
            for (XmlNode c = nodeFirstChild(result); c != null; c = nodeNext(c))
            {
                int k = nodeKind(c);
                if (k == TEXT || k == CDATA || k == ENTITY_REF)
                {
                    return "the root element cannot be replaced by text";
                }
            }
        }
        return null;
    }

    /** Put copies of the result into the document: in place of the element, in place of its
     *  content, or with --unwrap the children of the generated root in place of its content. */
    static void applySelectResult(Cli p, XmlDocument doc, XmlNode node, XmlDocument result)
    {
        XmlNode from = result;
        if (p.select_unwrap)
        {
            XmlNode[] root = new XmlNode[1];
            resultNodes(result, root);
            from = root[0];
        }
        if (p.select_replace_content)
        {
            while (nodeFirstChild(node) != null) nodeFree(nodeFirstChild(node));
        }
        for (XmlNode c = nodeFirstChild(from); c != null; c = nodeNext(c))
        {
            if (nodeKind(c) == DTD) continue;
            XmlNode copy = nodeCopy(doc, c, true);
            if (p.select_replace_content) nodeAddChild(node, copy);
            else nodeAddPrevSibling(node, copy);
            if (nodeKind(copy) == ELEMENT) nodeReconcileNs(copy);
        }
        if (!p.select_replace_content) nodeFree(node);
    }

    /** The name of a selected element for a message, with its line when it is known. */
    static String nodeWhere(XmlNode node)
    {
        int line = nodeLine(node);
        return line > 0 ? nodeName(node) + " (line " + line + ")" : nodeName(node);
    }

    static String stripNewlines(String s)
    {
        int len = s.length();
        while (len > 0 && s.charAt(len - 1) == '\n') len--;
        return s.substring(0, len);
    }

    /** Parse the text of one selected element with the parser of p, the error is set on failure. */
    static void parseSelected(Cli p, IxmlParser ixml, SelectParse sp) throws Exit
    {
        String text = nodeStringValue(sp.node);
        String source = nodeName(sp.node);
        if (ixml != null)
        {
            XmlDocument d = ixml.parseInputOrFailure(text, false);
            if (IxmlFailure.isFailure(d))
            {
                XmlNode info = null;
                for (XmlNode c = nodeFirstChild(d.rootElement()); c != null; c = nodeNext(c))
                {
                    if (nodeKind(c) == ELEMENT && nodeName(c).equals("info")) { info = c; break; }
                }
                sp.error = info != null ? nodeStringValue(info) : "the text could not be parsed";
                return;
            }
            sp.result = d;
            return;
        }
        if ("text".equals(p.in_format))
        {
            XmlDocument d = new XmlDocument();
            appendText(d, text, p.implicit_root);
            sp.result = d;
            return;
        }
        try
        {
            sp.result = Main.load(text, null, source, p.trim_none, p.no_merge, p.in_format, p.implicit_root);
            if (sp.result != null && p.trim_heuristic) XmlTrim.trimWhitespace(sp.result);
            if (sp.result == null) sp.error = "the text could not be parsed";
        }
        catch (ParseException e)
        {
            sp.error = stripNewlines(XMQ.printException(e));
        }
    }

    /** :parse --select=XPATH parses the text of every selected element on its own, like
     *  cmd_parse_select in xmq-cli.c. All texts are parsed before the document is changed, so
     *  with --on-error=fail (the default) a failure leaves the document as it was. */
    boolean parseSelect(XmlDocument doc, Cli p) throws Exit
    {
        Object r;
        try
        {
            r = compileXPath(doc, p.select_xpath).evaluate(doc, null);
        }
        catch (XPathException e)
        {
            throw fail("xmq: bad xpath " + p.select_xpath + ": " + e.getMessage());
        }
        if (!(r instanceof List<?> list))
        {
            System.err.print("xmq: :parse --select=" + p.select_xpath + " does not select elements\n");
            return false;
        }
        List<SelectParse> parses = new ArrayList<>();
        Object selected_marker = new Object();
        boolean ok = true;
        for (Object o : list)
        {
            SelectParse sp = new SelectParse();
            sp.node = (XmlNode)o;
            parses.add(sp);
            if (!ok) continue;
            if (nodeKind(sp.node) != ELEMENT)
            {
                System.err.print("xmq: :parse --select=" + p.select_xpath + " selects a node that is not an element\n");
                ok = false;
            }
            nodeSetUserData(sp.node, selected_marker);
        }
        for (int i = 0; i < parses.size() && ok; i++)
        {
            for (XmlNode q = nodeParent(parses.get(i).node); q != null; q = nodeParent(q))
            {
                if (nodeUserData(q) == selected_marker)
                {
                    System.err.print("xmq: :parse --select=" + p.select_xpath + " selects " + nodeWhere(parses.get(i).node)
                                     + " inside another selected element\n");
                    ok = false;
                    break;
                }
            }
        }
        for (SelectParse sp : parses) if (nodeUserData(sp.node) == selected_marker) nodeSetUserData(sp.node, null);

        // Parse every text before anything is changed.
        IxmlParser ixml = ok && p.ixml_source != null ? p.compileIxml() : null;
        int num_failed = 0;
        for (int i = 0; i < parses.size() && ok; i++)
        {
            SelectParse sp = parses.get(i);
            parseSelected(p, ixml, sp);
            if (sp.error == null)
            {
                String why = checkSelectResult(p, sp.node, sp.result);
                if (why != null)
                {
                    sp.error = why;
                    sp.result = null;
                }
            }
            if (sp.error != null) num_failed++;
        }

        // Report the failures, with fail nothing is changed.
        for (int i = 0; i < parses.size() && ok; i++)
        {
            SelectParse sp = parses.get(i);
            if (sp.error == null) continue;
            String what = p.select_on_error == 1 ? "kept" : p.select_on_error == 2 ? "removed" : "failed";
            System.err.print("xmq: :parse --select " + what + " " + nodeWhere(sp.node) + ": " + sp.error + "\n");
        }
        if (num_failed > 0 && p.select_on_error == 0) ok = false;
        if (ok)
        {
            for (SelectParse sp : parses)
            {
                if (sp.result != null) applySelectResult(p, doc, sp.node, sp.result);
                else if (p.select_on_error == 2) nodeFree(sp.node);
            }
        }
        return ok;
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
            c.xsd = Validate.compile(doq, permissions, Cli::xsdParseMessage, arg);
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
            XmlDocument d = Main.load(content, b, path, true, false, null, null);
            // The url is the base of the relative uris in a stylesheet or schema, in the C
            // version the source name that xmqParseFileWithType sets (xmq_doc_base_url).
            // Stdin has none, then they are relative to the current directory.
            if (d != null) d.setUrl("-".equals(path) ? null : path);
            return d;
        }
        catch (ParseException e)
        {
            String text = XMQ.printException(e);
            String type = Main.detect_content_type(content);
            // The parsers of xml and html print their errors, the error of the others is that of
            // the document in the C version, where it ends with one newline.
            if ("xml".equals(type) || "html".equals(type)) System.err.print(text);
            else error[0] = text.endsWith("\n\n") ? text.substring(0, text.length() - 1) : text;
            return null;
        }
    }

    /** Like load_xslt in the C version. */
    boolean loadXslt(Command c, String file) throws Exit
    {
        XmlDocument src = loadXsltSource(file);
        if (src == null) return false;
        return compileXslt(c, src, List.of());
    }

    /** Whether the file name has the extension of a stylesheet or of a document that xmq reads. */
    static boolean isPackageFileName(String name)
    {
        for (String e : new String[] { ".xsl", ".xslt", ".xslq", ".xml", ".xmq", ".json" })
        {
            if (name.length() > e.length() && name.endsWith(e)) return true;
        }
        return false;
    }

    static boolean isPackageDoc(XmlDocument doc)
    {
        XmlElement root = doc.rootElement();
        return root != null && XSL_NS.equals(org.libxmq.imp.xml.XmlDomApi.nodeNsUri(root)) && root.name().equals("package");
    }

    /** --package=FILE or --package=DIR, a directory gives all packages in it, in the order of their
        names. Only the files with the extensions of stylesheets and documents are read. Like
        load_packages in the C version. */
    static void loadPackages(Command c, String path) throws Exit
    {
        if (path.startsWith("xmq:"))
        {
            // A document of :parse --as, found when the transform runs.
            c.package_refs.add(path.substring(4));
            return;
        }
        java.io.File file = new java.io.File(path);
        if (!file.exists()) throw fail("xmq: " + path + ": no such file or directory");
        if (!file.isDirectory())
        {
            XmlDocument doc = loadXsltSource(path);
            if (doc == null) throw new Exit(1);
            if (!isPackageDoc(doc)) throw fail("xmq: " + path + " is not an xsl:package");
            c.packages.add(doc);
            return;
        }
        String[] names = file.list();
        if (names == null) throw fail("xmq: " + path + ": cannot read the directory");
        // The order of the bytes, like strcmp.
        java.util.Arrays.sort(names, (a, b) -> java.util.Arrays.compareUnsigned(a.getBytes(StandardCharsets.UTF_8), b.getBytes(StandardCharsets.UTF_8)));
        for (String name : names)
        {
            if (name.startsWith(".") || !isPackageFileName(name) || !new java.io.File(file, name).isFile()) continue;
            XmlDocument doc = loadXsltSource(path + "/" + name);
            if (doc == null) throw new Exit(1);
            if (isPackageDoc(doc)) c.packages.add(doc);
        }
    }

    /** The parsed stylesheet, like load_xslt_doc in the C version, null when it cannot be parsed. */
    static XmlDocument loadXsltSource(String file)
    {
        boolean[] xmq = new boolean[1];
        String[] error = new String[1];
        XmlDocument src = loadForXslt(file, xmq, error);
        if (src == null)
        {
            System.err.print((error[0] != null ? error[0] : "xmq: parse error") + "\n");
            return null;
        }
        if (xmq[0])
        {
            // We want to be able to use char entities in the xslq by default.
            // So we replace any explicit &#10; with actual newlines etc.
            XmlNode root = src.firstChild();
            if (root != null) XsltSupport.substituteCharEntities(src, root);
        }
        return src;
    }

    /** A name starts with an ascii letter, followed by letters, digits, - and _. */
    static boolean validName(String name)
    {
        return name != null && name.matches("[A-Za-z][A-Za-z0-9_-]*");
    }

    /** A copy of the document with the url, like cli_copy_doc in the C version. */
    static XmlDocument copyDoc(XmlDocument src, String url)
    {
        XmlDocument dom = new XmlDocument();
        if (src.version() != null) dom.setVersion(src.version());
        if (src.encoding() != null) dom.setEncoding(src.encoding());
        String u = src.url() != null ? src.url() : url;
        if (u != null && !u.equals("-")) dom.setUrl(u);
        for (XmlNode n = src.firstChild(); n != null; n = n.next())
        {
            org.libxmq.imp.xml.XmlDomApi.nodeAppendChild(dom, org.libxmq.imp.xml.XmlDomApi.nodeCopy(dom, n, true));
        }
        return dom;
    }

    /** A copy of the named document for xmq:NAME, null with a message when there is none. */
    XmlDocument namedCopy(String name)
    {
        Named n = named.get(name);
        if (n == null)
        {
            System.err.print("xmq: there is no document named " + name + "\n");
            return null;
        }
        return copyDoc(n.doc, n.source);
    }

    /** Compile the stylesheet of a transform that refers to named documents, like cli_compile_later. */
    void compileLater(Command c) throws Exit
    {
        XmlDocument src = c.xslt_src;
        String what = c.xslt_file;
        if (c.xslt_ref != null)
        {
            src = namedCopy(c.xslt_ref);
            if (src == null) throw new Exit(1);
            if (named.get(c.xslt_ref).xmq)
            {
                XmlNode root = src.firstChild();
                if (root != null) XsltSupport.substituteCharEntities(src, root);
            }
            what = "xmq:" + c.xslt_ref;
        }
        List<XmlDocument> packages = new ArrayList<>();
        for (String name : c.package_refs)
        {
            XmlDocument doc = namedCopy(name);
            if (doc == null) throw new Exit(1);
            if (!isPackageDoc(doc)) throw fail("xmq: xmq:" + name + " is not an xsl:package");
            packages.add(doc);
        }
        if (!compileXslt(c, src, packages)) throw fail("xmq: the stylesheet " + what + " cannot be compiled");
    }

    static final String XSL_NS = "http://www.w3.org/1999/XSL/Transform";

    /** Whether the stylesheet has the version 2.0 or later, like xmq_xslt_is_later in the C version. */
    static boolean isLaterXslt(XmlDocument src)
    {
        XmlNode root = src.firstChild();
        while (root != null && !(root instanceof XmlElement)) root = root.next();
        if (root == null) return false;
        boolean is_xsl = XSL_NS.equals(org.libxmq.imp.xml.XmlDomApi.nodeNsUri(root));
        if (is_xsl && root.name().equals("package")) return true;
        org.libxmq.imp.xml.XmlAttr version = org.libxmq.imp.xml.XmlDomApi.nodeGetAttr(root, "version", is_xsl ? null : XSL_NS);
        if (version == null) return false;
        java.util.regex.Matcher m = java.util.regex.Pattern.compile("^\\s*([0-9]+)").matcher(version.value());
        return m.find() && new java.math.BigInteger(m.group(1)).compareTo(java.math.BigInteger.TWO) >= 0;
    }

    /** Compile the stylesheet of the transform with its packages and the named ones, like cli_compile_xslt
        in the C version. The version decides the engine. Returns false after a message. */
    boolean compileXslt(Command c, XmlDocument src, List<XmlDocument> named_packages) throws Exit
    {
        List<XmlDocument> packages = new ArrayList<>(c.packages);
        packages.addAll(named_packages);
        java.util.function.Function<String, XmlDocument> named = uses_names ? this::namedCopy : null;
        // The engine reads the files, the loader only the documents xmq:NAME.
        if (named != null) permissions.setLoaderPrefix("xmq:");
        if (isLaterXslt(src))
        {
            c.xslt30 = org.libxmq.imp.xml.xslt30.Xslt30Command.compile(src, packages,
                named == null ? null : uri -> namedLoaded(named.apply(uri.substring(4)), uri), permissions,
                m -> System.err.print(m));
            return c.xslt30 != null;
        }
        c.xslt_permissions = permissions.copy();
        c.xslt_permissions.addNamed(src.url());
        c.xslt = compileXslt1(src, named, c.xslt_permissions);
        if (c.xslt == null) return false;
        if (!packages.isEmpty()) throw fail("xmq: --package needs a stylesheet of version 2.0 or later");
        return true;
    }

    /** The document of an uri in a stylesheet, those of xmq:NAME come from named, which can be null. */
    static XmlDocument loadUri(java.util.function.Function<String, XmlDocument> named, org.libxmq.imp.xml.libxslt1.Stylesheet style, FilePermissions permissions, String uri, int type)
    {
        return named != null && uri != null && uri.startsWith("xmq:")
            ? namedLoaded(named.apply(uri.substring(4)), uri) : xsltLoader(style, permissions, uri, type);
    }

    /** Like xmqCompileXslt(stylesheet, settings) in the C version for the version 1.0. */
    static org.libxmq.imp.xml.libxslt1.Stylesheet compileXslt1(XmlDocument src, java.util.function.Function<String, XmlDocument> named, FilePermissions permissions)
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
        settings.loader = (uri, type) -> loadUri(named, style[0], permissions, uri, type);
        // xmq_xslt_may_write
        settings.may_write = file ->
        {
            if (FilePermissions.permitsWriting(permissions, file, null)) return true;
            System.err.print("xmq: " + file + " cannot be written without --permit-writing-files\n");
            return false;
        };
        style[0] = org.libxmq.imp.xml.libxslt1.Xslt.compile(dom, settings);
        return style[0];
    }

    /** The document of xmq:NAME has the uri as its url, like the documents of a loader in C. */
    static XmlDocument namedLoaded(XmlDocument d, String uri)
    {
        if (d != null) d.setUrl(uri);
        return d;
    }

    /** Like xmq_xslt_loader in the C version. */
    static XmlDocument xsltLoader(org.libxmq.imp.xml.libxslt1.Stylesheet style, FilePermissions permissions, String uri, int type)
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
        FilePermissions.Kind kind = type == org.libxmq.imp.xml.libxslt1.Settings.LOAD_DOCUMENT ? FilePermissions.Kind.DOCUMENT : FilePermissions.Kind.INCLUDE;
        if (!FilePermissions.permitsReading(permissions, kind, path))
        {
            System.err.print("xmq: " + path + " cannot be read without --permit-reading-files\n");
            return null;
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
    XmlDocument transform(XmlDocument doc, Command c, String source) throws Exit
    {
        if (c.xslt == null && c.xslt30 == null && (c.xslt_src != null || c.xslt_ref != null)) compileLater(c);
        if (c.xslt30 != null)
        {
            // The base of the uris in the document is its name, which can be a file name.
            String old_url = doc.url();
            doc.setUrl("-".equals(source) ? null : source);
            XmlDocument out = c.xslt30.transform(doc, c.xslt_params, c.output_dir);
            doc.setUrl(old_url);
            if (out == null) throw new Exit(1);
            XsltSupport.replaceTransformMarkers(out, source);
            return out;
        }
        if (c.output_dir != null) throw fail("xmq: --output-dir needs a stylesheet of version 2.0 or later");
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
        c.xslt_permissions.setSource(source);
        XmlDocument result = org.libxmq.imp.xml.libxslt1.Transform.applyStylesheet(c.xslt, doc, params.length == 0 ? null : params, null);
        // In XSLT 1.0 a document that cannot be read is only a warning, but a refused file is an error.
        if (c.xslt_permissions.takeRefused()) result = null;
        doc.setUrl(url);
        // A transform that fails, eg xsl:message(terminate=yes) or a dynamic error, has printed
        // its messages already; it stops the commands with the exit code 1.
        if (result == null) throw new Exit(1);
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

    /** The default element namespace of the xpath commands (cli_default_element_namespace), null or "" for none. */
    String defaultElementNamespace(XmlDocument doc)
    {
        XmlElement root = doc.rootElement();
        if (default_element_namespace != null || root == null) return default_element_namespace;
        for (XmlNs ns : root.nsDefs())
        {
            if (ns.prefix() == null || ns.prefix().isEmpty()) return ns.uri();
        }
        return null;
    }

    /** Compile the xpath of a command with the default element namespace of the command line:
        --default-element-namespace=URI when given ("" for none), else the default namespace of
        the root element, like cli_xpath in xmq-cli.c. */
    XPath compileXPath(XmlDocument doc, String xpath) throws XPathException
    {
        String den = defaultElementNamespace(doc);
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
        if (result instanceof String str)
        {
            // A string, eg string(/r) or concat(...), is the text of the result.
            out.appendRaw(new XmlText(str));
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
            // Declare the namespaces that the node uses but that were declared on its ancestors.
            nodeReconcileNs(nodes.get(i));
        }
        return out;
    }

    // ------------------------------------------------------------ XPath 3.1

    /** The commands that evaluate XPath 3.1. */
    static boolean isXPath3(String name)
    {
        return name.equals("select3") || name.equals("delete3") || name.equals("replace3") || name.equals("for-each3");
    }

    /** The parameters NAME=VALUE, NAME:=VALUE and NAME@=FILE and the options of an XPath 3.1 command
        (parse_param_option and parse_doc_param in xmq-cli.c). */
    static boolean xpath3Option(Command c, String name, String value) throws Exit
    {
        int eq = value.indexOf('=');
        String key = eq < 0 ? null : value.substring(0, eq);
        switch (name)
        {
        case "param" -> c.xslt_params.put(key, value.substring(eq + 1));
        // A string literal, a ' in it is doubled.
        case "stringparam" -> c.xslt_params.put(key, "'" + value.substring(eq + 1).replace("'", "''") + "'");
        case "docparam" -> {
            // The file is read here, as xmq reads any input, and doc('xmq-param:NAME') returns it.
            String file = value.substring(eq + 1);
            String error;
            XmlDocument d = null;
            try
            {
                byte[] b = Files.readAllBytes(Path.of(file));
                d = Main.load(new String(b, StandardCharsets.UTF_8), b, file, true, false, null, null);
                error = "";
            }
            catch (IOException e)
            {
                error = "xmq: " + file + ": No such file or directory\n";
            }
            catch (ParseException e)
            {
                error = tokenizeError(e).stripTrailing() + "\n";
            }
            if (d == null) throw fail("xmq: cannot read the file \"" + file + "\" of the parameter " + key + (error.isEmpty() ? "" : ": " + error));
            d.setUrl(null);
            c.param_docs.put("xmq-param:" + key, d);
            c.xslt_params.put(key, "doc('xmq-param:" + key + "')");
        }
        case "shell" -> c.shell = value;
        default -> { return false; }
        }
        return true;
    }

    /** The path as a URI path: backslashes become slashes and the characters that a URI does not
        allow are escaped (select3_uri_path). */
    static String uriPath(String path)
    {
        StringBuilder b = new StringBuilder();
        for (byte x : path.getBytes(StandardCharsets.UTF_8))
        {
            char ch = x == '\\' ? '/' : (char)(x & 0xFF);
            boolean plain = isAsciiAlnum(ch) || "-._~/:!$&'()*+,;=@".indexOf(ch) >= 0;
            if (plain) b.append(ch);
            else b.append(String.format("%%%02X", (int)ch));
        }
        return b.toString();
    }

    private static boolean isAsciiAlnum(char ch)
    {
        return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
    }

    /** Evaluate the XPath 3.1 expression of the command with the document as context item, the
        prefixes of the root element, the parameters, the default collation and the current directory
        as static base URI. With maps_as_elements a map or an array becomes elements (D90).
        (cli_xpath3) */
    List<XPath31Query.Item> xpath3(XmlDocument doc, Command c, String source, boolean maps_as_elements) throws Exit
    {
        XPath31Query q = new XPath31Query();
        q.mapsAsElements = maps_as_elements;
        // fn:transform reads the stylesheets from files.
        q.setTransform(org.libxmq.imp.xml.xslt30.Xslt30Transform.FROM_FILES);
        q.setPermissions(permissions);
        permissions.setSource(source);
        java.util.Map<String, String> prefixes = new java.util.HashMap<>();
        if (doc.rootElement() != null)
        {
            for (XmlNs ns : doc.rootElement().nsDefs())
            {
                if (ns.prefix() == null || ns.prefix().isEmpty() || prefixes.size() >= 64) continue;
                q.addNamespace(ns.prefix(), ns.uri());
                prefixes.put(ns.prefix(), ns.uri());
            }
        }
        if (c.xslt_params.size() > 64) throw fail("xmq: " + c.name + " takes at most 64 parameters");
        for (var e : c.xslt_params.entrySet())
        {
            String name = e.getKey();
            int colon = name.indexOf(':');
            String uri = colon < 0 ? null : prefixes.get(name.substring(0, colon));
            if (colon >= 0 && uri == null)
            {
                throw fail("xmq: the prefix of the parameter " + name + " is not declared on the root element");
            }
            q.addVariable(uri, name.substring(colon + 1), e.getValue());
        }
        for (var e : c.param_docs.entrySet()) q.addDocument(e.getKey(), e.getValue());
        String cwd = System.getProperty("user.dir");
        String base = "file://" + (cwd.startsWith("/") ? "" : "/") + uriPath(cwd);
        q.setStaticContext(base.endsWith("/") ? base : base + "/", default_collation, defaultElementNamespace(doc));
        // The input document has the URI of its file during the evaluation.
        doc.setUrl(source.equals("-i argument") || source.equals("stdin") ? null : uriPath(source));
        String xpath = c.args.get(0);
        try
        {
            return q.evaluate(xpath, doc);
        }
        catch (XPath31Error e)
        {
            if (e.notImplemented) throw fail("xmq: " + c.name + " does not implement " + e.text + " yet");
            if (e.line == 0) throw fail("XPath error : " + e.code + " " + e.text);
            // Like the error of select, the line of the expression with a ^ below the error.
            String line = xpath.split("\n", -1)[e.line - 1];
            throw fail("XPath error : " + e.code + " " + e.text + "\n" + line + "\n" + " ".repeat(e.col - 1) + "^");
        }
        finally
        {
            doc.setUrl(null);
        }
    }

    /** Copy n, or the children of a document node, the last child first (cli_copy_backwards). */
    static void copyBackwards(XmlDocument out, List<XmlNode> copies, XmlNode n)
    {
        if (nodeKind(n) != DOCUMENT)
        {
            copies.add(nodeCopy(out, n, true));
            return;
        }
        for (XmlNode c = nodeLastChild(n); c != null; c = nodePrev(c)) copies.add(nodeCopy(out, c, true));
    }

    /** select3 xpath: a new document with the result, like cmd_select3 in xmq-cli.c. */
    XmlDocument select3(XmlDocument doc, Command c, String source) throws Exit
    {
        List<XPath31Query.Item> items = xpath3(doc, c, source, true);
        // A function has no place in a document (maps and arrays are elements).
        for (XPath31Query.Item it : items)
        {
            if (it.node == null && it.type.equals("function(*)")) throw fail("xmq: select3 cannot put a function in the result");
        }
        // The items are handled from the last to the first, so that a selected node is taken out of
        // the copy of a selected ancestor. The same node can be selected twice.
        XmlDocument out = new XmlDocument();
        List<XmlNode> copies = new ArrayList<>();
        for (int i = items.size() - 1; i >= 0; i--)
        {
            XmlNode n = items.get(i).node;
            if (n == null)
            {
                // A run of adjacent atomic values becomes one text with the values separated by a
                // space, as in the sequence normalization of serialization 3.1.
                int first = i;
                while (first > 0 && items.get(first - 1).node == null) first--;
                StringBuilder b = new StringBuilder();
                for (int j = first; j <= i; j++) b.append(j > first ? " " : "").append(items.get(j).string);
                copies.add(nodeNewText(out, b.toString()));
                i = first;
            }
            else if (nodeKind(n) == ATTRIBUTE)
            {
                XmlNode e = nodeNewElement(out, nodeName(n), null);
                for (XmlNode k = nodeFirstChild(n); k != null; k = nodeNext(k)) nodeAppendChild(e, nodeCopy(out, k, true));
                copies.add(e);
            }
            else if (nodeKind(n) != NAMESPACE)
            {
                copyBackwards(out, copies, n);
                if (nodeKind(n) != DOCUMENT && nodeParent(n) != null) nodeUnlink(n);
            }
        }
        for (int i = copies.size() - 1; i >= 0; i--) out.appendRaw(copies.get(i));
        return out;
    }

    /** Every item of the result must be a node, else the error names the first other item
        (cli_xpath3_only_nodes). */
    static void onlyNodes(Command c, List<XPath31Query.Item> items) throws Exit
    {
        for (XPath31Query.Item it : items)
        {
            if (it.node == null) throw fail("xmq: " + c.name + " needs nodes, the result has the " + it.type + " " + it.string);
        }
    }

    /** The nodes of the result in document order without duplicates, without the document node and
        the namespace nodes, which cannot be changed (cli_xpath3_changeable_nodes). */
    static List<XmlNode> changeableNodes(List<XPath31Query.Item> items)
    {
        java.util.Set<XmlNode> seen = java.util.Collections.newSetFromMap(new java.util.IdentityHashMap<>());
        List<XmlNode> nodes = new ArrayList<>();
        for (XPath31Query.Item it : items)
        {
            int k = nodeKind(it.node);
            if (k != DOCUMENT && k != NAMESPACE && seen.add(it.node)) nodes.add(it.node);
        }
        nodes.sort(org.libxmq.imp.xml.XmlDomApi::nodeCompareOrder);
        return nodes;
    }

    /** delete3 xpath: remove the nodes in reverse document order, the deeper nodes first. */
    void delete3(XmlDocument doc, Command c, String source) throws Exit
    {
        List<XPath31Query.Item> items = xpath3(doc, c, source, false);
        onlyNodes(c, items);
        List<XmlNode> nodes = changeableNodes(items);
        for (int i = nodes.size() - 1; i >= 0; i--) unlink(nodes.get(i));
    }

    /** replace3 xpath text: in reverse document order, so that a node inside another matched node is
        replaced before the content of the outer node replaces it. */
    void replace3(XmlDocument doc, Command c, String source) throws Exit
    {
        List<XPath31Query.Item> items = xpath3(doc, c, source, false);
        onlyNodes(c, items);
        List<XmlNode> nodes = changeableNodes(items);
        for (int i = nodes.size() - 1; i >= 0; i--) nodeSetContent(nodes.get(i), c.args.get(1));
    }

    /** for-each3 xpath --shell=COMMAND: in the order of the result, an attribute runs the command for
        its element and the exit code of the command is not checked. */
    void forEach3(XmlDocument doc, Command c, String source) throws Exit
    {
        if (c.shell == null) throw fail("xmq: for-each3 expects --shell=<command>");
        List<XPath31Query.Item> items = xpath3(doc, c, source, false);
        onlyNodes(c, items);
        for (XPath31Query.Item it : items)
        {
            XmlNode n = it.node;
            while (n != null && nodeKind(n) != ELEMENT) n = nodeParent(n);
            if (n != null) invokeShell(n, c.shell);
        }
    }

    /** The text of the node, with TODO for an entity (append_text_node). */
    private static void appendText(StringBuilder b, XmlNode n)
    {
        int k = nodeKind(n);
        if (k == TEXT || k == CDATA) b.append(nodeContent(n));
        else if (k == ENTITY_REF) b.append("TODO");
        else if (k == ELEMENT) for (XmlNode c = nodeFirstChild(n); c != null; c = nodeNext(c)) appendText(b, c);
    }

    /** The content of ${name} for the element: its name for .., its text for ., otherwise the text of
        its children with the name (grab_content). */
    private static String grabContent(XmlNode n, String name)
    {
        if (name.equals("..")) return nodeName(n);
        StringBuilder b = new StringBuilder();
        if (name.equals(".")) appendText(b, n);
        else
        {
            for (XmlNode i = nodeFirstChild(n); i != null; i = nodeNext(i))
            {
                if (!name.equals(nodeName(i))) continue;
                for (XmlNode j = nodeFirstChild(i); j != null; j = nodeNext(j)) if (nodeKind(j) == TEXT) b.append(nodeContent(j));
            }
        }
        return b.toString();
    }

    /** Run the command with /bin/sh. Every ${name} in it is an environment variable with the content
        of the name, whose bytes that are not allowed in a variable become _ (invoke_shell). */
    static void invokeShell(XmlNode n, String command) throws Exit
    {
        if (System.getProperty("os.name").startsWith("Windows"))
        {
            throw fail("Not implemented invoke_shell on windows.");
        }
        java.util.Map<String, String> vars = new java.util.LinkedHashMap<>();
        StringBuilder cmd = new StringBuilder();
        int from = 0;
        for (int i = command.indexOf("${"); i >= 0; i = command.indexOf("${", from))
        {
            int stop = command.indexOf('}', i);
            if (stop < 0) break;
            String name = command.substring(i + 2, stop);
            StringBuilder safe = new StringBuilder();
            for (byte x : name.getBytes(StandardCharsets.UTF_8))
            {
                char ch = (char)(x & 0xFF);
                safe.append(isAsciiAlnum(ch) ? ch : '_');
            }
            vars.put(safe.toString(), grabContent(n, name));
            cmd.append(command, from, i).append("${").append(safe).append('}');
            from = stop + 1;
        }
        cmd.append(command.substring(from));
        // The command has no stdin, as in C where it is closed.
        ProcessBuilder pb = new ProcessBuilder("/bin/sh", "-c", "exec /bin/sh -c \"$1\" 0<&-", "sh", cmd.toString());
        if (Daemon.active()) Daemon.prepare(pb);
        else pb.inheritIO().redirectInput(ProcessBuilder.Redirect.PIPE);
        pb.environment().putAll(vars);
        try
        {
            Process p = pb.start();
            p.getOutputStream().close();
            if (Daemon.active())
            {
                // The output of the daemon is not that of the caller.
                Thread err = new Thread(() -> copyOutput(p.getErrorStream(), System.err));
                err.start();
                copyOutput(p.getInputStream(), System.out);
                err.join();
            }
            p.waitFor();
        }
        catch (IOException | InterruptedException e)
        {
            System.err.println("Execve failed:: " + e.getMessage());
        }
    }

    private static void copyOutput(java.io.InputStream from, java.io.PrintStream to)
    {
        try
        {
            from.transferTo(to);
            to.flush();
        }
        catch (IOException e)
        {
            // The process or the caller is gone.
        }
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
        String arg = c.with_file_value != null ? c.with_file_value : c.args.get(1);
        String text = arg;
        XmlNode tree = null;
        try
        {
            if (c.with_file == 2) text = Files.readString(Path.of(arg), StandardCharsets.UTF_8);
            if (c.with_file == 1)
            {
                XmlDocument d = Main.load(Files.readString(Path.of(arg), StandardCharsets.UTF_8), arg, true, false);
                if (d == null) throw new Exit(1);
                // The document node stands for all its nodes but a doctype.
                tree = d;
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

    // quote-c, unquote-c, quote-json and unquote-json: replace the document with its text content quoted or unquoted.
    XmlDocument quote(XmlDocument doc, Command c)
    {
        StringBuilder text = new StringBuilder();
        for (XmlNode n = doc.firstChild(); n != null; n = n.next()) text.append(n.textContent());
        String s = text.toString();
        String value = switch (c.name)
        {
        case "quote-c" -> CQuote.quote(s, true);
        case "unquote-c" -> unquote(s, CQuote::unescape, "[Not a valid C escaped string]");
        case "quote-json" -> JsonQuote.quote(s, true);
        default -> unquote(s, JsonQuote::unescape, "[Not a valid json string]");
        };
        if (c.add_nl) value += "\n";
        XmlDocument out = new XmlDocument();
        out.appendRaw(new XmlText(value));
        return out;
    }

    // Decode the quoted string that comes first, after whitespace (unquote_with in text.c).
    static String unquote(String s, java.util.function.UnaryOperator<String> unescape, String invalid)
    {
        int i = 0;
        while (i < s.length() && Main.is_xml_whitespace(s.charAt(i))) i++;
        String r = null;
        if (i < s.length() && s.charAt(i) == '"')
        {
            int from = ++i;
            while (i < s.length() && s.charAt(i) != '"') i += s.charAt(i) == '\\' ? 2 : 1;
            if (i < s.length()) r = unescape.apply(s.substring(from, i));
        }
        return r != null ? r : invalid;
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
        c.theme_spec = env_use_color ? Env.get("XMQ_THEME") : null;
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

    static final String DSIG_NS = "http://www.w3.org/2000/09/xmldsig#";
    static final String EXC_C14N = "http://www.w3.org/2001/10/xml-exc-c14n#";

    /** The exclusive canonical xml of the subtree of root without the subtree of excluded (if not null),
        the node set of a same document reference URI="#id" (cli_sign_c14n and cli_sign_in_subtree). */
    static byte[] signC14n(XmlDocument doc, XmlNode root, XmlNode excluded, String[] prefixes) throws Exit
    {
        org.libxmq.imp.xml.XmlC14n.IsVisibleCallback in_subtree = (node, ns, parent) ->
        {
            XmlNode n = ns != null ? parent : node;
            if (n instanceof XmlAttr a) n = a.element();
            for (; n != null; n = n.parent())
            {
                if (n == excluded) return false;
                if (n == root) return true;
            }
            return false;
        };
        StringBuilder buf = new StringBuilder();
        StringBuilder errors = new StringBuilder();
        int ret = org.libxmq.imp.xml.XmlC14n.execute(doc, in_subtree, org.libxmq.imp.xml.XmlC14n.MODE_EXCLUSIVE_1_0, prefixes,
                                                    false, buf, errors);
        if (ret < 0)
        {
            System.out.flush();
            System.err.print("xmq: c14n: " + (errors.length() > 0 ? errors : "failed\n"));
            throw new Exit(1);
        }
        return buf.toString().getBytes(java.nio.charset.StandardCharsets.UTF_8);
    }

    /** Write the bytes to a new temporary file (cli_sign_temp). */
    static java.nio.file.Path signTemp(String what, byte[] data) throws Exit
    {
        java.nio.file.Path tmp;
        try
        {
            String tmpdir = Env.get("TMPDIR");
            tmp = java.nio.file.Files.createTempFile(java.nio.file.Path.of(tmpdir != null && !tmpdir.isEmpty() ? tmpdir : "/tmp"),
                                                     "xmq_sign_", "");
        }
        catch (java.io.IOException | RuntimeException e)
        {
            throw fail("xmq: " + what + ": cannot create a temporary file");
        }
        try
        {
            java.nio.file.Files.write(tmp, data);
        }
        catch (java.io.IOException e)
        {
            signDelete(tmp);
            throw fail("xmq: " + what + ": cannot write a temporary file");
        }
        return tmp;
    }

    static void signDelete(java.nio.file.Path tmp)
    {
        if (tmp == null) return;
        try
        {
            java.nio.file.Files.deleteIfExists(tmp);
        }
        catch (java.io.IOException e)
        {
            // The temporary file stays.
        }
    }

    /** Run openssl with the args, its stdout in out (if not null). openssl's stderr is passed through,
        or discarded if quiet. Returns the exit code of openssl (cli_sign_run). */
    static int signRun(String what, List<String> args, java.io.ByteArrayOutputStream out, boolean quiet) throws Exit
    {
        System.out.flush();
        System.err.flush();
        try
        {
            ProcessBuilder pb = new ProcessBuilder(args);
            pb.redirectError(quiet ? ProcessBuilder.Redirect.DISCARD : ProcessBuilder.Redirect.INHERIT);
            if (Daemon.active())
            {
                // The stderr of the daemon is not that of the caller, it is copied below.
                Daemon.prepare(pb);
                if (!quiet) pb.redirectError(ProcessBuilder.Redirect.PIPE);
            }
            Process p;
            try
            {
                p = pb.start();
            }
            catch (java.io.IOException e)
            {
                throw fail("xmq: " + what + ": cannot run openssl");
            }
            p.getOutputStream().close();
            Thread copy = null;
            if (Daemon.active() && !quiet)
            {
                copy = new Thread(() -> {
                    try
                    {
                        p.getErrorStream().transferTo(System.err);
                        System.err.flush();
                    }
                    catch (java.io.IOException e)
                    {
                        // The process or the caller is gone.
                    }
                });
                copy.start();
            }
            byte[] bytes = p.getInputStream().readAllBytes();
            if (out != null) out.write(bytes);
            int rc = p.waitFor();
            if (copy != null) copy.join();
            if (rc == 127) throw fail("xmq: " + what + ": cannot run openssl");
            return rc;
        }
        catch (java.io.IOException | InterruptedException e)
        {
            throw fail("xmq: " + what + ": cannot run openssl");
        }
    }

    /** Run openssl dgst -sha256 -binary [-sign key] on the bytes and return its output in base64
        (cli_sign_openssl). openssl writes its own messages to stderr. */
    static String signOpenssl(String what, byte[] data, String key) throws Exit
    {
        java.nio.file.Path tmp = signTemp(what, data);
        try
        {
            List<String> args = new ArrayList<>(List.of("openssl", "dgst", "-sha256", "-binary"));
            if (key != null)
            {
                args.add("-sign");
                args.add(key);
            }
            args.add(tmp.toString());
            java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
            if (signRun(what, args, out, false) != 0) throw fail("xmq: " + what + ": openssl failed");
            return java.util.Base64.getEncoder().encodeToString(out.toByteArray());
        }
        finally
        {
            signDelete(tmp);
        }
    }

    /** The base64 of the first certificate in the pem file (cli_sign_read_cert). */
    static String signReadCert(String what, String file) throws Exit
    {
        String pem;
        try
        {
            pem = new String(java.nio.file.Files.readAllBytes(java.nio.file.Path.of(file)), java.nio.charset.StandardCharsets.ISO_8859_1);
        }
        catch (java.io.IOException | java.nio.file.InvalidPathException e)
        {
            throw fail("xmq: " + what + ": cannot read the certificate " + file);
        }
        int begin = pem.indexOf("-----BEGIN CERTIFICATE-----");
        int end = begin >= 0 ? pem.indexOf("-----END CERTIFICATE-----", begin) : -1;
        if (begin < 0 || end < 0) throw fail("xmq: " + what + ": there is no certificate in " + file);
        StringBuilder sb = new StringBuilder();
        for (int i = begin + "-----BEGIN CERTIFICATE-----".length(); i < end; i++)
        {
            char ch = pem.charAt(i);
            if (!isCSpace(ch)) sb.append(ch);
        }
        return sb.toString();
    }

    /** C isspace in the C locale. */
    static boolean isCSpace(char ch)
    {
        return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\f' || ch == 0x0b;
    }

    static XmlElement signAdd(XmlNode parent, String name, XmlNs ds, String algorithm)
    {
        XmlElement e = new XmlElement(name);
        e.setNs(ds);
        if (algorithm != null) e.setAttribute("Algorithm", algorithm);
        parent.appendRaw(e);
        return e;
    }

    /** The nodes of an xpath, or null if the result is not a node set. */
    List<XmlNode> signXPath(XmlDocument doc, String xpath) throws Exit
    {
        try
        {
            Object o = compileXPath(doc, xpath).evaluate(doc, null);
            if (!(o instanceof List<?> l)) return null;
            List<XmlNode> nodes = new ArrayList<>();
            for (Object x : l) nodes.add((XmlNode)x);
            return nodes;
        }
        catch (XPathException e)
        {
            throw fail("xmq: bad xpath " + xpath + ": " + e.getMessage());
        }
    }

    /** The one element selected by the xpath (cli_sign_element). */
    XmlElement signElement(XmlDocument doc, String xpath, String what) throws Exit
    {
        List<XmlNode> nodes = signXPath(doc, xpath);
        int num = nodes == null ? 0 : nodes.size();
        XmlNode node = num == 1 ? nodes.get(0) : null;
        if (!(node instanceof XmlElement element))
        {
            throw fail("xmq: " + what + ": " + xpath + " must select one element, it selected " + num + " nodes");
        }
        return element;
    }

    /** An attribute without namespace of the element, or null. */
    static String signAttr(XmlElement e, String name)
    {
        for (XmlAttr a : e.attributes())
        {
            if (a.ns() == null && a.name().equals(name)) return a.value();
        }
        return null;
    }

    /** The value of the ID attribute of the element (cli_sign_id). */
    static String signId(Command c, XmlElement element, String what) throws Exit
    {
        for (String name : c.sign_id_attr != null ? new String[] { c.sign_id_attr } : new String[] { "ID", "Id", "id" })
        {
            String id = signAttr(element, name);
            if (id != null) return id;
        }
        if (c.sign_id_attr != null) throw fail("xmq: " + what + ": the element has no " + c.sign_id_attr + " attribute");
        throw fail("xmq: " + what + ": the element has no ID, Id or id attribute");
    }

    /** :sign XPATH --key=FILE [--cert=FILE] [--after=XPATH] [--id-attr=NAME], like C cmd_sign. */
    void sign(XmlDocument doc, Command c) throws Exit
    {
        if (c.sign_key == null) throw fail("xmq: sign needs --key=FILE");
        XmlElement element = signElement(doc, c.args.get(0), "sign");

        // The ID attribute gives the reference URI="#value".
        String id = signId(c, element, "sign");

        XmlNode after = null;
        if (c.sign_after != null)
        {
            List<XmlNode> r = signXPath(doc, c.sign_after);
            after = r != null && r.size() == 1 ? r.get(0) : null;
            if (after == null || after.parent() != element)
            {
                throw fail("xmq: sign: --after=" + c.sign_after + " must select one child of the signed element");
            }
        }

        String cert = c.sign_cert != null ? signReadCert("sign", c.sign_cert) : null;

        // The digest of the element, before the signature is added (the enveloped-signature transform).
        String digest = signOpenssl("sign", signC14n(doc, element, null, null), null);

        XmlElement sig = new XmlElement("Signature");
        XmlNs ds = sig.declareNs("ds", DSIG_NS);
        sig.setNs(ds);
        XmlElement si = signAdd(sig, "SignedInfo", ds, null);
        signAdd(si, "CanonicalizationMethod", ds, EXC_C14N);
        signAdd(si, "SignatureMethod", ds, "http://www.w3.org/2001/04/xmldsig-more#rsa-sha256");
        XmlElement ref = signAdd(si, "Reference", ds, null);
        ref.setAttribute("URI", "#" + id);
        XmlElement transforms = signAdd(ref, "Transforms", ds, null);
        signAdd(transforms, "Transform", ds, "http://www.w3.org/2000/09/xmldsig#enveloped-signature");
        signAdd(transforms, "Transform", ds, EXC_C14N);
        signAdd(ref, "DigestMethod", ds, "http://www.w3.org/2001/04/xmlenc#sha256");
        signAdd(ref, "DigestValue", ds, null).appendRaw(new XmlText(digest));

        // Put the signature in the document, so that SignedInfo is canonicalized in its context.
        if (after != null) after.addNextSibling(sig);
        else element.appendRaw(sig);

        String value = signOpenssl("sign", signC14n(doc, si, null, null), c.sign_key);
        signAdd(sig, "SignatureValue", ds, null).appendRaw(new XmlText(value));

        if (cert != null)
        {
            XmlElement ki = signAdd(sig, "KeyInfo", ds, null);
            XmlElement xd = signAdd(ki, "X509Data", ds, null);
            signAdd(xd, "X509Certificate", ds, null).appendRaw(new XmlText(cert));
        }
    }

    /** Decode standard base64, whitespace is skipped; null if it is not base64 (cli_base64_decode). */
    static byte[] base64Decode(String s)
    {
        int chars = 0, pad = 0;
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            if (isCSpace(c)) continue;
            if (c == '=') pad++;
            else if (pad > 0 || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/'))
            {
                return null;
            }
            else sb.append(c);
            chars++;
        }
        if (chars == 0 || chars % 4 != 0 || pad > 2) return null;
        // The bits of an incomplete last group are dropped, like C.
        int full = sb.length() / 4 * 4;
        byte[] head = java.util.Base64.getDecoder().decode(sb.substring(0, full));
        int rest = sb.length() - full;
        if (rest == 0) return head;
        int v = 0;
        String tab = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = full; i < sb.length(); i++) v = (v << 6) | tab.indexOf(sb.charAt(i));
        int n = rest * 6 / 8;
        byte[] out = java.util.Arrays.copyOf(head, head.length + n);
        int bits = rest * 6;
        for (int i = 0; i < n; i++)
        {
            bits -= 8;
            out[head.length + i] = (byte)((v >> bits) & 0xff);
        }
        return out;
    }

    /** The element n, or the next element sibling of n; null if there is none (cli_dsig_element). */
    static XmlNode dsigElement(XmlNode n)
    {
        for (; n != null; n = n.next())
        {
            if (n instanceof XmlElement) return n;
        }
        return null;
    }

    static boolean dsigIs(XmlNode n, String name)
    {
        return n instanceof XmlElement e && e.ns() != null && DSIG_NS.equals(e.ns().uri()) && e.name().equals(name);
    }

    static void dsigExpect(XmlNode n, String name, String parent) throws Exit
    {
        if (!dsigIs(n, name)) throw fail("xmq: verify: expected ds:" + name + " in ds:" + parent);
    }

    static void dsigAlgorithm(XmlNode n, String expected) throws Exit
    {
        String alg = signAttr((XmlElement)n, "Algorithm");
        if (alg == null) alg = "";
        if (!alg.equals(expected)) throw fail("xmq: verify: unsupported ds:" + n.name() + " Algorithm=\"" + alg + "\"");
    }

    /** The PrefixList of an ec:InclusiveNamespaces child of an exclusive c14n method (cli_dsig_prefixes). */
    static String[] dsigPrefixes(XmlNode method) throws Exit
    {
        XmlNode c = dsigElement(method.firstChild());
        if (c == null) return null;
        XmlElement e = (XmlElement)c;
        if (e.ns() == null || !EXC_C14N.equals(e.ns().uri()) || !e.name().equals("InclusiveNamespaces") || dsigElement(c.next()) != null)
        {
            throw fail("xmq: verify: unexpected " + c.name() + " in ds:" + method.name());
        }
        String list = signAttr(e, "PrefixList");
        if (list == null) return null;
        List<String> out = new ArrayList<>();
        int i = 0;
        while (i < list.length())
        {
            while (i < list.length() && isCSpace(list.charAt(i))) i++;
            int start = i;
            while (i < list.length() && !isCSpace(list.charAt(i))) i++;
            if (i > start) out.add(list.substring(start, i));
        }
        return out.toArray(new String[0]);
    }

    /** True if the base64 texts have the same content, whitespace ignored (cli_dsig_same_base64). */
    static boolean dsigSameBase64(String a, String b)
    {
        StringBuilder x = new StringBuilder(), y = new StringBuilder();
        for (int i = 0; i < a.length(); i++) if (!isCSpace(a.charAt(i))) x.append(a.charAt(i));
        for (int i = 0; i < b.length(); i++) if (!isCSpace(b.charAt(i))) y.append(b.charAt(i));
        return x.toString().equals(y.toString());
    }

    /** After a failed digest or signature (cli_verify_trim_hint). */
    void verifyTrimHint()
    {
        if (("xml".equals(loaded_format) || "html".equals(loaded_format)) && !trim_none)
        {
            System.out.flush();
            System.err.println("xmq: verify: the xml was read with whitespace trimming, a signature of another tool "
                               + "may need xmq --trim=none");
        }
    }

    /** Verify the bytes against the base64 signature value with the public key of the certificate:
        1 if it verifies, 0 if the signature is wrong (cli_verify_openssl). */
    static int verifyOpenssl(byte[] data, String value, String cert) throws Exit
    {
        byte[] sig = base64Decode(value);
        if (sig == null) throw fail("xmq: verify: the ds:SignatureValue is not base64");
        java.io.ByteArrayOutputStream pub = new java.io.ByteArrayOutputStream();
        if (signRun("verify", List.of("openssl", "x509", "-pubkey", "-noout", "-in", cert), pub, false) != 0)
        {
            throw fail("xmq: verify: openssl failed");
        }
        java.nio.file.Path pub_file = signTemp("verify", pub.toByteArray());
        java.nio.file.Path sig_file = null, data_file = null;
        try
        {
            sig_file = signTemp("verify", sig);
            data_file = signTemp("verify", data);
            int rc = signRun("verify", List.of("openssl", "dgst", "-sha256", "-verify", pub_file.toString(),
                                               "-signature", sig_file.toString(), data_file.toString()), null, true);
            if (rc == 0) return 1;
            System.out.flush();
            System.err.println("xmq: verify: the signature does not verify with " + cert);
            return 0;
        }
        finally
        {
            signDelete(data_file);
            signDelete(sig_file);
            signDelete(pub_file);
        }
    }

    /** :verify XPATH --cert=FILE [--id-attr=NAME], like C cmd_verify. */
    void verify(XmlDocument doc, Command c) throws Exit
    {
        if (c.sign_cert == null) throw fail("xmq: verify needs --cert=FILE");
        XmlElement element = signElement(doc, c.args.get(0), "verify");
        String id = signId(c, element, "verify");
        signReadCert("verify", c.sign_cert);

        // The one ds:Signature child.
        XmlNode sig = null;
        int num = 0;
        for (XmlNode n = dsigElement(element.firstChild()); n != null; n = dsigElement(n.next()))
        {
            if (dsigIs(n, "Signature"))
            {
                if (sig == null) sig = n;
                num++;
            }
        }
        if (num == 0) throw fail("xmq: verify: the element has no ds:Signature child");
        if (num > 1) throw fail("xmq: verify: the element has " + num + " ds:Signature children");

        XmlNode si = dsigElement(sig.firstChild());
        dsigExpect(si, "SignedInfo", "Signature");
        XmlNode sv = dsigElement(si.next());
        dsigExpect(sv, "SignatureValue", "Signature");

        XmlNode cm = dsigElement(si.firstChild());
        dsigExpect(cm, "CanonicalizationMethod", "SignedInfo");
        dsigAlgorithm(cm, EXC_C14N);
        XmlNode sm = dsigElement(cm.next());
        dsigExpect(sm, "SignatureMethod", "SignedInfo");
        dsigAlgorithm(sm, "http://www.w3.org/2001/04/xmldsig-more#rsa-sha256");
        XmlNode ref = dsigElement(sm.next());
        dsigExpect(ref, "Reference", "SignedInfo");
        if (dsigElement(ref.next()) != null) throw fail("xmq: verify: expected one ds:Reference in ds:SignedInfo");

        // The reference must point to the selected element, else another element could be the signed one.
        String uri = signAttr((XmlElement)ref, "URI");
        if (uri == null || !uri.startsWith("#") || !uri.substring(1).equals(id))
        {
            throw fail("xmq: verify: the ds:Reference URI=\"" + (uri == null ? "" : uri) + "\" does not point to the element (#" + id + ")");
        }

        XmlNode ts = dsigElement(ref.firstChild());
        dsigExpect(ts, "Transforms", "Reference");
        XmlNode t1 = dsigElement(ts.firstChild());
        dsigExpect(t1, "Transform", "Transforms");
        dsigAlgorithm(t1, "http://www.w3.org/2000/09/xmldsig#enveloped-signature");
        XmlNode t2 = dsigElement(t1.next());
        dsigExpect(t2, "Transform", "Transforms");
        dsigAlgorithm(t2, EXC_C14N);
        if (dsigElement(t2.next()) != null) throw fail("xmq: verify: unsupported ds:Transform after the exclusive c14n");
        XmlNode dm = dsigElement(ts.next());
        dsigExpect(dm, "DigestMethod", "Reference");
        dsigAlgorithm(dm, "http://www.w3.org/2001/04/xmlenc#sha256");
        XmlNode dv = dsigElement(dm.next());
        dsigExpect(dv, "DigestValue", "Reference");

        String[] prefixes = dsigPrefixes(t2);
        String[] si_prefixes = dsigPrefixes(cm);

        // The digest of the element without the signature.
        String digest = signOpenssl("verify", signC14n(doc, element, sig, prefixes), null);
        if (!dsigSameBase64(digest, dv.textContent()))
        {
            System.out.flush();
            System.err.println("xmq: verify: the digest does not match, the element was changed");
            verifyTrimHint();
            throw new Exit(1);
        }
        // The signature of SignedInfo.
        if (verifyOpenssl(signC14n(doc, si, null, si_prefixes), sv.textContent(), c.sign_cert) != 1)
        {
            verifyTrimHint();
            throw new Exit(1);
        }
    }

    /** The output of to-xml --c14n, like C xmq_print_xml_c14n: the exact canonical bytes. */
    String toCanonical(XmlDocument doc, Command c, String content, String source) throws Exit
    {
        XmlTrim.fixupHtmlBeforeWriteout(doc);
        long size = content == null ? 0 : content.getBytes(java.nio.charset.StandardCharsets.UTF_8).length;
        try
        {
            return org.libxmq.imp.xml.XmlC14n.printCanonical(doc, c.c14n_mode, c.c14n_with_comments,
                                                            c.c14n_inclusive_prefixes, source, size);
        }
        catch (org.libxmq.imp.xml.XmlParseException e)
        {
            System.out.flush();
            System.err.print(e.getMessage());
            throw new Exit(1);
        }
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
                throw new ExitNow(0);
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
        if (Daemon.active()) return Daemon.terminal();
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
        String term = Env.get("TERM");
        if (term == null) term = "NULL";
        env_bg_forced = false;
        String bg = Env.get("XMQ_BG");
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
        String colorfgbg = Env.get("COLORFGBG");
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
        String override = Env.get("XMQ_TERM");
        if (override != null) return override.equals("truecolor");
        String colorterm = Env.get("COLORTERM");
        if (contains(colorterm, "truecolor") || contains(colorterm, "24bit")) return true;
        String term = Env.get("TERM");
        String term_prog = Env.get("TERM_PROGRAM");
        if (Env.get("WT_SESSION") != null) return true;
        if ("iTerm.app".equals(term_prog)) return true;
        if ("Apple_Terminal".equals(term_prog)) return false;
        if (contains(term, "xterm-truecolor") || contains(term, "tmux-truecolor") || contains(term, "screen-truecolor")) return true;
        if (Env.get("KONSOLE_PROFILE_NAME") != null) return true;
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

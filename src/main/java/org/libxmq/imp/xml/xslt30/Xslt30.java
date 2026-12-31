/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.List;

import org.libxmq.imp.xml.FilePermissions;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.HostFunction;
import org.libxmq.imp.xml.xpath31.XPath31.NamedDecimalFormat;
import org.libxmq.imp.xml.xpath31.XPath31.Names;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;

/**
 * The XSLT 3.0 engine on the XPath 3.1 evaluator {@link XPath31}, a port of xml_xslt30.h and the
 * parts of C that it describes, one class for each. This class has the types that the parts share.
 *
 * <p>A function is named after the C function, xml_xslt30_foo_bar and x30_foo_bar become fooBar with
 * a comment with the C name. The errors that C raises with xml_xslt30_raise are thrown as
 * {@link Xslt30Error}. The lists are linked as in C, null is an empty one.
 *
 * <p>A compiled stylesheet is a list of declarations, each a tree of instructions ({@link Instr})
 * with the attributes compiled. It never changes. There is no streaming, streamable="yes" is accepted
 * and ignored, and no schema awareness.
 */
public final class Xslt30
{
    private Xslt30()
    {
    }

    static final String XSL_NS = "http://www.w3.org/1999/XSL/Transform";

    // The elements and attributes ////////////////////////////////////////////////////////////

    // The numbers of the elements are in Xslt30Tables, these follow them (Xslt30Op).
    static final int NUM_ELEMENTS = Xslt30Tables.ELEMENTS.length;
    /** A literal result element. */
    static final int LITERAL_ELEMENT = NUM_ELEMENTS;
    /** A text node of the stylesheet, also a text value template. */
    static final int LITERAL_TEXT = NUM_ELEMENTS + 1;
    /** An extension instruction, or an element of a later version of XSLT: run the
        xsl:fallback children. */
    static final int UNKNOWN = NUM_ELEMENTS + 2;

    /** An element of XSLT 3.0 (Xslt30Element), xml_xslt30.h describes the attributes and the content.
        The kind is I instruction, D declaration, B both or - neither. */
    record Element(String name, char kind, String attrs, String content)
    {
    }

    // The types of the attributes, Xslt30ValueKind.
    static final int V_STRING = 0;
    static final int V_WORD = 1;          // One of the words of the table, word is its number.
    static final int V_BOOL = 2;          // yes true 1 or no false 0, word is 1 or 0.
    static final int V_MAYBE = 3;         // Also maybe, 2.
    static final int V_BOOLOMIT = 4;      // Also omit, 2.
    static final int V_TYPED = 5;         // Also strict 2, lax 3, unspecified 4.
    static final int V_EXPR = 6;
    static final int V_PATTERN = 7;
    static final int V_TYPE = 8;          // A sequence type.
    static final int V_ITEMTYPE = 9;
    static final int V_QNAME = 10;
    static final int V_QNAMES = 11;
    static final int V_NCNAME = 12;
    static final int V_MODE = 13;         // A name, #default, #unnamed or #current.
    static final int V_MODES = 14;        // Names, #default, #unnamed or #all.
    static final int V_METHOD = 15;       // xml, html ... or a name with a namespace.
    static final int V_PREFIX = 16;       // A prefix or #default.
    static final int V_TOKEN = 17;
    static final int V_TOKENS = 18;
    static final int V_NAMETESTS = 19;    // a:b, *, a:*, *:b or Q{uri}*, the uri or local of the name is then *.
    static final int V_ACCUMULATORS = 20; // Names, or #all.
    static final int V_VERSION = 21;      // The version of a package.
    static final int V_INTEGERS = 22;
    static final int V_LANGUAGE = 23;
    static final int V_CHAR = 24;
    static final int V_DECIMAL = 25;
    static final int V_URI = 26;
    static final int V_SCHEMATYPE = 27;   // Only for a schema aware processor.
    static final int V_VALIDATION = 28;

    /** Host functions with a smaller id are those of XSLT, from here the id is the position of
        the xsl:function plus this. */
    static final int FIRST_FUNCTION = 1000;
    /** The id of a function of XSLT that is looked up by fn:function-lookup in the target expression
        of xsl:evaluate, a call is the error XTDE3160. */
    static final int UNAVAILABLE_FUNCTION = FIRST_FUNCTION - 1;

    /** The type of an attribute in the table (Xslt30AttrType). */
    static final class AttrType
    {
        int kind;
        boolean isTemplate;    // An attribute value template.
        boolean required;
        String words;          // The permitted words of V_WORD, separated by |.
    }

    // The compiled stylesheet ////////////////////////////////////////////////////////////////

    /** A name (Xslt30Name), uri is null for no namespace. The local name of a mode is also
        #unnamed, #current and #all. */
    record Name(String uri, String local)
    {
        static final Name NONE = new Name(null, null);
        static final Name UNNAMED = new Name(null, "#unnamed");
    }

    // The visibility of a component, in the order of the words of the attribute visibility (Xslt30Visibility).
    static final int VIS_PUBLIC = 0;
    static final int VIS_PRIVATE = 1;
    static final int VIS_FINAL = 2;
    static final int VIS_ABSTRACT = 3;
    static final int VIS_HIDDEN = 4;

    /** A name of xsl:expose or xsl:accept (Xslt30Expose), an element with several names gives several. */
    static final class Expose
    {
        int kind;              // A component kind, -1 for *.
        String uri, local;     // * for any, uri is "" for no namespace.
        long arity;            // Of name#arity, else -1.
        int rank;              // 3 for a name, 2 for prefix:* or *:local, 1 for *.
        int visibility;
        XmlNode node;
        boolean used;          // It matches a component.
        Expose next;
    }

    /** A package (Xslt30Package): the principal one, or one that another package uses. A package that
        is used twice is read twice, its components are bound differently in each use. */
    static final class Package
    {
        String name;           // null for an unnamed package.
        String version;        // The package-version, 1 when it has none.
        Package user;          // The package with the xsl:use-package, null for the principal one.
        XmlNode use;           // The xsl:use-package element in the user.
        Package firstUsed, nextUsed;   // The packages that it uses, in order.
        Level level;           // The stylesheet level of the principal module.
        boolean isExplicit;    // xsl:package, else xsl:stylesheet or a simplified stylesheet.
        boolean declaredModes;
        Name defaultMode = Name.UNNAMED;
        List<NamedDecimalFormat> formats = new ArrayList<>();
        Expose exposes;        // Of the package, in the order of the stylesheet.
        Expose accepts;        // Of the xsl:use-package in the user.
        Names names;           // The functions and variables that its expressions see.
        Stylesheet s;
        Compiler compiler;     // While it is compiled.
        Package next;          // All packages, a used package comes after its user.
    }

    /** What an element inherits (Xslt30Static): the static context of its expressions and its version. */
    static final class Static
    {
        Package pkg;
        XPath31.Settings xpath;        // Also the namespaces without the default namespace.
        String defaultNs;              // xmlns="...", null for none.
        Name defaultMode;
        double version;
        boolean expandText;
        /** Namespaces that literal result elements do not copy, and those of extension elements. */
        String[] excluded = new String[0], extensions = new String[0];

        Static copy()
        {
            Static st = new Static();
            st.pkg = pkg;
            st.xpath = xpath.copy();
            st.defaultNs = defaultNs;
            st.defaultMode = defaultMode;
            st.version = version;
            st.expandText = expandText;
            st.excluded = excluded;
            st.extensions = extensions;
            return st;
        }
    }

    /** A part of a value template (Xslt30Part): fixed text, or an expression when expr is not null. */
    record Part(String text, Expr expr)
    {
    }

    /** An attribute of an instruction (Xslt30Attr). */
    static final class Attr implements Cloneable
    {
        String name;
        Name qname;            // For an attribute of a literal result element.
        int kind;
        String text;           // The value, without spaces around it except for a string.
        int word;
        Expr expr;             // V_EXPR, V_PATTERN, V_TYPE and V_ITEMTYPE.
        Part[] parts;          // A template with expressions, else null.
        Name[] names;          // Of the kinds with names, for V_METHOD when it has a namespace, else null.
        Attr next;
        /** The components that the names of use-attribute-sets are bound to. */
        Component[] targets;

        Attr copy()
        {
            try
            {
                return (Attr)clone();
            }
            catch (CloneNotSupportedException e)
            {
                throw new IllegalStateException(e);
            }
        }
    }

    /** An element of the stylesheet (Xslt30Instr). */
    static final class Instr
    {
        int op;
        Attr attrs;
        Instr parent, first, last, next;
        Static st;
        String uri;            // The module,
        int line;              // and the line.
        Name name = Name.NONE; // The name of a literal result element, a variable or a parameter.
        String prefix;         // Of the literal result element.
        String text;           // LITERAL_TEXT and xsl:text without expressions,
        Part[] parts;          // and with them.
        /** A literal result element: pairs of a prefix and an uri that it copies, prefix "" for the default one. */
        String[][] namespaces = new String[0][];
        /** The slot in the frame of a local variable or parameter, for xsl:catch the first of the
            six of $err:code, description, value, module, line-number and column-number, for
            xsl:accumulator-rule $value. */
        int slot;
        /** The template of xsl:call-template. */
        Component target;
        /** The mode of xsl:apply-templates, null for #current. */
        Mode mode;
        boolean isConditional; // It has a child xsl:on-empty or xsl:on-non-empty.
        /** An xsl:call-template that is the last thing its template does: the template that runs
            it calls the target in a loop, so a recursion does not use the stack. */
        boolean isTail;
    }

    // Xslt30ComponentKind
    static final int C_TEMPLATE = 0;
    static final int C_FUNCTION = 1;
    static final int C_VARIABLE = 2;       // Also parameters.
    static final int C_ATTRIBUTE_SET = 3;
    static final int C_KEY = 4;
    static final int C_ACCUMULATOR = 5;
    static final int C_CHARACTER_MAP = 6;
    static final int C_MODE = 7;
    static final int C_OUTPUT = 8;
    static final int C_DECIMAL_FORMAT = 9;
    static final int C_OTHER = 10;         // xsl:strip-space, xsl:namespace-alias...

    /** A declaration (Xslt30Component). */
    static final class Component
    {
        int kind;
        Name name = Name.NONE;     // local is null when it has no name.
        int arity;                 // Of a function.
        /** A higher precedence wins. The modules that the level of this declaration imports have the
            precedences from firstPrecedence up to precedence. */
        int precedence, firstPrecedence;
        int position;              // In the order of the stylesheet tree, from 0.
        boolean overridden;        // There is a declaration with the same name and higher precedence.
        Package pkg;               // The package that declares it.
        int visibility;            // In that package.
        /** A component in xsl:override: the used package with the component that it overrides, and
            that component, which xsl:original refers to. */
        Package overrides;
        Component original;
        int global;                // The index in globals of a variable.
        XmlNode node;
        Instr decl;
        int numSlots;              // The size of the frame of the local variables.
        Seq value;                 // Of a static variable.
        HostFunction function = new HostFunction();    // Of a function.
        Component next;
    }

    /** A mode, a decimal format or an output definition (Xslt30Merged): the attributes of all declarations merged. */
    static final class Merged
    {
        int kind;                  // Mode, output or decimal format.
        Name name = Name.NONE;     // local is null for the unnamed one.
        Attr attrs;
        Package pkg;
        Merged next;
    }

    /** A template rule (Xslt30Rule). A template without a priority is a rule for every alternative of its pattern. */
    static final class Rule
    {
        Component component;
        Expr pattern;
        int alternative, numAlternatives;      // The first alternative and how many.
        double priority;
    }

    /** The rules of a mode, the one to prefer first (Xslt30Mode). */
    static final class Mode
    {
        Name name;                 // local is #unnamed, or #all for the modes that are only referred to.
        Merged decl;               // null when it is not declared.
        Package pkg;
        int visibility;
        /** The mode of a used package that it adds template rules to: its rules come after these. */
        Mode base;
        Package overrides;
        Rule[] rules = new Rule[0];
        /** The numbers of the rules, in order, that can match a node with the local name (Xslt30RuleIndex),
            and those that do not need a name. */
        java.util.Map<String, int[]> named = new java.util.HashMap<>();
        int[] other = new int[0];
        Mode next;
    }

    /** Xslt30Alias. */
    static final class Alias
    {
        String from, to;           // Namespace names, "" for none.
        String prefix;             // The result prefix, "" for the default namespace.
        int precedence;
        Package pkg;
        Alias next;
    }

    /** A compiled stylesheet (Xslt30Stylesheet). */
    static final class Stylesheet
    {
        XPath31.Ctx ctx;           // Of the static expressions, it has the values of the static variables.
        Component first, last;
        int numComponents;
        final List<Component> globals = new ArrayList<>();     // The global variables, see isGlobal.
        Merged merged;
        Mode modes;
        HostFunction[] systemFunctions;
        Alias aliases;
        Name defaultMode = Name.NONE;      // Of the principal module.
        boolean isPackage;         // Without visibility a component is private.
        Package top;               // The principal package.
    }

    /** The value of a static parameter (Xslt30StaticParam), an expression without a context item. */
    static final class StaticParam
    {
        String uri, local;         // uri is null for no namespace.
        String select;
        /** The value, in place of select when it is not null (fn:transform). */
        Seq value;
    }

    /** Reads a module, or a document of fn:doc. */
    interface Loader
    {
        /** The document, or null when it cannot be read. */
        XmlDocument load(String uri);
    }

    /** How a stylesheet is compiled (Xslt30Settings). */
    static final class Settings
    {
        /** Reads the modules, null for local files. */
        Loader loader;
        final List<StaticParam> staticParams = new ArrayList<>();
        /** Pairs of a collation URI and the collation URI that it means. */
        String[][] collationAliases = new String[0][];
        /** The packages that xsl:use-package can use, they are not changed. */
        final List<XmlDocument> packages = new ArrayList<>();
        int transformDepth;        // The number of calls of fn:transform around the compile.
        /** The files that can be read, null for all. */
        FilePermissions permissions;
    }

    /** The id of a variable in an expression: a slot of the frame, or a number in globals. */
    // XSLT30_IS_GLOBAL
    static boolean isGlobal(int id)
    {
        return (id & 1) != 0;
    }

    // XSLT30_ID_INDEX
    static int idIndex(int id)
    {
        return id >> 1;
    }

    // Shared by the parts of the compiler ////////////////////////////////////////////////////

    /** A local variable in scope (Xslt30Local). */
    record Local(Name name, int slot, Local outer)
    {
    }

    /** A module that is being read (Xslt30Module). */
    record Module(String uri, Module parent)
    {
    }

    /** A stylesheet level (Xslt30Level): a module and those it includes. */
    static final class Level
    {
        int firstPrecedence, precedence;       // precedence is 0 until the level has been read.
        Level parent;
    }

    /** A top level element that was read (Xslt30Declaration), in the order of the stylesheet tree. */
    static final class Declaration
    {
        XmlNode node;
        Level level;
        boolean isRoot;            // The outermost element of a module.
        Package overrides;         // Of a declaration in xsl:override.
        Component component;       // Of a static variable, else null.
        Declaration next;
    }

    /** Xslt30Compiler. */
    static final class Compiler
    {
        Stylesheet s;
        Settings settings;
        int lastPrecedence;
        Declaration first, last;
        Package pkg;               // The package that is being read.
        /** The static expressions are being evaluated: only the static variables and functions. */
        boolean isStatic;
        Static staticSt;           // Of the static expression.
        XPath31.Host host;
        String patternError;       // A function that patterns must not call was found.
        boolean inPattern;
        /** The code and message when the expression refers to an xsl:original that is not there, else null: it is
            raised when the expression has been compiled. */
        String[] originalError;
        String nameCode;           // The error of an invalid name, null for XTSE0020.
        Instr at;                  // The position of an error without a node.
        Local scope;
        Component component;       // The declaration that is being compiled.
        XPath31.Settings plain;    // Settings where xs, fn... are predeclared.
        Expr[] types;              // The types of the system functions, when they are used.
    }

    // Running a stylesheet ///////////////////////////////////////////////////////////////////

    /** A value that the caller gives (Xslt30Param), an expression without a context item. */
    static final class Param
    {
        String uri, local;         // uri is null for no namespace.
        String select;
        /** The value, in place of select when it is not null (fn:transform). */
        Seq value;
        /** A document as the value, in place of select and value when it is not null. It is not changed,
            the stylesheet sees a copy when it strips whitespace. Only for the parameters of the stylesheet. */
        XmlNode document;
        boolean tunnel;
    }

    /** Gets the messages of a transform. */
    interface Messages
    {
        /** The content of an xsl:message as xml. */
        default void message(String xml, boolean terminate)
        {
        }

        default void warning(String text)
        {
        }

        /** Whether the warnings are wanted, finding them takes time. */
        default boolean wantsWarnings()
        {
            return false;
        }
    }

    /** How to run the stylesheet (Xslt30Start). Without a template, a mode or a function it starts with the
        document in the default mode, or when there is none with the template xsl:initial-template. */
    static final class Start
    {
        /** The source document (or another node), null for none. It is not changed. */
        XmlNode source;
        String select;             // The global context item in the source, null for the source.
        String matchSelect;        // The items for the initial mode, null for the source.
        String modeUri, mode;      // The mode can also be #default and #unnamed.
        String templateUri, templateName;
        String functionUri, function;
        final List<String> args = new ArrayList<>();           // Expressions, the arguments of the function.
        final List<Param> params = new ArrayList<>();          // Of the stylesheet,
        final List<Param> templateParams = new ArrayList<>();  // and of the initial template or the initial mode.
        /** The result is the sequence as it is, not a document. */
        boolean raw;
        String baseOutputUri;
        /** The namespaces of the expressions above, and the documents that fn:doc can read. */
        XPath31.Settings xpath = new XPath31.Settings();
        Messages messages;         // null for none.
        boolean assertions;        // xsl:assert is evaluated.
        /** Reads the documents of fn:doc, document() and fn:collection in place of the files. The run
            takes over the document. null reads the files. */
        Loader loader;
        /** Values in place of the expressions above, for fn:transform: the global context item, the items
            for the initial mode and the arguments of the initial function, null when they are not given. */
        Seq globalValue;
        Seq matchValue;
        Seq[] argValues;
        /** How fn:transform compiles a stylesheet: the modules, the packages and the collations. null
            for the defaults (files, no packages). */
        Settings compile;
        int transformDepth;        // The number of calls of fn:transform around the run.
    }

    /** A result (Xslt30Result): the principal one, or one of xsl:result-document. */
    static final class Result
    {
        String uri;                // Absolute when the base output URI is, null for that one when it is absent.
        Seq value;
        Merged output;             // Its serialization parameters, null when there are none.
        Instr at;                  // The xsl:result-document, null for the result of the initial template.
        Result next;
    }

    // Shared by the parts that run a stylesheet //////////////////////////////////////////////

    /** A parameter given to a template (Xslt30Arg). */
    record Arg(Name name, Seq value, boolean tunnel, Arg next)
    {
    }

    /** Where the results of instructions go (Xslt30Out): into the content of a node, or at the end of a sequence. */
    static final class Out
    {
        XmlNode parent;            // An element or a document node, null for a sequence.
        Seq seq;
        boolean afterAtomic;       // The last item was an atomic value, the next one gets a space before it.
        boolean noInherit;         // The children do not inherit the namespaces of the parent.
        boolean isFinal;           // A part of the final result, where output escaping can be disabled.

        /** Content of the parent, or for null the end of the sequence. */
        // xml_xslt30_out
        Out(XmlNode parent, Seq seq)
        {
            this.parent = parent;
            this.seq = seq;
        }

        Out copy()
        {
            Out o = new Out(parent, seq);
            o.afterAtomic = afterAtomic;
            o.noInherit = noInherit;
            o.isFinal = isFinal;
            return o;
        }
    }

    /** The dynamic context (Xslt30State). See Run.save. */
    static final class State implements Cloneable
    {
        Focus focus;               // null when there is no context item.
        Seq[] slots;               // The values of the local variables.
        Mode mode;                 // The current mode,
        Rule rule;                 // and the current template rule, null for none,
        int ruleNumber;            // and its place in the rules of the mode.
        Arg tunnel;
        int depth;                 // The nesting of templates, functions and variables.
        boolean noOutputUri;       // The current output URI is absent.
        boolean isTemporary;       // In a variable, a parameter or a sort key. See inTemporary.
        String outputUri;          // Of the xsl:result-document around, null for the base output URI.
        Seq group, groupKey;       // Of xsl:for-each-group, null when they are absent.
        Seq captured;              // The strings of regex-group(0), regex-group(1)...
        Xslt30Merge.Group merge;   // Of xsl:merge-action, null when it is absent.
        Xslt30Control.Iteration iteration;    // Of the xsl:iterate around.
        boolean copyAccumulators;  // The copies being made are added to Run.copied.

        /** The temporary output state, where xsl:result-document is an error. */
        // XSLT30_IS_TEMPORARY
        boolean inTemporary()
        {
            return isTemporary || noOutputUri;
        }

        State copy()
        {
            try
            {
                return (State)clone();
            }
            catch (CloneNotSupportedException e)
            {
                throw new IllegalStateException(e);
            }
        }
    }

    /** The attribute use-accumulators when there is none (xml_xslt30_no_accumulators). */
    static final Attr NO_ACCUMULATORS = new Attr();

    /** A run of a stylesheet (Xslt30Run). The result is results. */
    static final class Run
    {
        Stylesheet s;
        Start start;
        /** For the functions shared with the compiler: the errors and the position. */
        final Compiler c = new Compiler();
        XPath31.Ctx ctx;
        XPath31.Settings settings;
        State d = new State();
        Focus current;             // The context item of the whole expression, for current().
        Focus global;              // The global context item.
        Seq[] globals;
        boolean[] evaluating;      // The global variables that are being evaluated.
        /** The calls of the functions that are remembered, by their hash. */
        final java.util.Map<Long, List<Call>> calls = new java.util.HashMap<>();
        Xslt30Group.KeyIndex indexes;          // The nodes of fn:key by their key values, for every document.
        final java.util.Map<Instr, java.util.Map<XmlNode, Long>> counts = new java.util.IdentityHashMap<>();   // The numbers that xsl:number has given nodes.
        String nameText;           // The last name given to fn:key or an accumulator function,
        Static nameSt;             // where it was,
        Name name;                 // and what it means.
        final java.util.Map<XmlNode, Xslt30Accumulator.Tree> trees = new java.util.IdentityHashMap<>();   // The accumulators of a tree, by its root.
        final java.util.Map<XmlNode, XmlNode> copied = new java.util.IdentityHashMap<>();    // A copied node with the node whose accumulators it has.
        final java.util.Map<XmlNode, Attr> applicable = new java.util.IdentityHashMap<>();   // A document with its attribute use-accumulators.
        boolean hasAccumulators;
        final java.util.Map<Instr, java.util.Map<String, Expr>> evaluated = new java.util.IdentityHashMap<>();   // The target expressions of xsl:evaluate, by their text and context.
        Xslt30Control.Reading readings;        // The documents of xsl:source-document and xsl:merge-source.
        Expr stringType;           // xs:string? and
        Expr stringsType;          // xs:string*, when they have been used.
        Result results;            // While it runs those of xsl:result-document, the last one first.
        // The tail call that the running template is to make next (Instr.isTail), with its arguments
        // and the dynamic context to call it in.
        Component tailTarget;
        Arg tailArgs;
        Instr tailAt;
        State tailState;

        /** The dynamic context as it is now, to put it back with d = saved. d is then a copy that can be
            changed. C copies the struct when it saves it and when it puts it back. */
        State save()
        {
            State saved = d;
            d = saved.copy();
            return saved;
        }
    }

    /** A call of a function with new-each-time="no" or cache="yes", and its result (Xslt30Call). */
    record Call(Component function, Seq[] args, Seq result)
    {
    }

    /** A result that is being made (Xslt30Building). */
    static final class Building
    {
        Out out;                   // Where to add its content.
        Out all;
        boolean buildTree;
        String separator;          // The item separator, null when it is absent.
    }
}

/* libxmq - Copyright (C) 2023-2026 Fredrik Öhrström (spdx: MIT) */

/**
 * The colors and themes of the printer, for the html rendering. A port of the Java
 * XMQColor, XMQColorDef, XMQThemeStrings and XMQTheme (C colors.c, default_themes.c and
 * setup_html_coloring in xmq.c), with a `// Java name` comment on every function. Only
 * the html coloring is ported, not the terminal (ansi) and tex coloring.
 */

/** Java XMQColor, C XMQColor: the kinds of printed tokens. */
export enum XMQColor
{
    COLOR_whitespace,
    COLOR_unicode_whitespace,
    COLOR_indentation_whitespace,
    COLOR_equals,
    COLOR_brace_left,
    COLOR_brace_right,
    COLOR_apar_left,
    COLOR_apar_right,
    COLOR_cpar_left,
    COLOR_cpar_right,
    COLOR_quote,
    COLOR_entity,
    COLOR_comment,
    COLOR_comment_continuation,
    COLOR_ns_colon,
    COLOR_element_ns,
    COLOR_element_name,
    COLOR_element_key,
    COLOR_element_value_text,
    COLOR_element_value_quote,
    COLOR_element_value_entity,
    COLOR_element_value_compound_quote,
    COLOR_element_value_compound_entity,
    COLOR_attr_ns,
    COLOR_attr_key,
    COLOR_attr_value_text,
    COLOR_attr_value_quote,
    COLOR_attr_value_entity,
    COLOR_attr_value_compound_quote,
    COLOR_attr_value_compound_entity,
    COLOR_ns_declaration,
    COLOR_ns_override_xsl,
    COLOR_embedded_xml,
}

/** Java XMQColorDef: a color, r g b are -1 for no color. */
interface XMQColorDef
{
    r: number;
    g: number;
    b: number;
    bold: boolean;
    underline: boolean;
}

/** Java XMQThemeStrings: the strings printed before and after a token, null for none. */
export interface XMQThemeStrings
{
    pre: string | null;
    post: string | null;
}

// The number of color names, and the FG/BG indices, C colors.h.
const NUM_XMQ_COLOR_NAMES = 16;
const XMQ_COLOR_FG_INDEX = 14;
const XMQ_COLOR_BG_INDEX = 15;
const XMQ_COLOR_NAMES = [
    "xmqC", "xmqQ", "xmqE", "xmqNS", "xmqEN", "xmqEK", "xmqEKV",
    "xmqAK", "xmqAKV", "xmqCP", "xmqNSD", "xmqUW", "xmqXSL",
    "xmqXML", "xmqFG", "xmqBG",
];

/** Java XMQTheme: the strings of every token kind, and the colors they are made from. */
export class XMQTheme
{
    document: XMQThemeStrings | null = null; // <html></html>
    header: XMQThemeStrings | null = null; // <head>..</head>
    style: XMQThemeStrings | null = null; // The style sheet inside the header.
    body: XMQThemeStrings | null = null; // <body></body>
    content: XMQThemeStrings | null = null; // The wrapper around the rendered code, <pre></pre>.
    // The strings of the token kinds, indexed by XMQColor.
    strings: (XMQThemeStrings | null)[] = new Array(XMQColor.COLOR_embedded_xml + 1).fill(null);
    colors_darkbg: XMQColorDef[] = [];
    colors_lightbg: XMQColorDef[] = [];

    /** Java XMQTheme.installDefault */
    installDefault(): void
    {
        this.installDefaultColors();
    }

    /** Java XMQTheme.installDefaultColors, C install_default_colors. */
    installDefaultColors(): void
    {
        const darkbg = [
            "#2aa1b3", "#26a269_B", "#c061cb", "#a9a9a9", "#ff8c00", "#88b4f7",
            "#26a269_B", "#88b4f7", "#6196ec", "#c061cb", "#2aa1b3",
            "#880000_U", "#c061cb", "#888888", "", "",
        ];
        const lightbg = [
            "#2aa1b3", "#26a269_B", "#c061cb", "#696969", "#a86c00", "#0060fd",
            "#26a269_B", "#0060fd", "#12488c", "#c061cb", "#1a91a3",
            "#880000_U", "#c061cb", "#888888", "", "",
        ];
        this.colors_darkbg = [];
        this.colors_lightbg = [];
        for (let i = 0; i < NUM_XMQ_COLOR_NAMES; ++i)
        {
            this.colors_darkbg.push(string_to_color_def(darkbg[i])[0]);
            this.colors_lightbg.push(string_to_color_def(lightbg[i])[0]);
        }
    }

    /** Java XMQTheme.getStringsFor, C getThemeStrings. */
    getStringsFor(color: XMQColor): XMQThemeStrings | null
    {
        return this.strings[color];
    }

    /** Set the strings of the token kinds. */
    private set(colors: XMQColor[], pre: string | null, post: string | null): void
    {
        for (const c of colors) this.strings[c] = pre === null && post === null ? null : { pre, post };
    }

    /**
     * Java XMQTheme.setupHtmlColoring, C setup_html_coloring: the token strings, and
     * unless raw the document with its style sheet.
     * @param render_raw Only the pre element, no document (--nostyle).
     * @param bg 0 follow the browser (class xmq_auto), 1 dark (xmq_dark), 2 light (xmq_light).
     * @param use_id The id of the pre element (--id=), or null.
     * @param use_class An extra class of the pre element (--class=), or null.
     */
    setupHtmlColoring(render_raw: boolean, bg: number, use_id: string | null, use_class: string | null): void
    {
        // The token strings, the same for the styled and the raw render.
        this.set([XMQColor.COLOR_whitespace, XMQColor.COLOR_indentation_whitespace, XMQColor.COLOR_equals,
                  XMQColor.COLOR_brace_left, XMQColor.COLOR_brace_right, XMQColor.COLOR_apar_left,
                  XMQColor.COLOR_apar_right, XMQColor.COLOR_ns_colon], null, null);
        const tag = (colors: XMQColor[], name: string) => this.set(colors, "<" + name + ">", "</" + name + ">");
        tag([XMQColor.COLOR_unicode_whitespace], "xmqUW");
        tag([XMQColor.COLOR_cpar_left, XMQColor.COLOR_cpar_right], "xmqCP");
        tag([XMQColor.COLOR_quote], "xmqQ");
        tag([XMQColor.COLOR_entity, XMQColor.COLOR_element_value_entity, XMQColor.COLOR_element_value_compound_entity,
             XMQColor.COLOR_attr_value_entity, XMQColor.COLOR_attr_value_compound_entity], "xmqE");
        tag([XMQColor.COLOR_comment, XMQColor.COLOR_comment_continuation], "xmqC");
        tag([XMQColor.COLOR_element_ns, XMQColor.COLOR_attr_ns], "xmqNS");
        tag([XMQColor.COLOR_element_name], "xmqEN");
        tag([XMQColor.COLOR_element_key], "xmqEK");
        tag([XMQColor.COLOR_element_value_text, XMQColor.COLOR_element_value_quote,
             XMQColor.COLOR_element_value_compound_quote], "xmqEKV");
        tag([XMQColor.COLOR_attr_key], "xmqAK");
        tag([XMQColor.COLOR_attr_value_text, XMQColor.COLOR_attr_value_quote,
             XMQColor.COLOR_attr_value_compound_quote], "xmqAKV");
        tag([XMQColor.COLOR_ns_declaration], "xmqNSD");
        tag([XMQColor.COLOR_ns_override_xsl], "xmqXSL");
        tag([XMQColor.COLOR_embedded_xml], "xmqXML");

        // Like C, the pre element gets the id and the extra class, if given.
        const pre = "<pre " + (use_id !== null ? "id=\"" + use_id + "\" " : "") +
            "class=\"xmq " + bg_mode_class(bg) + (use_class !== null ? " " + use_class : "") + "\">";
        this.content = { pre, post: "</pre>" };
        if (render_raw) return;

        // The full html document with a style sheet, byte for byte like C.
        this.document = { pre: "<!DOCTYPE html>\n<html>\n", post: "</html>" };
        this.header = {
            pre: "<head><meta http-equiv=\"content-type\" content=\"text/html; charset=UTF-8\">" +
                 "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1, maximum-scale=5\"><style>",
            post: "</style></head>",
        };
        let style = "@media screen and (orientation: portrait) { pre { font-size: 2vw; } }" +
            "@media screen and (orientation: landscape) { pre { max-width: 98%; font-size: 1rem; } }";
        this.body = { pre: "<body class=\"" + bg_mode_class(bg) + "\">", post: "</body>" };

        // The default body background (light mode, or no preference).
        const def = this.colors_lightbg[XMQ_COLOR_BG_INDEX];
        style += "body{background-color:#" + (def.r !== -1 ? hex(def) : "ffffff") + ";}\n";

        // Dark mode, when the browser prefers it.
        style += "@media (prefers-color-scheme: dark) {\n";
        style += "body.xmq_auto{background-color:black;}\n";
        style += this.appendPreHtmlColoring(true, "xmq_auto");
        style += "}\n";
        // Forced dark mode (--bg=dark).
        style += "body.xmq_dark{background-color:black;}\n";
        style += this.appendPreHtmlColoring(true, "xmq_dark");
        // Light mode, when the browser prefers it.
        style += "@media (prefers-color-scheme: light) {\n";
        style += this.appendPreHtmlColoring(false, "xmq_auto");
        style += "}\n";
        // Forced light mode (--bg=light).
        style += this.appendPreHtmlColoring(false, "xmq_light");
        this.style = { pre: style, post: null };
    }

    /** Java XMQTheme.appendPreHtmlColoring, C append_pre_html_coloring: the css of the pre. */
    private appendPreHtmlColoring(dark: boolean, clazz: string): string
    {
        const colors = dark ? this.colors_darkbg : this.colors_lightbg;
        let s = "pre." + clazz + "{white-space:pre-wrap;word-break:break-all;border-radius:2px;background-color:#";
        // The bg color, or the default when not set.
        let def = colors[XMQ_COLOR_BG_INDEX];
        s += def.r === -1 ? (dark ? "263338" : "fffcf2") : hex(def);
        s += ";border:solid 1px " + (dark ? "#555555" : "#888888") +
            ";display:block;width:fit-content;margin-left:auto;margin-right:auto;padding:1em;color:#";
        // The fg color, or the default when not set.
        def = colors[XMQ_COLOR_FG_INDEX];
        s += def.r === -1 ? (dark ? "ffffff" : "000000") : hex(def);
        s += ";}\n";
        for (let i = 0; i < NUM_XMQ_COLOR_NAMES; ++i)
        {
            def = colors[i];
            // A color that the theme does not set (eg FG and BG, used above) has no rule.
            if (def.r === -1) continue;
            s += "pre." + clazz + " " + XMQ_COLOR_NAMES[i] + "{color:#" + hex(def) + ";";
            if (def.bold) s += "font-weight:600;";
            if (def.underline) s += "text-decoration:underline;";
            s += "}";
        }
        return s;
    }

    /** Java XMQTheme.installSingleColor, C install_single_color. */
    private installSingleColor(name: string, color: string, dark: boolean, light: boolean): boolean
    {
        const i = color_short_name_to_index(name);
        if (i < 0) return false;
        let ok = true;
        // Like Java and C, the color is changed also when it is not valid.
        if (dark)
        {
            const [d, valid] = string_to_color_def(color);
            this.colors_darkbg[i] = d;
            ok = ok && valid;
        }
        if (light)
        {
            const [d, valid] = string_to_color_def(color);
            this.colors_lightbg[i] = d;
            ok = ok && valid;
        }
        return ok;
    }

    /** Java XMQTheme.installSingleTheme, C install_theme: EN=#ff0000:EK=#00ff00_B, optionally dark+ or light+ first. */
    private installSingleTheme(spec: string): boolean
    {
        let dark = true;
        let light = true;
        let i = 0;
        const stop = spec.length;
        const plus = spec.indexOf("+");
        if (plus >= 0)
        {
            if (spec.startsWith("dark+")) light = false;
            else if (spec.startsWith("light+")) dark = false;
            else return false;
            i = plus + 1;
        }
        while (i < stop)
        {
            const eq = spec.indexOf("=", i);
            if (eq < 0) return false;
            // All the color names are three characters or less.
            if (eq - i > 3) return false;
            const name = spec.substring(i, eq);
            let col = spec.indexOf(":", i);
            if (col < 0) col = stop;
            i = eq + 1;
            if (col - i > 16) return false;
            // Like C, a color is read up to the colon (or the end).
            const color = col >= i ? spec.substring(i, col) : "";
            if (!this.installSingleColor(name, color, dark, light)) return false;
            i = col + 1;
        }
        return true;
    }

    /**
     * Java XMQTheme.installTheme, C installTheme: the default colors, then the theme
     * spec, one or two themes separated by a comma.
     * @returns True if the spec was understood.
     */
    installTheme(spec: string): boolean
    {
        this.installDefaultColors();
        if (spec.length > 2048) return false;
        const comma = spec.indexOf(",");
        const first = comma >= 0 ? spec.substring(0, comma) : spec;
        const second = comma >= 0 ? spec.substring(comma + 1) : "";
        let ok = this.installSingleTheme(first);
        ok = this.installSingleTheme(second) && ok;
        return ok;
    }
}

/**
 * Java XMQTheme.stringToColorDef, C string_to_color_def: "" is no color, else #rrggbb
 * with _B (bold) and _U (underline). The color and whether the text was valid.
 */
function string_to_color_def(s: string): [XMQColorDef, boolean]
{
    const def: XMQColorDef = { r: -1, g: -1, b: -1, bold: false, underline: false };
    if (s === "") return [def, true];
    if (s.length < 7 || s.charAt(0) !== "#") return [def, false];
    const r = hex2(s, 1), g = hex2(s, 3), b = hex2(s, 5);
    if (r < 0 || g < 0 || b < 0) return [def, false];
    def.r = r;
    def.g = g;
    def.b = b;
    let i = 7;
    for (let suffix = 0; suffix < 2 && i + 2 <= s.length; ++suffix)
    {
        if (s.charAt(i) !== "_") break;
        if (s.charAt(i + 1) === "B") def.bold = true;
        if (s.charAt(i + 1) === "U") def.underline = true;
        i += 2;
    }
    return [def, i === s.length];
}

/** Java XMQTheme.hex2: two hex digits, -1 if not. */
function hex2(s: string, i: number): number
{
    const h = /[0-9a-fA-F]/.test(s.charAt(i)) ? parseInt(s.charAt(i), 16) : -1;
    const l = /[0-9a-fA-F]/.test(s.charAt(i + 1)) ? parseInt(s.charAt(i + 1), 16) : -1;
    return h < 0 || l < 0 ? -1 : h * 16 + l;
}

/** Java XMQTheme.hex: rrggbb. */
function hex(def: XMQColorDef): string
{
    return [def.r, def.g, def.b].map(v => v.toString(16).padStart(2, "0")).join("");
}

/** Java XMQTheme.bgModeClass: the class of a background, 0 auto, 1 dark, 2 light. */
function bg_mode_class(bg: number): string
{
    if (bg === 1) return "xmq_dark";
    if (bg === 2) return "xmq_light";
    return "xmq_auto";
}

/** Java XMQTheme.colorShortNameToIndex, C colorShortNameToIndex. */
function color_short_name_to_index(name: string): number
{
    return ["C", "Q", "E", "NS", "EN", "EK", "EKV", "AK", "AKV", "CP", "NSD", "UW", "XSL", "XML", "FG", "BG"].indexOf(name);
}

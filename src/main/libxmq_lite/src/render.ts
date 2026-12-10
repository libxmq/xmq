/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/**
 * The html rendering: the xmq of a document, pretty printed and syntax colored in html, like
 * xmq FILE :render-html (the setup of Java Cli.setupRender and C xmqSetupDefaultColors for
 * render-html).
 */

import { color_tokens, is_xmq_content } from "./colortokens.js";
import { print_rendered, type PrintOptions } from "./printer.js";
import { XMQTheme } from "./theme.js";
import type { XMQDoc } from "./xmqdoc.js";

/** The colors of the html: the options of renderHtml, renderHtmlStyle and tokenizeHtml. */
export interface HtmlColorOptions
{
    /**
     * The colors, like --theme= of xmq: a list of NAME=#rrggbb separated by colons, with
     * _B (bold) and _U (underline) after a color, eg "EN=#ff0000:EK=#00ff00_B". The names
     * are C (comment), Q (quote), E (entity), NS (namespace), EN (element name), EK
     * (element key), EKV (element value), AK (attribute key), AKV (attribute value), CP
     * (compound parentheses), NSD (namespace declaration), UW (unicode whitespace), XSL
     * (the xsl namespace), XML (embedded xml), FG and BG (the text and background of the pre). A theme can
     * start with dark+ or light+ to set the colors of one background only, and two
     * themes can be given separated by a comma. The default colors are those of xmq.
     */
    theme?: string;
    /**
     * The background: "auto" (the default) follows the preference of the browser
     * (prefers-color-scheme), "dark" and "light" force it (--bg=dark|light), the pre gets
     * the class xmq_auto, xmq_dark or xmq_light.
     */
    bg?: "auto" | "dark" | "light";
    /** The id of the pre element (--id=). */
    id?: string;
    /** An extra class of the pre element (--class=). */
    class?: string;
}

/** The options of renderHtml and renderHtmlStyle, the render-html options of xmq. */
export interface RenderHtmlOptions extends PrintOptions, HtmlColorOptions
{
    /**
     * Render a whole html page with the style sheet, like render-html without --nostyle.
     * The default is only the pre element (--nostyle).
     */
    page?: boolean;
}

/** The options of tokenizeHtml. */
export interface TokenizeHtmlOptions extends HtmlColorOptions
{
    /** Where the xmq comes from, eg a file name, used in the error messages. Default "-". */
    source?: string;
}

/** The theme of the options, set up for html like xmq render-html. */
function html_theme(options: RenderHtmlOptions): XMQTheme
{
    const theme = new XMQTheme();
    theme.installDefault();
    if (options.theme !== undefined && !theme.installTheme(options.theme))
    {
        // xmq ignores a theme it does not understand, the library says so.
        throw new Error("libxmq: the theme is not valid: " + options.theme);
    }
    const bg = options.bg === "dark" ? 1 : options.bg === "light" ? 2 : 0;
    theme.setupHtmlColoring(!(options.page ?? false), bg, options.id ?? null, options.class ?? null);
    return theme;
}

/** The document rendered as html, see renderHtml. */
export function render_html(doc: XMQDoc, options: RenderHtmlOptions): string
{
    return print_rendered(doc, options, html_theme(options));
}

/** The style sheet of the html rendering, see renderHtmlStyle. */
export function render_html_style(options: RenderHtmlOptions): string
{
    const theme = html_theme({ ...options, page: true });
    return theme.style?.pre ?? "";
}

/** The xmq text with its tokens colored as html, see tokenizeHtml. */
export function tokenize_html(xmq: string, options: TokenizeHtmlOptions): string
{
    if (!is_xmq_content(xmq))
    {
        // Like xmq tokenize, xml, html and json are not tokenized.
        throw new Error("libxmq: you can only tokenize the xmq format");
    }
    return color_tokens(xmq, options.source ?? "-", html_theme({ ...options, page: false }));
}

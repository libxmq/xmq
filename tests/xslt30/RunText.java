/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.Map;

import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.xslt30.Xslt30.StaticParam;

/**
   Run the stylesheets of run.txt, which describes the format, with the XSLT 3.0 engine of xmqj and
   compare the results with the expected ones. The same as xslt30_static.c does for xmq.

     java -cp build/classes:. org.libxmq.imp.xml.xslt30.RunText run.txt

   Prints the cases that fail. A case that needs a part of the engine that is not ported is not yet,
   it is counted.
*/
public class RunText
{
    private static final long STACK = 1L << 30;

    private static int passed_, notYet_, failed_;

    private static String errorText(Xslt30Error e)
    {
        if (e.notImplemented && e.text.equals("not ported yet")) throw e;
        return e.notImplemented ? "not implemented" : e.code;
    }

    /** The messages in [], then the results, or the error code. */
    private static String run(XmlDocument sheet, XmlDocument source, Xslt30.Settings settings)
    {
        StringBuilder out = new StringBuilder();
        Xslt30.Start start = new Xslt30.Start();
        start.source = source;
        if (source == null)
        {
            start.templateUri = Xslt30.XSL_NS;
            start.templateName = "initial-template";
        }
        start.messages = new Xslt30.Messages()
        {
            @Override
            public void message(String xml, boolean terminate)
            {
                out.append('[').append(xml).append("] ");
            }
        };
        start.assertions = true;
        start.compile = settings;
        Xslt30.Run r;
        try
        {
            r = Xslt30Run.run(Xslt30Compile.compile(sheet, settings), start);
        }
        catch (Xslt30Error e)
        {
            return out + errorText(e);
        }
        for (Xslt30.Result d = r.results; d != null; d = d.next)
        {
            if (d != r.results) out.append(" {").append(d.uri).append('}');
            try
            {
                out.append(Xslt30Output.serialize(r, d).replace("\n", "\\n"));
            }
            catch (Xslt30Error e)
            {
                out.append(errorText(e));
            }
        }
        return out.toString();
    }

    private static void runFile(String file) throws IOException
    {
        Map<String, String> modules = new HashMap<>();
        Xslt30.Settings settings = new Xslt30.Settings();
        String source = null;
        for (String line : Files.readString(Path.of(file)).split("\n"))
        {
            String[] f = line.split("\t", 4);
            if (line.isEmpty() || line.startsWith("#")) continue;
            if (f[0].equals("module")) modules.putIfAbsent(f[1], line.split("\t", 3)[2]);
            else if (f[0].equals("package")) settings.packages.add(ModuleText.parse(f[2], "file:///test/" + f[1]));
            else if (f[0].equals("source")) source = f[1].equals("none") ? null : line.split("\t", 2)[1];
            else if (f[0].equals("param"))
            {
                StaticParam p = new StaticParam();
                p.local = f[1];
                p.select = f[2];
                settings.staticParams.add(p);
            }
            else if (f[0].equals("run") && f.length == 4)
            {
                Map<String, String> m = modules;
                settings.loader = uri ->
                {
                    String body = m.get(uri.substring(uri.lastIndexOf('/') + 1));
                    return body != null ? ModuleText.parse(body, uri) : null;
                };
                String got;
                try
                {
                    got = run(ModuleText.parse(f[3], "file:///test/main"), source != null ? ModuleText.parse(source, "file:///test/source") : null, settings);
                    if (got.equals(f[2])) passed_++;
                    else
                    {
                        failed_++;
                        System.out.println("ERROR: " + f[1] + "\nexpected " + f[2] + "\ngot      " + got);
                    }
                }
                catch (Xslt30Error e)
                {
                    notYet_++;
                }
                modules = new HashMap<>();
                settings = new Xslt30.Settings();
            }
            else throw new IOException("cannot read the line " + line);
        }
    }

    public static void main(String[] args) throws Exception
    {
        Throwable[] error = new Throwable[1];
        Thread t = new Thread(null, () ->
        {
            try
            {
                for (String file : args) runFile(file);
            }
            catch (Throwable e)
            {
                error[0] = e;
            }
        }, "run", STACK);
        t.start();
        t.join();
        if (error[0] != null)
        {
            error[0].printStackTrace();
            System.exit(2);
        }
        System.out.println("XSLT 3.0 own cases: " + passed_ + " passed, " + notYet_ + " not yet, " + failed_ + " failed");
        System.exit(failed_ > 0 ? 1 : 0);
    }
}

/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp;

import java.io.BufferedOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.PrintStream;
import java.net.StandardProtocolFamily;
import java.net.UnixDomainSocketAddress;
import java.nio.ByteBuffer;
import java.nio.channels.ServerSocketChannel;
import java.nio.channels.SocketChannel;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/**
 * The java daemon: a running xmqj that executes the command lines sent by src/main/c/xmqjd/xmqjd.c,
 * where the protocol is described. It saves the start of java for each command.
 *
 * Several requests can run at the same time, eg xmqj a.xmq :to-xml | xmqj - :to-xmq. Each has its own
 * stdin, stdout, stderr and environment, which its threads inherit. System.in, System.out and
 * System.err are replaced with streams that find those of the request. The current directory cannot
 * be changed in java, a request from another directory is refused and then xmqj is started as usual.
 */
final class Daemon
{
    /** What a request has instead of that of the process. */
    private static final class Request
    {
        InputStream in;
        PrintStream out;
        PrintStream err;
        boolean terminal;
        Map<String, String> env = new HashMap<>();
        String[] args;
    }

    private static final InheritableThreadLocal<Request> request_ = new InheritableThreadLocal<>();

    /** The number of requests that are running, and when the last one ended. */
    private static int active_;
    private static long last_used_ = System.nanoTime();

    private Daemon()
    {
    }

    /** True in a request to the daemon. */
    static boolean active()
    {
        return request_.get() != null;
    }

    /**
     * An environment variable of the caller.
     * @param name The variable.
     * @return The value or null.
     */
    static String getenv(String name)
    {
        Request r = request_.get();
        return r == null ? System.getenv(name) : r.env.get(name);
    }

    /** The environment of the caller. */
    static Map<String, String> environment()
    {
        Request r = request_.get();
        return r == null ? System.getenv() : r.env;
    }

    /** True if the stdout of the caller is a terminal, only valid when active. */
    static boolean terminal()
    {
        return request_.get().terminal;
    }

    /** Let a process have the environment of the caller, and find its program in the PATH of the caller. */
    static void prepare(ProcessBuilder pb)
    {
        Request r = request_.get();
        pb.environment().clear();
        pb.environment().putAll(r.env);
        String program = pb.command().get(0);
        String path = r.env.get("PATH");
        if (path == null || program.indexOf('/') >= 0) return;
        for (String dir : path.split(":"))
        {
            Path p = Path.of(dir.isEmpty() ? "." : dir, program);
            if (Files.isExecutable(p) && !Files.isDirectory(p))
            {
                pb.command().set(0, p.toString());
                return;
            }
        }
        // It is not in the PATH of the caller, it must not be found in that of the daemon.
        pb.command().set(0, "/nonexistent/" + program);
    }

    /**
     * Run the daemon until it is stopped, or not used for some time.
     * @param socket The path of the socket. Its directory was made by xmqjd for this daemon only.
     * @param max_idle Exit when no command has been run for this many seconds.
     * @throws IOException If the socket cannot be used.
     */
    static void serve(String socket, long max_idle) throws IOException
    {
        Path path = Path.of(socket);
        String cwd = Path.of("").toRealPath().toString();
        long idle = max_idle * 1_000_000_000L;
        InputStream in = System.in;
        PrintStream out = System.out;
        PrintStream err = System.err;
        System.setIn(new SwitchIn(in));
        System.setOut(new SwitchPrint(out, false));
        System.setErr(new SwitchPrint(err, true));

        ServerSocketChannel server = ServerSocketChannel.open(StandardProtocolFamily.UNIX);
        server.bind(UnixDomainSocketAddress.of(path));
        Thread timer = new Thread(() -> stopWhenIdle(path, idle), "idle");
        timer.setDaemon(true);
        timer.start();
        while (true)
        {
            SocketChannel client = server.accept();
            synchronized (Daemon.class)
            {
                active_++;
            }
            new Thread(() -> handle(client, path, cwd), "request").start();
        }
    }

    private static void stopWhenIdle(Path path, long idle)
    {
        while (true)
        {
            try
            {
                Thread.sleep(200);
            }
            catch (InterruptedException e)
            {
                return;
            }
            synchronized (Daemon.class)
            {
                if (active_ == 0 && System.nanoTime() - last_used_ > idle) stop(path);
            }
        }
    }

    /** Remove the files of the daemon and exit. */
    private static void stop(Path path)
    {
        try
        {
            Files.deleteIfExists(path);
            Files.deleteIfExists(path.resolveSibling("log"));
            Files.deleteIfExists(path.getParent());
        }
        catch (IOException e)
        {
            // Something else is in the directory, it stays.
        }
        Runtime.getRuntime().halt(0);
    }

    private static void handle(SocketChannel client, Path path, String cwd)
    {
        try (client)
        {
            Connection c = new Connection(client);
            byte[] head = c.read(7);
            if (head == null || !new String(head, 0, 5, StandardCharsets.ISO_8859_1).equals("XMQJ1")) return;
            if (head[5] == 'S') stop(path);
            Request r = new Request();
            r.terminal = head[6] == 1;
            boolean same = c.readString().equals(cwd);
            if (head[5] == 'P')
            {
                c.frame(same ? 'X' : 'F', 0, null, 0);
                return;
            }
            for (int n = c.readNumber(); n > 0; n--)
            {
                String s = c.readString();
                int eq = s.indexOf('=');
                if (eq > 0) r.env.put(s.substring(0, eq), s.substring(eq + 1));
            }
            r.args = new String[c.readNumber()];
            for (int i = 0; i < r.args.length; i++) r.args[i] = c.readString();
            if (!same)
            {
                c.frame('F', 0, null, 0);
                return;
            }
            r.in = c.stdin();
            // The same buffering as in Main.main.
            if (r.terminal) r.out = new PrintStream(new BufferedOutputStream(c.output('O')), true, StandardCharsets.UTF_8);
            else r.out = new PrintStream(new Main.CStdout(c.output('O')), false, StandardCharsets.UTF_8);
            r.err = new PrintStream(new BufferedOutputStream(c.output('E')), true, errCharset());
            request_.set(r);
            int status = Main.runWithLargeStack(r.args);
            r.out.flush();
            r.err.flush();
            c.frame('X', status, null, 0);
        }
        catch (IOException e)
        {
            // The client is gone.
        }
        finally
        {
            request_.remove();
            synchronized (Daemon.class)
            {
                active_--;
                last_used_ = System.nanoTime();
            }
        }
    }

    /** The charset that java uses for stderr. */
    private static Charset errCharset()
    {
        for (String p : new String[] { "stderr.encoding", "sun.stderr.encoding", "native.encoding" })
        {
            String name = System.getProperty(p);
            if (name != null && !name.isEmpty()) return Charset.forName(name);
        }
        return Charset.defaultCharset();
    }

    /** The frames and strings of the protocol. */
    private static final class Connection
    {
        private final SocketChannel channel;

        Connection(SocketChannel channel)
        {
            this.channel = channel;
        }

        /** Read exactly n bytes, or null if the client is gone. */
        byte[] read(int n) throws IOException
        {
            ByteBuffer b = ByteBuffer.allocate(n);
            while (b.hasRemaining())
            {
                if (channel.read(b) < 0) return null;
            }
            return b.array();
        }

        byte[] need(int n) throws IOException
        {
            byte[] b = read(n);
            if (b == null) throw new IOException("the client is gone");
            return b;
        }

        int readNumber() throws IOException
        {
            return ByteBuffer.wrap(need(4)).getInt();
        }

        String readString() throws IOException
        {
            return new String(need(readNumber()), StandardCharsets.UTF_8);
        }

        /** Send a frame, for X and I the length is a number without any bytes. */
        synchronized void frame(char type, int number, byte[] data, int off) throws IOException
        {
            int n = data == null ? 0 : number;
            ByteBuffer b = ByteBuffer.allocate(5 + n);
            b.put((byte)type).putInt(number);
            if (data != null) b.put(data, off, n);
            b.flip();
            while (b.hasRemaining()) channel.write(b);
        }

        OutputStream output(char type)
        {
            return new OutputStream()
            {
                @Override public void write(int b) throws IOException
                {
                    frame(type, 1, new byte[] { (byte)b }, 0);
                }

                @Override public void write(byte[] b, int off, int len) throws IOException
                {
                    if (len > 0) frame(type, len, b, off);
                }
            };
        }

        InputStream stdin()
        {
            return new InputStream()
            {
                private byte[] buf = new byte[0];
                private int pos;
                private boolean end;

                private synchronized boolean fill() throws IOException
                {
                    if (pos < buf.length) return true;
                    if (end) return false;
                    frame('I', 0, null, 0);
                    buf = need(readNumber());
                    pos = 0;
                    end = buf.length == 0;
                    return !end;
                }

                @Override public synchronized int read() throws IOException
                {
                    return fill() ? buf[pos++] & 0xFF : -1;
                }

                @Override public synchronized int read(byte[] b, int off, int len) throws IOException
                {
                    if (len == 0) return 0;
                    if (!fill()) return -1;
                    int n = Math.min(len, buf.length - pos);
                    System.arraycopy(buf, pos, b, off, n);
                    pos += n;
                    return n;
                }
            };
        }
    }

    /** System.in, the stdin of the request. */
    private static final class SwitchIn extends InputStream
    {
        private final InputStream process;

        SwitchIn(InputStream process)
        {
            this.process = process;
        }

        private InputStream from()
        {
            Request r = request_.get();
            return r == null ? process : r.in;
        }

        @Override public int read() throws IOException { return from().read(); }
        @Override public int read(byte[] b, int off, int len) throws IOException { return from().read(b, off, len); }
        @Override public int available() throws IOException { return from().available(); }
    }

    /**
     * System.out or System.err, that of the request. Every method is passed on, a PrintStream with an
     * OutputStream that switches would hold its lock while the client of one request does not read.
     */
    private static final class SwitchPrint extends PrintStream
    {
        private final PrintStream process;
        private final boolean err;

        SwitchPrint(PrintStream process, boolean err)
        {
            super(process);
            this.process = process;
            this.err = err;
        }

        private PrintStream to()
        {
            Request r = request_.get();
            if (r == null) return process;
            return err ? r.err : r.out;
        }

        @Override public void flush() { to().flush(); }
        @Override public void close() { to().flush(); }
        @Override public boolean checkError() { return to().checkError(); }
        @Override public void write(int b) { to().write(b); }
        @Override public void write(byte[] b) throws IOException { to().write(b); }
        @Override public void write(byte[] b, int off, int len) { to().write(b, off, len); }
        @Override public void print(boolean x) { to().print(x); }
        @Override public void print(char x) { to().print(x); }
        @Override public void print(int x) { to().print(x); }
        @Override public void print(long x) { to().print(x); }
        @Override public void print(float x) { to().print(x); }
        @Override public void print(double x) { to().print(x); }
        @Override public void print(char[] x) { to().print(x); }
        @Override public void print(String x) { to().print(x); }
        @Override public void print(Object x) { to().print(x); }
        @Override public void println(boolean x) { to().println(x); }
        @Override public void println(char x) { to().println(x); }
        @Override public void println(int x) { to().println(x); }
        @Override public void println(long x) { to().println(x); }
        @Override public void println(float x) { to().println(x); }
        @Override public void println(double x) { to().println(x); }
        @Override public void println(char[] x) { to().println(x); }
        @Override public void println(String x) { to().println(x); }
        @Override public void println(Object x) { to().println(x); }
        @Override public void println() { to().println(); }
        @Override public PrintStream printf(String f, Object... a) { to().printf(f, a); return this; }
        @Override public PrintStream printf(Locale l, String f, Object... a) { to().printf(l, f, a); return this; }
        @Override public PrintStream format(String f, Object... a) { to().format(f, a); return this; }
        @Override public PrintStream format(Locale l, String f, Object... a) { to().format(l, f, a); return this; }
        @Override public PrintStream append(CharSequence s) { to().append(s); return this; }
        @Override public PrintStream append(CharSequence s, int b, int e) { to().append(s, b, e); return this; }
        @Override public PrintStream append(char c) { to().append(c); return this; }
    }
}

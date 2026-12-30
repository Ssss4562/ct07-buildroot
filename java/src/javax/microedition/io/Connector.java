package javax.microedition.io;

import java.io.*;
import java.net.*;
import javax.net.ssl.*;
import org.recompile.mobile.Mobile;

public final class Connector {
    public static final int READ = 1, WRITE = 2, READ_WRITE = 3;
    private static final int CONNECT_MS = 15000;
    private static final boolean ONLINE = Boolean.getBoolean("ct07.online");

    public static Connection open(String name) throws IOException {
        return open(name, READ_WRITE);
    }

    public static Connection open(String name, int mode) throws IOException {
        return open(name, mode, false);
    }

    public static Connection open(String name, int mode, boolean timeouts) throws IOException {
        if (mode < READ || mode > READ_WRITE || name == null || name.indexOf(':') <= 0)
            throw new IllegalArgumentException();
        if (name.startsWith("resource:")) {
            return new InputConnection() {
                public InputStream openInputStream() throws IOException {
                    InputStream stream = Mobile.getPlatform().loader.getMIDletResourceAsSiemensStream(name.substring(9));
                    if (stream == null) throw new FileNotFoundException(name);
                    return stream;
                }
                public DataInputStream openDataInputStream() throws IOException {
                    return new DataInputStream(openInputStream());
                }
                public void close() {}
            };
        }
        if (!ONLINE) throw new SecurityException("Launch JAR with Internet access");
        int timeout = timeouts ? 15000 : 60000;
        if (name.regionMatches(true, 0, "http://", 0, 7) ||
            name.regionMatches(true, 0, "https://", 0, 8)) {
            URL url = new URL(name);
            if (url.getHost().isEmpty()) throw new MalformedURLException();
            HttpURLConnection http = (HttpURLConnection)url.openConnection();
            http.setConnectTimeout(CONNECT_MS);
            http.setReadTimeout(timeout);
            http.setInstanceFollowRedirects(false);
            http.setRequestProperty("User-Agent", "CT07/1.0 Profile/MIDP-2.0 Configuration/CLDC-1.1");
            return http instanceof HttpsURLConnection ? new SecureWeb(http, mode) : new Web(http, mode);
        }
        if (name.startsWith("socket://") || name.startsWith("ssl://")) {
            URI uri;
            try { uri = new URI(name); }
            catch (URISyntaxException e) { throw new IOException(e); }
            if (uri.getHost() == null || uri.getPort() < 1 || uri.getPort() > 65535)
                throw new ConnectionNotFoundException("Missing host or port");
            Socket socket = new Socket();
            try {
                socket.connect(new InetSocketAddress(uri.getHost(), uri.getPort()), CONNECT_MS);
                if (timeouts) socket.setSoTimeout(timeout);
                if ("socket".equals(uri.getScheme())) return new Tcp(socket, mode);
                SSLSocketFactory factory = (SSLSocketFactory)SSLSocketFactory.getDefault();
                SSLSocket tls = (SSLSocket)factory.createSocket(socket, uri.getHost(), uri.getPort(), true);
                SSLParameters params = tls.getSSLParameters();
                params.setEndpointIdentificationAlgorithm("HTTPS");
                tls.setSSLParameters(params);
                tls.setSoTimeout(timeout);
                tls.startHandshake();
                if (!timeouts) tls.setSoTimeout(0);
                return new SecureTcp(tls, mode);
            } catch (IOException | RuntimeException e) {
                socket.close();
                throw e;
            }
        }
        throw new ConnectionNotFoundException("Unsupported protocol");
    }

    public static InputStream openInputStream(String name) throws IOException {
        InputConnection c = (InputConnection)open(name, READ);
        try {
            return new FilterInputStream(c.openInputStream()) {
                public void close() throws IOException { try { super.close(); } finally { c.close(); } }
            };
        } catch (IOException | RuntimeException e) { c.close(); throw e; }
    }

    public static OutputStream openOutputStream(String name) throws IOException {
        Connection connection = open(name, WRITE);
        try {
            if (!(connection instanceof OutputConnection)) throw new IOException("Read only");
            OutputConnection c = (OutputConnection)connection;
            return new FilterOutputStream(c.openOutputStream()) {
                public void write(byte[] b, int off, int len) throws IOException { out.write(b, off, len); }
                public void close() throws IOException {
                    try {
                        super.close();
                        if (c instanceof Web) ((Web)c).getResponseCode();
                    } finally { c.close(); }
                }
            };
        } catch (IOException | RuntimeException e) { connection.close(); throw e; }
    }

    public static DataInputStream openDataInputStream(String name) throws IOException {
        return new DataInputStream(openInputStream(name));
    }
    public static DataOutputStream openDataOutputStream(String name) throws IOException {
        return new DataOutputStream(openOutputStream(name));
    }

    private abstract static class Streams implements StreamConnection {
        final int mode;
        boolean closed;
        Streams(int mode) { this.mode = mode; }
        void check(int flag) throws IOException {
            if (closed || (mode & flag) == 0) throw new IOException("Closed or invalid access mode");
        }
        public DataInputStream openDataInputStream() throws IOException {
            return new DataInputStream(openInputStream());
        }
        public DataOutputStream openDataOutputStream() throws IOException {
            return new DataOutputStream(openOutputStream());
        }
    }

    private static class Web extends Streams implements HttpConnection {
        final HttpURLConnection c;
        final URL url;
        Web(HttpURLConnection c, int mode) { super(mode); this.c = c; url = c.getURL(); }
        public InputStream openInputStream() throws IOException {
            check(READ);
            return c.getInputStream();
        }
        public OutputStream openOutputStream() throws IOException {
            check(WRITE);
            c.setDoOutput(true);
            return c.getOutputStream();
        }
        public void close() { closed = true; c.disconnect(); }
        public String getURL() { return url.toString(); }
        public String getHost() { return url.getHost(); }
        public String getFile() { return url.getPath(); }
        public String getQuery() { return url.getQuery(); }
        public String getRef() { return url.getRef(); }
        public int getPort() { return url.getPort() < 0 ? url.getDefaultPort() : url.getPort(); }
        public String getProtocol() { return url.getProtocol(); }
        public String getType() { return c.getContentType(); }
        public String getEncoding() { return c.getContentEncoding(); }
        public long getLength() { return c.getContentLengthLong(); }
        public long getDate() { return c.getDate(); }
        public long getExpiration() { return c.getExpiration(); }
        public long getLastModified() { return c.getLastModified(); }
        public String getHeaderField(int n) { return c.getHeaderField(n); }
        public String getHeaderField(String key) { return c.getHeaderField(key); }
        public long getHeaderFieldDate(String key, long def) { return c.getHeaderFieldDate(key, def); }
        public int getHeaderFieldInt(String key, int def) { return c.getHeaderFieldInt(key, def); }
        public String getHeaderFieldKey(int n) { return c.getHeaderFieldKey(n); }
        public String getRequestMethod() { return c.getRequestMethod(); }
        public String getRequestProperty(String key) { return c.getRequestProperty(key); }
        public int getResponseCode() throws IOException { check(mode); return c.getResponseCode(); }
        public String getResponseMessage() throws IOException { check(mode); return c.getResponseMessage(); }
        public void setRequestMethod(String method) throws IOException { c.setRequestMethod(method); }
        public void setRequestProperty(String key, String value) { c.setRequestProperty(key, value); }
    }

    private static class Tcp extends Streams implements SocketConnection {
        final Socket s;
        Tcp(Socket socket, int mode) { super(mode); s = socket; }
        public void close() throws IOException { closed = true; s.close(); }
        public InputStream openInputStream() throws IOException { check(READ); return s.getInputStream(); }
        public OutputStream openOutputStream() throws IOException { check(WRITE); return s.getOutputStream(); }
        public String getAddress() { return s.getInetAddress().getHostAddress(); }
        public String getLocalAddress() { return s.getLocalAddress().getHostAddress(); }
        public int getLocalPort() { return s.getLocalPort(); }
        public int getPort() { return s.getPort(); }
        public int getSocketOption(byte option) throws IOException {
            switch (option) {
                case DELAY: return s.getTcpNoDelay() ? 0 : 1;
                case KEEPALIVE: return s.getKeepAlive() ? 1 : 0;
                case LINGER: return Math.max(0, s.getSoLinger());
                case RCVBUF: return s.getReceiveBufferSize();
                case SNDBUF: return s.getSendBufferSize();
                default: throw new IllegalArgumentException();
            }
        }
        public void setSocketOption(byte option, int value) throws IOException {
            switch (option) {
                case DELAY: s.setTcpNoDelay(value == 0); break;
                case KEEPALIVE: s.setKeepAlive(value != 0); break;
                case LINGER: s.setSoLinger(value > 0, value); break;
                case RCVBUF: s.setReceiveBufferSize(value); break;
                case SNDBUF: s.setSendBufferSize(value); break;
                default: throw new IllegalArgumentException();
            }
        }
    }

    private static final class SecureTcp extends Tcp implements SecureConnection {
        SecureTcp(SSLSocket socket, int mode) { super(socket, mode); }
        public SecurityInfo getSecurityInfo() throws IOException {
            SSLSession session = ((SSLSocket)s).getSession();
            return new TlsInfo(session.getCipherSuite(), session.getProtocol(), session.getPeerCertificates());
        }
    }

    private static final class SecureWeb extends Web implements HttpsConnection {
        SecureWeb(HttpURLConnection http, int mode) { super(http, mode); }
        public SecurityInfo getSecurityInfo() throws IOException {
            HttpsURLConnection https = (HttpsURLConnection)c;
            getResponseCode();
            return new TlsInfo(https.getCipherSuite(), "", https.getServerCertificates());
        }
    }

    private static final class TlsInfo implements SecurityInfo, javax.microedition.pki.Certificate {
        final String cipher, version;
        final java.security.cert.X509Certificate cert;
        TlsInfo(String cipher, String protocol, java.security.cert.Certificate[] chain) {
            this.cipher = cipher;
            version = protocol.replace("TLSv", "");
            cert = (java.security.cert.X509Certificate)chain[0];
        }
        public String getProtocolName() { return "TLS"; }
        public String getProtocolVersion() { return version; }
        public String getCipherSuite() { return cipher; }
        public javax.microedition.pki.Certificate getServerCertificate() { return this; }
        public String getSubject() { return cert.getSubjectX500Principal().getName(); }
        public String getIssuer() { return cert.getIssuerX500Principal().getName(); }
        public String getType() { return cert.getType(); }
        public String getVersion() { return Integer.toString(cert.getVersion()); }
        public String getSigAlgName() { return cert.getSigAlgName(); }
        public long getNotBefore() { return cert.getNotBefore().getTime(); }
        public long getNotAfter() { return cert.getNotAfter().getTime(); }
        public String getSerialNumber() { return cert.getSerialNumber().toString(16); }
    }
}

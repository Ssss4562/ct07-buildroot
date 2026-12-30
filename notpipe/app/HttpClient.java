package io.github.gohoski.notpipe.http;
import java.io.*;

public final class HttpClient {
    public static final int VIDEO_TIMEOUT = 13000;
    public static DataInputStream input;
    static OutputStream output;
    public static void open() throws Exception {
        FileDescriptor fd = new FileDescriptor();
        java.lang.reflect.Field field = FileDescriptor.class.getDeclaredField("descriptor");
        field.setAccessible(true);
        field.setInt(fd, 4);
        input = new DataInputStream(new FileInputStream(fd));
        output = new FileOutputStream(fd);
    }
    public static synchronized void send(String command) throws IOException {
        output.write(command.getBytes("UTF-8"));
        output.flush();
    }
    public static InputStream execute(HttpRequest request, int timeout) throws IOException {
        if (!"GET".equals(request.getMethod()))
            throw new IOException("Only search and video metadata supported");
        return new ByteArrayInputStream(executeToString(request, timeout).getBytes("UTF-8"));
    }
    public static String executeToString(HttpRequest request) throws IOException {
        return executeToString(request, VIDEO_TIMEOUT);
    }
    public static String executeToString(HttpRequest request, int timeout) throws IOException {
        send("G" + request.getBaseUrl() + request.getEndpoint() + "\n");
        int length = input.readInt();
        if (length <= 0 || length > 2097152)
            throw new IOException("Network " + length);
        byte[] response = new byte[length];
        input.readFully(response);
        return new String(response, "UTF-8");
    }
}

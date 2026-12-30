import java.io.*;
import java.net.*;
import javax.microedition.io.*;

public class CheckNetwork {
    public static void main(String[] args) throws Exception {
        if (!Boolean.getBoolean("ct07.online")) {
            try { Connector.open("socket://127.0.0.1:1"); throw new AssertionError(); }
            catch (SecurityException expected) { System.out.println("Offline blocked"); }
            return;
        }
        try (ServerSocket server = new ServerSocket(0, 2, InetAddress.getByName("127.0.0.1"))) {
            String address = "127.0.0.1:" + server.getLocalPort();
            server.setSoTimeout(5000);
            Thread peer = new Thread(() -> {
                try {
                    try (Socket s = server.accept()) {
                        s.setSoTimeout(5000);
                        BufferedReader r = new BufferedReader(new InputStreamReader(s.getInputStream(), "US-ASCII"));
                        if (!r.readLine().startsWith("POST /data ")) throw new IOException();
                        while (!r.readLine().isEmpty()) {}
                        if (r.read() != 'X') throw new IOException();
                        s.getOutputStream().write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nOK".getBytes("US-ASCII"));
                    }
                    try (Socket s = server.accept()) {
                        s.setSoTimeout(5000);
                        s.getOutputStream().write(s.getInputStream().read()+1);
                    }
                } catch (IOException e) { throw new RuntimeException(e); }
            });
            peer.start();
            HttpConnection c = (HttpConnection)Connector.open("http://" + address + "/data");
            c.setRequestMethod(HttpConnection.POST);
            try (OutputStream out = c.openOutputStream()) { out.write('X'); }
            if (c.getResponseCode() != 200 || c.getLength() != 2 || c.openInputStream().read() != 'O')
                throw new IOException();
            c.close();
            SocketConnection tcp = (SocketConnection)Connector.open("socket://" + address, 3, true);
            tcp.setSocketOption(SocketConnection.DELAY, 0);
            tcp.openDataOutputStream().writeByte(41);
            if (tcp.openDataInputStream().readUnsignedByte() != 42) throw new IOException();
            tcp.close();
            peer.join();
            System.out.println("HTTP POST and TCP OK");
        }
        for (String url : args) {
            HttpsConnection c = (HttpsConnection)Connector.open(url);
            System.out.println(c.getHost()+" "+c.getResponseCode()+" "+c.getSecurityInfo().getCipherSuite());
            if (c.getResponseCode() == 200) System.out.println("First byte "+c.openInputStream().read());
            c.close();
        }
    }
}

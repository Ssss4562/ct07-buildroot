import java.io.*;
import javax.microedition.lcdui.Display;
import javax.microedition.media.Manager;
import org.recompile.mobile.Mobile;
import org.recompile.mobile.MobilePlatform;

public class CT07 {
    private final boolean[] held = new boolean[128];

    void input(MobilePlatform platform, int event) {
        int raw = event & 127;
        boolean release = (event & 128) != 0;
        // The OK press opened the JAR in the shell. Its release belongs to the shell.
        if (release && !held[raw]) return;
        Display display = Mobile.getDisplay();
        if (display == null || display.getCurrent() == null) return;

        int index = "UDLRolr".indexOf(raw);
        int key = index >= 0 ? -1 - index : raw == 'g' ? Mobile.NOKIA_SEND : raw;
        if (release) {
            held[raw] = false;
            platform.keyReleased(key);
        } else if (held[raw]) {
            platform.keyRepeated(key);
        } else {
            held[raw] = true;
            platform.keyPressed(key);
        }
    }

    // A slow screen must never stall the MIDlet. Retain the newest complete
    // snapshot while the previous frame is being sent to the phone.
    static final class Screen implements Runnable {
        private final PrintStream out;
        private final int[] lcd;
        private int[] front = new int[240 * 320], back = new int[240 * 320];
        private final byte[] rgb = new byte[240 * 320 * 3];
        private boolean pending;
        private int initial = 2;

        Screen(PrintStream out, MobilePlatform platform) {
            this.out = out;
            lcd = ((java.awt.image.DataBufferInt)platform.getLCD().getRaster().getDataBuffer()).getData();
            Thread writer = new Thread(this::writeFrames, "LCD");
            writer.setDaemon(true);
            writer.start();
        }

        public synchronized void run() {
            if (initial > 0) {
                initial--;
                System.arraycopy(lcd, 0, front, 0, front.length);
                send();
                return;
            }
            if (java.util.Arrays.equals(lcd, pending ? back : front)) return;
            System.arraycopy(lcd, 0, back, 0, back.length);
            pending = true;
            notifyAll();
        }

        private void writeFrames() {
            try {
                for (;;) {
                    synchronized (this) {
                        while (!pending) wait();
                        pending = false;
                        int[] swap = front;
                        front = back;
                        back = swap;
                    }
                    long start = System.nanoTime();
                    send();
                    long rest = 16666667L - (System.nanoTime() - start);
                    if (rest > 0) Thread.sleep(rest / 1000000, (int)(rest % 1000000));
                }
            } catch (InterruptedException done) { Thread.currentThread().interrupt(); }
        }

        private void send() {
            for (int i = 0, j = 0; i < front.length; i++) {
                int p = front[i];
                rgb[j++] = (byte)(p >> 16);
                rgb[j++] = (byte)(p >> 8);
                rgb[j++] = (byte)p;
            }
            out.write(rgb, 0, rgb.length);
            if (out.checkError()) System.exit(0);
        }
    }

    public static void main(String[] args) throws Exception {
        PrintStream screen = System.out;
        System.setOut(System.err);
        final MobilePlatform platform = new MobilePlatform(240, 320);
        Mobile.setPlatform(platform);
        Mobile.sound = false;
        if (Boolean.getBoolean("ct07.audio")) {
            try { Mobile.sound = Manager.connect(new FileOutputStream("/proc/self/fd/3")); }
            catch (IOException error) { error.printStackTrace(); }
        }
        if (Mobile.sound) {
            System.setProperty("microedition.media.version", "1.1");
            System.setProperty("supports.audio.capture", "false");
            System.setProperty("supports.mixing", "false");
        }
        Screen display = new Screen(screen, platform);
        platform.setPainter(display);
        if (!platform.loadJar(new File(args[0]).toURI().toASCIIString())) System.exit(1);
        CT07 keypad = new CT07();
        new Thread(new Runnable() {
            public void run() { platform.runJar(); }
        }, "MIDlet").start();
        for (int event; (event = System.in.read()) != -1;) {
            try {
                if ((event & 127) < 32) Manager.completed(event);
                else keypad.input(platform, event);
            } catch (RuntimeException ex) {
                // A faulty MIDlet callback must not kill input for the rest of the session.
                ex.printStackTrace();
            }
        }
        try {
            platform.loader.shutdown();
        } catch (Exception failure) {
            failure.printStackTrace();
        }
        System.exit(0);
    }
}

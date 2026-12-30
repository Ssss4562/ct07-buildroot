package javax.microedition.media;

import java.io.*;
import java.util.ArrayList;
import javax.microedition.io.Connector;
import javax.microedition.media.control.VolumeControl;

public final class Manager {
    public static final String TONE_DEVICE_LOCATOR = "device://tone";
    private static final int LIMIT = 4 << 20;
    private static final Object lock = new Object();
    private static Clip current;
    private static int token, pending;
    private static boolean volumeOnly;
    private static OutputStream pipe;

    public static boolean connect(OutputStream out) {
        synchronized (lock) {
            if (pipe != null) return true;
            pipe = out;
            Thread writer = new Thread(Manager::writeAudio, "MMAPI");
            writer.setDaemon(true);
            writer.start();
            return true;
        }
    }

    // Only the writer can block on the system decoder. A burst of effects
    // replaces the pending clip, never queues stale sounds or more threads.
    private static void writeAudio() {
        try {
            for (;;) {
                final byte[] data;
                final int id, gain;
                synchronized (lock) {
                    while (pending == 0) lock.wait();
                    id = pending;
                    pending = 0;
                    data = current == null || volumeOnly ? null : current.data;
                    gain = current == null ? 0 : current.level;
                }
                int n = data == null ? 0 : data.length;
                pipe.write(new byte[]{(byte)id, (byte)gain, (byte)(n >> 16), (byte)(n >> 8), (byte)n});
                if (n != 0) pipe.write(data);
                pipe.flush();
            }
        } catch (IOException | InterruptedException error) {
            synchronized (lock) {
                pipe = null;
                if (current != null) current.finish(PlayerListener.ERROR);
            }
        }
    }

    private static void schedule(Clip clip) {
        current = clip;
        if (clip != null) {
            token = token % 31 + 1;
            clip.startTime = System.nanoTime();
        }
        volumeOnly = false;
        pending = token;
        lock.notifyAll();
    }

    public static void completed(int event) {
        synchronized (lock) {
            if (current == null || token != (event & 127)) return;
            if ((event & 128) != 0) current.finish(PlayerListener.ERROR);
            else if (current.remaining < 0 || --current.remaining > 0) schedule(current);
            else current.finish(PlayerListener.END_OF_MEDIA);
        }
    }

    public static Player createPlayer(InputStream stream, String type) throws IOException, MediaException {
        ByteArrayOutputStream data = new ByteArrayOutputStream();
        byte[] chunk = new byte[8192];
        for (int n; (n = stream.read(chunk)) != -1;) {
            if (data.size() + n > LIMIT) throw new MediaException("Audio exceeds 4 MiB");
            data.write(chunk, 0, n);
        }
        return new Clip(data.toByteArray(), type);
    }

    public static Player createPlayer(String locator) throws MediaException {
        if (TONE_DEVICE_LOCATOR.equals(locator)) return new Clip(new byte[0], "audio/x-tone-seq");
        try (InputStream stream = Connector.openInputStream(locator)) {
            return createPlayer(stream, null);
        } catch (IOException e) { throw new MediaException(e.toString()); }
    }

    public static String[] getSupportedContentTypes(String protocol) {
        return new String[]{"audio/midi","audio/x-midi","audio/wav","audio/x-wav","audio/mpeg","audio/amr"};
    }

    public static String[] getSupportedProtocols(String type) {
        return new String[]{"resource", "http", "https"};
    }

    public static void playTone(int note, int duration, int volume) {
        if (note < 0 || note > 127 || duration <= 0) throw new IllegalArgumentException();
        Player tone = frequency(440.0 * Math.pow(2, (note-69)/12.0), duration);
        ((VolumeControl)tone.getControl("VolumeControl")).setLevel(volume);
        tone.start();
    }

    public static Player frequency(double hz, long duration) {
        int count = (int)Math.min(30000, Math.max(1, duration)) * 16;
        java.nio.ByteBuffer wav = java.nio.ByteBuffer.allocate(44 + count*2).order(java.nio.ByteOrder.LITTLE_ENDIAN);
        wav.putInt(0x46464952).putInt(36 + count*2).putInt(0x45564157).putInt(0x20746d66);
        wav.putInt(16).putShort((short)1).putShort((short)1).putInt(16000).putInt(32000);
        wav.putShort((short)2).putShort((short)16).putInt(0x61746164).putInt(count*2);
        for (int i = 0; i < count; i++) {
            double envelope = Math.min(64, Math.min(i, count-1-i))/64.0;
            wav.putShort((short)(5000 * envelope * Math.sin(i * hz * Math.PI / 8000)));
        }
        return new Clip(wav.array(), "audio/x-wav");
    }

    private static final class Clip implements Player, VolumeControl {
        private byte[] data;
        private final String type;
        private final ArrayList<PlayerListener> listeners = new ArrayList<>();
        private volatile int state = UNREALIZED, level = 100;
        private volatile boolean muted;
        private int loops = 1, remaining;
        private long startTime, duration = TIME_UNKNOWN;
        Clip(byte[] data, String type) {
            this.data = data;
            this.type = type != null ? type : data.length > 3 && data[0] == 'M' && data[1] == 'T'
                    ? "audio/midi" : data.length > 3 && data[0] == 'R' ? "audio/x-wav" : "audio/mpeg";
        }
        public void addPlayerListener(PlayerListener l) {
            synchronized (lock) { if (l != null && !listeners.contains(l)) listeners.add(l); }
        }
        public void removePlayerListener(PlayerListener l) { synchronized (lock) { listeners.remove(l); } }
        private void event(String name, Object value) {
            for (PlayerListener l : listeners.toArray(new PlayerListener[0])) {
                try { l.playerUpdate(this, name, value); }
                catch (RuntimeException badListener) { badListener.printStackTrace(); }
            }
        }
        private void finish(String reason) {
            long elapsed = getMediaTime();
            if (reason.equals(PlayerListener.END_OF_MEDIA)) duration = elapsed;
            if (current == this) current = null;
            state = PREFETCHED;
            event(reason, reason.equals(PlayerListener.ERROR) ? "Audio unavailable" : Long.valueOf(elapsed));
        }
        public void realize() { if (state == UNREALIZED) state = REALIZED; }
        public void prefetch() { realize(); if (state == REALIZED) state = PREFETCHED; }
        public void deallocate() { stop(); if (state == PREFETCHED) state = REALIZED; }
        public void close() {
            synchronized (lock) {
                if (state == CLOSED) return;
                if (current == this) schedule(null);
                data = null;
                state = CLOSED;
                event(PlayerListener.CLOSED, null);
                listeners.clear();
            }
        }
        public String getContentType() { return type; }
        public long getDuration() { return duration; }
        public long getMediaTime() { return state == STARTED ? (System.nanoTime()-startTime)/1000 : 0; }
        public int getState() { return state; }
        public void setLoopCount(int count) {
            if (count < -1 || count == 0) throw new IllegalArgumentException();
            loops = count;
        }
        public long setMediaTime(long time) {
            synchronized (lock) {
                if (time <= 0 && current == this) schedule(this);
                return time <= 0 ? 0 : getMediaTime();
            }
        }
        public void start() {
            synchronized (lock) {
                if (state == STARTED || state == CLOSED) return;
                prefetch();
                if (pipe == null || muted || level == 0 || data.length == 0) return;
                if (current != null) current.finish(PlayerListener.STOPPED);
                remaining = loops;
                state = STARTED;
                schedule(this);
                event(PlayerListener.STARTED, Long.valueOf(0));
            }
        }
        public void stop() {
            synchronized (lock) {
                if (current != this) return;
                long elapsed = getMediaTime();
                schedule(null);
                state = PREFETCHED;
                event(PlayerListener.STOPPED, Long.valueOf(elapsed));
            }
        }
        public Control getControl(String name) { return name.endsWith("VolumeControl") ? this : null; }
        public Control[] getControls() { return new Control[]{this}; }
        public int getLevel() { return level; }
        public boolean isMuted() { return muted; }
        public int setLevel(int value) {
            synchronized (lock) {
                int old = level;
                level = Math.max(0, Math.min(100, value));
                if (level == 0) stop();
                else if (old != level && current == this && pending == 0) {
                    volumeOnly = true;
                    pending = token;
                    lock.notifyAll();
                }
                return level;
            }
        }
        public void setMute(boolean mute) { muted = mute; if (mute) stop(); }
    }
}

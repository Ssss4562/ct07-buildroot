package javax.microedition.rms;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import org.recompile.mobile.Mobile;

/** MIDP RMS. An empty record owns an ID. Only a deleted record is a null slot. */
public class RecordStore {
    public static final int AUTHMODE_ANY = 1, AUTHMODE_PRIVATE = 0;
    private static final Map<Path, RecordStore> stores = new HashMap<>();
    private static final int EXTENDED = 0x43540000; // next ID 0 is invalid in legacy files
    private static final int MAX_BYTES = 8 << 20;
    private static final int MAX_SLOTS = 65534;
    private final String name;
    private final Path file;
    private final List<byte[]> slots = new ArrayList<>();
    private final List<RecordListener> listeners = new ArrayList<>();
    private int opens, version = 1;
    private long modified;

    private static String component(String s) {
        if (s == null || s.isEmpty()) throw new IllegalArgumentException("Empty RMS name");
        // Preserve the usual FreeJ2ME names and encode path separators.
        if (s.equals(".") || s.equals("..") || s.startsWith("~ct07~") ||
                s.indexOf('/') >= 0 || s.indexOf(0) >= 0) {
            StringBuilder encoded = new StringBuilder("~ct07~");
            for (char c : s.toCharArray()) encoded.append(Integer.toHexString(c + 65536).substring(1));
            return encoded.toString();
        }
        return s;
    }

    private static String decode(String s) {
        if (!s.startsWith("~ct07~")) return s;
        StringBuilder out = new StringBuilder();
        try {
            for (int i = 6; i < s.length(); i += 4)
                out.append((char)Integer.parseInt(s.substring(i, i+4), 16));
        } catch (RuntimeException oldName) { return s; }
        return out.toString();
    }

    private static Path directory() {
        return Paths.get(Mobile.getPlatform().dataPath, "rms", component(Mobile.getPlatform().loader.suitename));
    }

    private RecordStore(Path path, String name, boolean create) throws RecordStoreException {
        this.name = name;
        file = path;
        try {
            if (Files.isSymbolicLink(file) || Files.isSymbolicLink(file.getParent()) ||
                    Files.isSymbolicLink(file.getParent().getParent())) throw new IOException("RMS link");
            if (Files.notExists(file)) {
                if (!create) throw new RecordStoreNotFoundException(name);
                Files.createDirectories(file.getParent());
                save();
            } else {
                if (!Files.isRegularFile(file) || Files.size(file) > MAX_BYTES)
                    throw new IOException("Invalid size");
                try (DataInputStream in = new DataInputStream(new BufferedInputStream(Files.newInputStream(file)))) {
                    int header = in.readInt();
                    boolean wide = header == EXTENDED;
                    version = wide ? in.readInt() : header >>> 16;
                    int count = in.readUnsignedShort();
                    if (count > MAX_SLOTS || (!wide && (header & 65535) != count + 1))
                        throw new IOException("Invalid RMS header");
                    int remaining = (int)Files.size(file) - (wide ? 10 : 6);
                    for (int i = 0; i < count; i++) {
                        int n = wide ? in.readInt() : in.readUnsignedShort();
                        remaining -= wide ? 4 : 2;
                        if (n < -1 || n > remaining) throw new IOException("Invalid record length");
                        if (wide ? n == -1 : n == 0) slots.add(null);
                        else {
                            byte[] data = new byte[n];
                            in.readFully(data);
                            remaining -= n;
                            slots.add(data);
                        }
                    }
                    if (in.read() != -1) throw new IOException("Trailing RMS data");
                }
            }
            modified = file.toFile().lastModified();
        } catch (IOException e) { throw new RecordStoreException(name + ": " + e); }
    }

    private void save() throws RecordStoreException {
        // Keep ordinary saves compatible with FreeJ2ME. Its 16-bit layout
        // cannot distinguish an empty record from a deletion or hold large data.
        boolean wide = version > 65535;
        for (byte[] b : slots) if (b != null && (b.length == 0 || b.length > 65535)) wide = true;
        if (slots.size() > MAX_SLOTS || getSize() + slots.size()*(wide ? 4 : 2) + 10 > MAX_BYTES)
            throw new RecordStoreFullException(name);
        Path temp = null;
        try {
            temp = Files.createTempFile(file.getParent().getParent(), ".save-", ".tmp");
            try (FileOutputStream stream = new FileOutputStream(temp.toFile());
                 DataOutputStream out = new DataOutputStream(new BufferedOutputStream(stream))) {
                if (wide) {
                    out.writeInt(EXTENDED);
                    out.writeInt(version);
                } else {
                    out.writeShort(version);
                    out.writeShort(slots.size() + 1);
                }
                out.writeShort(slots.size());
                for (byte[] b : slots) {
                    if (wide) out.writeInt(b == null ? -1 : b.length);
                    else out.writeShort(b == null ? 0 : b.length);
                    if (b != null) out.write(b);
                }
                out.flush();
                stream.getFD().sync();
            }
            Files.move(temp, file, StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
            modified = file.toFile().lastModified();
        } catch (IOException e) {
            if (temp != null) try { Files.deleteIfExists(temp); } catch (IOException ignored) {}
            throw new RecordStoreException(name + ": " + e);
        }
    }

    public static synchronized RecordStore openRecordStore(String name, boolean create) throws RecordStoreException {
        Path path = directory().resolve(component(name));
        RecordStore store = stores.get(path);
        if (store == null) {
            store = new RecordStore(path, name, create);
            stores.put(path, store);
        }
        store.opens++;
        return store;
    }
    public static RecordStore openRecordStore(String name, boolean create, int auth, boolean writable)
            throws RecordStoreException { return openRecordStore(name, create); }
    public static RecordStore openRecordStore(String name, String vendor, String suite)
            throws RecordStoreException {
        if (!Mobile.getPlatform().loader.suitename.equals(suite)) throw new RecordStoreNotFoundException(name);
        return openRecordStore(name, false);
    }
    public synchronized void closeRecordStore() throws RecordStoreNotOpenException {
        synchronized (RecordStore.class) {
            if (opens == 0) throw new RecordStoreNotOpenException();
            if (--opens == 0) {
                stores.remove(file);
                listeners.clear();
            }
        }
    }
    public static synchronized void deleteRecordStore(String name) throws RecordStoreException {
        Path path = directory().resolve(component(name));
        if (stores.containsKey(path)) throw new RecordStoreException("Store still open");
        try { Files.delete(path); }
        catch (NoSuchFileException absent) { throw new RecordStoreNotFoundException(name); }
        catch (IOException e) { throw new RecordStoreException(e.toString()); }
    }
    public static String[] listRecordStores() {
        String[] files = directory().toFile().list((dir, name) -> new File(dir, name).isFile());
        if (files == null || files.length == 0) return null;
        for (int i=0; i<files.length; i++) files[i] = decode(files[i]);
        return files;
    }

    private static byte[] copy(byte[] data, int off, int len) {
        if (len == 0) return new byte[0];
        if (off < 0 || len < 0 || off > data.length - len) throw new ArrayIndexOutOfBoundsException();
        return Arrays.copyOfRange(data, off, off + len);
    }
    private byte[] record(int id) throws InvalidRecordIDException {
        if (id <= 0 || id > slots.size() || slots.get(id-1) == null) throw new InvalidRecordIDException();
        return slots.get(id-1);
    }
    private void update(int id, byte[] value, boolean add) throws RecordStoreException {
        if (opens == 0) throw new RecordStoreNotOpenException();
        byte[] old = add ? null : record(id);
        if (add) slots.add(value);
        else slots.set(id-1, value);
        version++;
        try { save(); }
        catch (RecordStoreException e) {
            version--;
            if (add) slots.remove(id-1);
            else slots.set(id-1, old);
            throw e;
        }
        for (RecordListener l : listeners.toArray(new RecordListener[0])) {
            if (add) l.recordAdded(this, id);
            else if (value == null) l.recordDeleted(this, id);
            else l.recordChanged(this, id);
        }
    }
    public synchronized int addRecord(byte[] data, int off, int len) throws RecordStoreException {
        int id = slots.size()+1;
        update(id, copy(data,off,len), true);
        return id;
    }
    public synchronized void setRecord(int id, byte[] data, int off, int len) throws RecordStoreException {
        update(id, copy(data,off,len), false);
    }
    public synchronized void deleteRecord(int id) throws RecordStoreException { update(id, null, false); }
    public synchronized byte[] getRecord(int id) throws InvalidRecordIDException {
        byte[] b = record(id);
        return b.length == 0 ? null : b.clone();
    }
    public synchronized int getRecord(int id, byte[] dest, int offset) throws InvalidRecordIDException {
        byte[] b = record(id);
        System.arraycopy(b, 0, dest, offset, b.length);
        return b.length;
    }
    public synchronized int getRecordSize(int id) throws InvalidRecordIDException { return record(id).length; }
    public synchronized int getNextRecordID() { return slots.size()+1; }
    public synchronized int getNumRecords() { return slots.size()-Collections.frequency(slots, null); }
    public synchronized int getSize() {
        int total = 0;
        for (byte[] b : slots) if (b != null) total += b.length;
        return total;
    }
    public synchronized int getSizeAvailable() {
        return (int)Math.max(0, Math.min(file.toFile().getUsableSpace(), MAX_BYTES-getSize()-10-4*slots.size()));
    }
    public synchronized long getLastModified() { return modified; }
    public synchronized int getVersion() { return version; }
    public String getName() { return name; }
    public void setMode(int auth, boolean writable) {}
    public synchronized void addRecordListener(RecordListener l) { if (!listeners.contains(l)) listeners.add(l); }
    public synchronized void removeRecordListener(RecordListener l) { listeners.remove(l); }

    public synchronized RecordEnumeration enumerateRecords(RecordFilter filter, RecordComparator order, boolean live) {
        return new RecordEnumeration() {
            final ArrayList<Integer> ids = new ArrayList<>();
            int pos, revision;
            boolean keep = live;
            { rebuild(); }
            public void rebuild() {
                synchronized (RecordStore.this) {
                    ids.clear();
                    for (int i=0; i<slots.size(); i++) {
                        byte[] b = slots.get(i);
                        if (b != null && (filter == null || filter.matches(b.clone()))) ids.add(i+1);
                    }
                    if (order != null) ids.sort((a,b) -> order.compare(slots.get(a-1), slots.get(b-1)));
                    pos = 0;
                    revision = version;
                }
            }
            private void refresh() {
                synchronized (RecordStore.this) {
                    if (keep && version != revision) {
                        int old = pos;
                        rebuild();
                        pos = Math.min(old, ids.size());
                    }
                }
            }
            public void destroy() { ids.clear(); pos = 0; keep = false; }
            public void reset() { pos = 0; }
            public void keepUpdated(boolean update) { keep = update; refresh(); }
            public boolean isKeptUpdated() { return keep; }
            public boolean hasNextElement() { refresh(); return pos < ids.size(); }
            public boolean hasPreviousElement() { refresh(); return pos > 0; }
            public int numRecords() { refresh(); return ids.size(); }
            public int nextRecordId() throws InvalidRecordIDException {
                if (!hasNextElement()) throw new InvalidRecordIDException();
                return ids.get(pos++);
            }
            public int previousRecordId() throws InvalidRecordIDException {
                if (!hasPreviousElement()) throw new InvalidRecordIDException();
                return ids.get(--pos);
            }
            public byte[] nextRecord() throws InvalidRecordIDException { return getRecord(nextRecordId()); }
            public byte[] previousRecord() throws InvalidRecordIDException { return getRecord(previousRecordId()); }
        };
    }
}

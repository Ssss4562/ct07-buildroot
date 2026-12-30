import java.util.Arrays;
import javax.microedition.midlet.MIDlet;
import javax.microedition.rms.*;

// Run twice in an isolated directory. The second launch checks the first exit.
public class CheckSave extends MIDlet {
    private int state;
    private static void require(boolean ok) {
        if (!ok) throw new AssertionError("RMS test failed");
    }

    protected void startApp() {
        try {
            RecordStore game = RecordStore.openRecordStore("game", true);
            if (game.getNumRecords() == 0) {
                int id = game.addRecord(null, 0, 0);
                require(id == 1 && game.getNumRecords() == 1);
                game.closeRecordStore();
                game = RecordStore.openRecordStore("game", false);
                require(game.getNumRecords() == 1 && game.getRecordSize(id) == 0);
                require(game.getRecord(id) == null);
                game.setRecord(id, new byte[]{9, 3, 5}, 1, 2);
                RecordStore same = RecordStore.openRecordStore("game", false);
                int gone = same.addRecord(null, 0, 0);
                same.deleteRecord(gone);
                same.closeRecordStore();
                require(game.addRecord(new byte[]{1}, 0, 1) == 3);
            } else {
                require(Arrays.equals(game.getRecord(1), new byte[]{3,5}));
                require(Arrays.equals(game.getRecord(3), new byte[]{2}));
                System.out.println("RMS RESTORED");
            }
            require(game.getNumRecords() == 2);
            RecordEnumeration e = game.enumerateRecords(null, null, false);
            require(e.nextRecordId() == 1 && e.nextRecordId() == 3 && !e.hasNextElement());
            require(e.previousRecordId() == 3);
            game.closeRecordStore();
            System.out.println("RMS READY");
        } catch (RecordStoreException failure) { throw new RuntimeException(failure); }
    }

    protected void pauseApp() { state = 2; }
    protected void destroyApp(boolean unconditional) {
        require(unconditional && state == 2);
        try {
            RecordStore game = RecordStore.openRecordStore("game", false);
            game.setRecord(3, new byte[]{(byte)state}, 0, 1);
            game.closeRecordStore();
            System.out.println("RMS EXIT SAVED");
        } catch (RecordStoreException failure) { throw new RuntimeException(failure); }
    }
}

import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.game.GameCanvas;
import org.recompile.mobile.Mobile;
import org.recompile.mobile.MobilePlatform;

public class CheckKeys extends GameCanvas {
    int presses, releases, repeats, last;
    CheckKeys() { super(false); }
    public void keyPressed(int key) { presses++; last = key; }
    public void keyReleased(int key) { releases++; last = key; }
    public void keyRepeated(int key) { repeats++; last = key; }

    public static void main(String[] args) {
        try {
            MobilePlatform p = new MobilePlatform(240,320);
            Mobile.setPlatform(p);
            CT07 bridge = new CT07();
            bridge.input(p, 'o' | 128);
            bridge.input(p, '7');
            Display display = new Display();
            bridge.input(p, '7' | 128);
            CheckKeys screen = new CheckKeys();
            display.setCurrent(screen);
            bridge.input(p, 'o' | 128);
            assert screen.releases == 0;
            String codes = "UDLRolrg0123456789*#";
            for (int i = 0; i < codes.length(); i++) {
                int k = codes.charAt(i);
                int expected = i < 7 ? -1-i : k == 'g' ? -10 : k;
                bridge.input(p, k);
                assert screen.last == expected && screen.presses == i+1;
                bridge.input(p, k);
                assert screen.last == expected && screen.repeats == i+1;
                bridge.input(p, k | 128);
                assert screen.last == expected && screen.releases == i+1;
            }
            screen.getKeyStates();
            bridge.input(p, 'o');
            assert screen.getKeyStates() == FIRE_PRESSED;
            assert screen.getKeyStates() == FIRE_PRESSED;
            bridge.input(p, '5');
            bridge.input(p, 'o' | 128);
            bridge.input(p, 'U');
            assert screen.getKeyStates() == (FIRE_PRESSED | UP_PRESSED);
            bridge.input(p, '5' | 128);
            assert screen.getKeyStates() == UP_PRESSED;
            bridge.input(p, 'U' | 128);
            assert screen.getKeyStates() == 0;
            bridge.input(p, 'L');
            bridge.input(p, 'L' | 128);
            assert screen.getKeyStates() == LEFT_PRESSED;
            assert screen.getKeyStates() == 0;
            System.out.println("Java ME startup, keypad, repeat, hold, chords and quick taps OK");
            System.exit(0);
        } catch (Throwable ex) {
            ex.printStackTrace();
            System.exit(1);
        }
    }
}

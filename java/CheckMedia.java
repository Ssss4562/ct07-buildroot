import java.awt.image.BufferedImage;
import java.io.*;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;
import javax.microedition.media.*;
import javax.microedition.media.control.VolumeControl;
import org.recompile.mobile.*;

public class CheckMedia {
    private static void sprites() {
        Mobile.setPlatform(new MobilePlatform(240,320));
        Image sprite = Image.createImage(8, 8);
        Graphics g = sprite.getGraphics();
        int[] pixels = {1,2,3,4,5,6};
        g.drawRGB(pixels, 3, -3, 1, 2, 3, 2, false);
        assert pixels[0] == 1;
        BufferedImage region = sprite.platformImage.getCanvas().getSubimage(1,2,3,2);
        assert region.getRGB(0,0) == 0xff000004;
        for (int t = 0; t < 8; t++) {
            BufferedImage expected = PlatformImage.transformImage(region,t);
            Image result = Image.createImage(12, 12);
            Graphics draw = result.getGraphics();
            draw.translate(1, 2);
            draw.drawRegion(sprite,1,2,3,2,t,8,7,Graphics.RIGHT | Graphics.BOTTOM);
            int w = expected.getWidth(), h = expected.getHeight();
            for(int y=0;y<h;y++) for(int x=0;x<w;x++)
                assert expected.getRGB(x,y) == result.platformImage.getCanvas().getRGB(9-w+x,9-h+y) : t;
        }
    }

    private static int packet(DataInputStream in, int volume, boolean payload) throws Exception {
        int id = in.readUnsignedByte();
        assert id > 0 && id < 32;
        int gain = in.readUnsignedByte();
        assert gain == volume;
        int n = (in.readUnsignedByte()<<16) + in.readUnsignedShort();
        assert (n > 0) == payload;
        if (payload) {
            byte[] wave = new byte[n];
            in.readFully(wave);
            assert wave[0] == 'R' && wave[1] == 'I' && wave[2] == 'F' && wave[3] == 'F';
        }
        return id;
    }

    private static void sound() throws Exception {
        PipedInputStream pipe = new PipedInputStream();
        Manager.connect(new PipedOutputStream(pipe));
        DataInputStream in = new DataInputStream(pipe);
        Player p = Manager.frequency(440, 80);
        VolumeControl volume = (VolumeControl)p.getControl("VolumeControl");
        volume.setLevel(60);
        p.setLoopCount(2);
        p.start();
        int first = packet(in,60,true);
        Manager.completed(first);
        int second = packet(in,60,true);
        assert second != first;
        Manager.completed(first);
        assert p.getState() == Player.STARTED;
        volume.setLevel(50);
        assert packet(in,50,false) == second;
        Manager.completed(second);
        assert p.getState() == Player.PREFETCHED;
        p.start();
        int third = packet(in,50,true);
        p.stop();
        assert packet(in,0,false) == third;
        p.close();
        assert p.getState() == Player.CLOSED;
    }

    public static void main(String[] args) throws Exception {
        sprites();
        sound();
        System.out.println("8 sprite transforms, drawRGB, loop, volume, stop and stale events OK");
    }
}

import javax.microedition.lcdui.*;
import javax.microedition.midlet.MIDlet;
public class Keys extends MIDlet {
 public void startApp(){
  Canvas c=new Canvas(){
   int key;
   protected void paint(Graphics g){
    g.setColor(0x062352);g.fillRect(0,0,240,320);
    g.setColor(0x7ad6fe);g.fillRoundRect(76,76,88,88,16,16);
    g.setColor(0x082b6c);g.drawString(""+key,120,110,Graphics.HCENTER|Graphics.TOP);
    g.setColor(0xffffff);g.drawString("CT07  /  Java ME",120,190,Graphics.HCENTER|Graphics.TOP);
    g.drawString("Press a key",120,220,Graphics.HCENTER|Graphics.TOP);
   }
   public void keyPressed(int k){key=k;repaint();}
  };
  c.setFullScreenMode(true);Display.getDisplay(this).setCurrent(c);
 }
 public void pauseApp(){}
 public void destroyApp(boolean b){}
}

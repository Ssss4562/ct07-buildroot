import java.io.*;
import org.recompile.mobile.*;
public class CT07 {
 public static void main(String[] args) throws Exception {
  PrintStream screen=System.out;
  System.setOut(System.err);
  final MobilePlatform m=new MobilePlatform(240,320);
  Mobile.setPlatform(m);
  Mobile.sound=false;
  final int[] pixels=new int[240*320];
  final byte[] rgb=new byte[240*320*3];
  m.setPainter(new Runnable(){public synchronized void run(){
   m.getLCD().getRGB(0,0,240,320,pixels,0,240);
   for(int i=0;i<pixels.length;i++){int p=pixels[i];rgb[i*3]=(byte)(p>>16);rgb[i*3+1]=(byte)(p>>8);rgb[i*3+2]=(byte)p;}
   screen.write(rgb,0,rgb.length);screen.flush();
   if(screen.checkError())System.exit(0);
  }});
  if(!m.loadJar(new File(args[0]).toURI().toASCIIString()))System.exit(1);
  new Thread(new Runnable(){public void run(){m.runJar();}}).start();
  for(int b;(b=System.in.read())!=-1;){
   int k=b&127; int idx="UDLRolr".indexOf(k);
   if(idx>=0)k=-1-idx;else if(k=='g')k=-10;
   if(b>=128)m.keyReleased(k);else m.keyPressed(k);
  }
  System.exit(0);
 }
}

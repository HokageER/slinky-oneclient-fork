package local.slinky.input;
import java.lang.reflect.*;
/** Compatibility adapter for the installed Pylon MouseSdl input queue. */
public final class PylonMouseBridge {
 private static Object mouse;
 private static Method enqueue;
 private static boolean[] backend,polled;
 public static boolean install()throws Exception {
  Class<?> type;
  try{type=Class.forName("pl.tomgirl.pylon.window.MouseSdl");}catch(ClassNotFoundException absent){return false;}
  Object instance=type.getMethod("instance").invoke(null);
  Method put=type.getDeclaredMethod("putMouseEvent",byte.class,boolean.class,long.class);put.setAccessible(true);
  Field state=type.getDeclaredField("buttonStates");state.setAccessible(true);
  Field poll=Class.forName("org.lwjgl.input.Mouse").getDeclaredField("pollState");poll.setAccessible(true);
  Object snapshot=poll.get(null);Field buttons=snapshot.getClass().getField("buttons");
  boolean[] b=(boolean[])state.get(instance),p=(boolean[])buttons.get(snapshot);
  if(b.length<2||p.length<2)throw new IllegalStateException("Pylon mouse button state is incomplete");
  mouse=instance;enqueue=put;backend=b;polled=p;return true;
 }
 public static void post(int button,boolean down)throws Exception {
  if(mouse==null||button<0||button>=backend.length||button>=polled.length)throw new IllegalStateException("Pylon mouse adapter is not ready");
  enqueue.invoke(mouse,(byte)button,down,System.nanoTime());
  backend[button]=down;polled[button]=down;
 }
 public static void release(){mouse=null;enqueue=null;backend=null;polled=null;}
}

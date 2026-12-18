// Raven B4's ClickGUI, ported from OpenB4 (https://github.com/zyq2012zyq/OpenB4-UI-ScriptFix, commit 6f27edc):
// gui/{ClickGui,Watermark,CategoryComponent}.java and util/{RenderUtils,Animation}.java.
// This class only draws. src/logic/visual/raven_click_gui.cpp lays the panels out, handles the input and sends a
// display list every frame.
package local.slinky.targethud;

import java.lang.reflect.*;
import java.util.*;
import org.lwjgl.input.Keyboard;
import org.lwjgl.opengl.GL11;

public final class RavenClickGui {
    private static final int DARK=1,HIDE_PLAYER=2,HIDE_WATERMARK=4;                              // same as in the .cpp
    private static final int ROUND=1,PANEL=2,RECT=3,TEXT=4,ICON=5,CLIP=6,UNCLIP=7;
    private static final int WATERMARK=0xff3992e5;
    private static final Class<?>[] DRAW_STRING={String.class,float.class,float.class,int.class,boolean.class};

    private static long openedAt;
    public static int watermarkTop;                              // read by raven_click_gui.cpp
    private static Object font;
    private static Method drawString,stringWidth;
    private static final Map<Integer,Object> icons=new HashMap<Integer,Object>();
    private static boolean iconsFailed,modelFailed;

    /** Starts the opening animations. Returns the names of the movement keys, each followed by a line break. */
    public static String open(Object mc,boolean releaseKeys)throws Exception{
        openedAt=System.currentTimeMillis();
        if(releaseKeys)MyauTargetHud.call(MyauTargetHud.type("net.minecraft.client.settings.KeyBinding"),"func_74506_a","unPressAllKeys",MyauTargetHud.NONE);
        Object settings=MyauTargetHud.field(mc,"field_71474_y","gameSettings");
        String[][] keys={{"field_74351_w","keyBindForward"},{"field_74370_x","keyBindLeft"},{"field_74368_y","keyBindBack"},
            {"field_74366_z","keyBindRight"},{"field_74314_A","keyBindJump"},{"field_74311_E","keyBindSneak"}};
        StringBuilder out=new StringBuilder();
        for(String[] key:keys){
            int code=((Number)MyauTargetHud.call(MyauTargetHud.field(settings,key[0],key[1]),"func_151463_i","getKeyCode",MyauTargetHud.NONE)).intValue();
            String name=code>0&&code<Keyboard.KEYBOARD_SIZE?Keyboard.getKeyName(code):null;      // below 0: a mouse button
            if(name!=null)out.append(name).append('\n');
        }
        return out.toString();
    }
    public static void close(boolean all){
        RavenTargetHud.releaseIfUnused(all);
        if(all){icons.clear();font=null;drawString=stringWidth=null;}
    }

    // ---- GL state ----
    private static final int NONE=0,SHAPES=1,FONT=2,MODEL=3;
    private static int mode;
    private static double unitX,unitY;                  // pixels per layout unit of the current matrix
    // Shapes go to GL directly, between a push and a pop of the attributes. Texture bindings stay out of the saved
    // state: GlStateManager caches them. Fonts and models go through GlStateManager, so its cache is set as well.
    private static void mode(int next)throws Exception{
        if(next==mode)return;
        if(mode==SHAPES)GL11.glPopAttrib();
        mode=next;
        if(next==SHAPES){
            GL11.glPushAttrib(GL11.GL_ALL_ATTRIB_BITS&~GL11.GL_TEXTURE_BIT);
            GL11.glDisable(GL11.GL_DEPTH_TEST);GL11.glDisable(GL11.GL_CULL_FACE);GL11.glDisable(GL11.GL_ALPHA_TEST);
            GL11.glDisable(GL11.GL_TEXTURE_2D);GL11.glEnable(GL11.GL_BLEND);GL11.glBlendFunc(770,771);
        }else if(next!=NONE){
            MyauHud.cap(0,true);MyauHud.cap(1,true);MyauHud.cap(2,next==MODEL);MyauHud.cap(3,true);MyauHud.cap(4,next==MODEL);
            MyauHud.blendFunc.invoke(null,770,771);GL11.glBlendFunc(770,771);
            MyauHud.resetColor.invoke(null);MyauHud.setColor.invoke(null,1f,1f,1f,1f);
        }
    }
    private static void clearDepth(){
        GL11.glPushAttrib(GL11.GL_DEPTH_BUFFER_BIT|GL11.GL_SCISSOR_BIT);
        GL11.glDisable(GL11.GL_SCISSOR_TEST);GL11.glDepthMask(true);GL11.glClearDepth(1);GL11.glClear(GL11.GL_DEPTH_BUFFER_BIT);
        GL11.glPopAttrib();
    }
    static void lighting(boolean on)throws Exception{
        MyauTargetHud.call(MyauTargetHud.type("net.minecraft.client.renderer.RenderHelper"),
            on?"func_74520_c":"func_74518_a",on?"enableGUIStandardItemLighting":"disableStandardItemLighting",MyauTargetHud.NONE);
    }

    // The matrices items are drawn with go through GlStateManager. OneClient's Argentum collects GUI items, follows the
    // scale there to choose their resolution, and draws them at the next push, pop or end of item lighting.
    private static final Class<?>[] FLOATS={float.class,float.class,float.class},
        DOUBLES={double.class,double.class,double.class,double.class,double.class,double.class};
    private static void gl(String srg,String mcp,Class<?>[] types,Object... values)throws Exception{
        MyauTargetHud.call(MyauTargetHud.type("net.minecraft.client.renderer.GlStateManager"),srg,mcp,types,values);
    }
    static void matrixMode(int mode)throws Exception{gl("func_179128_n","matrixMode",MyauTargetHud.INT,mode);}
    static void push()throws Exception{gl("func_179094_E","pushMatrix",MyauTargetHud.NONE);}
    static void pop()throws Exception{gl("func_179121_F","popMatrix",MyauTargetHud.NONE);}
    static void identity()throws Exception{gl("func_179096_D","loadIdentity",MyauTargetHud.NONE);}
    static void scale(float x,float y,float z)throws Exception{gl("func_179152_a","scale",FLOATS,x,y,z);}
    static void ortho(double w,double h)throws Exception{gl("func_179130_a","ortho",DOUBLES,0.0,w,h,0.0,1000.0,3000.0);}

    /** Draws one frame. Returns null, or the error text when it failed. */
    public static String render(Object mc,int[] ops,String strings,int flags,float unit,int blur,int mouseX,int mouseY){
        try{
            MyauHud.resolve();
            Object current=MyauTargetHud.field(mc,"field_71466_p","fontRendererObj");
            if(current!=font){
                drawString=MyauTargetHud.method(current.getClass(),"func_175065_a","drawString",DRAW_STRING);
                stringWidth=MyauTargetHud.method(current.getClass(),"func_78256_a","getStringWidth",String.class);
                font=current;
            }
            Object res=MyauHud.resolution.newInstance(mc);
            double w=((Number)MyauTargetHud.call(res,"func_78327_c","getScaledWidth_double",MyauTargetHud.NONE)).doubleValue();
            double h=((Number)MyauTargetHud.call(res,"func_78324_d","getScaledHeight_double",MyauTargetHud.NONE)).doubleValue();
            java.nio.IntBuffer box=java.nio.ByteBuffer.allocateDirect(64).order(java.nio.ByteOrder.nativeOrder()).asIntBuffer();
            GL11.glGetInteger(GL11.GL_VIEWPORT,box);
            int[] view={box.get(0),box.get(1),box.get(2),box.get(3)};
            if(view[2]<=0||view[3]<=0)return null;
            GL11.glGetInteger(GL11.GL_SCISSOR_BOX,box);

            boolean[] before=new boolean[MyauHud.CAPS.length];
            for(int i=0;i<before.length;i++)before[i]=GL11.glIsEnabled(MyauHud.CAPS[i]);
            boolean lit=GL11.glIsEnabled(GL11.GL_LIGHTING),scissor=GL11.glIsEnabled(GL11.GL_SCISSOR_TEST);
            int matrix=GL11.glGetInteger(GL11.GL_MATRIX_MODE);
            matrixMode(GL11.GL_PROJECTION);push();identity();ortho(w,h);
            matrixMode(GL11.GL_MODELVIEW);push();identity();GL11.glTranslatef(0,0,-2000);
            int depth=GL11.glGetInteger(GL11.GL_MODELVIEW_STACK_DEPTH);
            mode=NONE;
            String problem=null;
            try{
                if(lit)GL11.glDisable(GL11.GL_LIGHTING);
                GL11.glDisable(GL11.GL_SCISSOR_TEST);
                clearDepth();
                long now=System.currentTimeMillis();
                float opened=ease((now-openedAt)/500f);
                int alpha=(int)(.75f*opened*255);
                mode(SHAPES);
                if((flags&DARK)!=0)rect(0,0,(float)w,(float)h,0x101010|alpha<<24);
                RavenTargetHud.blurScreen(3.4f*blur/100f*(alpha/191f),w,h);
                if((flags&HIDE_WATERMARK)==0){mode(FONT);title((float)w/2,(float)h/4,now);}

                push();scale((float)(unit*w/view[2]),(float)(unit*h/view[3]),1);
                unitX=unitY=unit;
                problem=panels(mc,ops,strings.split("\n",-1),view,unit);
                pop();

                if((flags&HIDE_PLAYER)==0&&!modelFailed){
                    String error=model(mc,(int)w,(int)h,(float)(mouseX*w/view[2]),(float)(mouseY*h/view[3]),opened);
                    if(error!=null)problem=error;
                }
                mode(NONE);mode(FONT);
                watermark(mc,4,(int)h+18-Math.round(30*opened),now);
                watermarkTop=(int)((h-32-2)*view[3]/h);                  // its top when fully in, in pixels: the priority button stays above it
            }finally{
                if(mode==SHAPES)GL11.glPopAttrib();
                mode=NONE;
                matrixMode(GL11.GL_MODELVIEW);
                unwind(depth);pop();
                matrixMode(GL11.GL_PROJECTION);pop();
                matrixMode(matrix);
                GL11.glScissor(box.get(0),box.get(1),box.get(2),box.get(3));
                if(scissor)GL11.glEnable(GL11.GL_SCISSOR_TEST);else GL11.glDisable(GL11.GL_SCISSOR_TEST);
                if(lit)GL11.glEnable(GL11.GL_LIGHTING);
                for(int i=0;i<before.length;i++)MyauHud.cap(i,before[i]);
                MyauHud.resetColor.invoke(null);MyauHud.setColor.invoke(null,1f,1f,1f,1f);
            }
            return problem;
        }catch(Throwable ex){return reason(ex);}
    }
    private static String reason(Throwable ex){
        Throwable cause=ex instanceof InvocationTargetException&&ex.getCause()!=null?ex.getCause():ex;
        return cause.toString();
    }
    // Pops what a failed model left on the matrix stack.
    static void unwind(int depth)throws Exception{
        for(int extra=GL11.glGetInteger(GL11.GL_MODELVIEW_STACK_DEPTH)-depth;extra>0;extra--)pop();
    }
    private static float ease(float t){t=1-clamp(t);return 1-t*t*t*t*t;}
    private static float clamp(float f){return f<0?0:f>1?1:f;}

    // ---- panels ----
    private static float f(int bits){return Float.intBitsToFloat(bits);}
    private static void rect(float x1,float y1,float x2,float y2,int argb){
        GL11.glColor4f((argb>>16&255)/255f,(argb>>8&255)/255f,(argb&255)/255f,(argb>>>24)/255f);
        GL11.glBegin(GL11.GL_QUADS);
        GL11.glVertex2f(x1,y1);GL11.glVertex2f(x1,y2);GL11.glVertex2f(x2,y2);GL11.glVertex2f(x2,y1);
        GL11.glEnd();
    }
    private static String panels(Object mc,int[] o,String[] strings,int[] view,float unit)throws Exception{
        String problem=null;
        int line=0;
        for(int i=0;i<o.length;){
            switch(o[i]){
                case ROUND:
                    mode(SHAPES);
                    RavenTargetHud.rounded(f(o[i+1]),f(o[i+2]),f(o[i+3]),f(o[i+4]),f(o[i+5]),o[i+6],o[i+6]);
                    i+=7;break;
                case PANEL:
                    mode(SHAPES);
                    RavenTargetHud.border(f(o[i+1]),f(o[i+2]),f(o[i+3]),f(o[i+4]),f(o[i+5]),o[i+6],o[i+7],o[i+8]);
                    i+=9;break;
                case RECT:
                    mode(SHAPES);
                    rect(f(o[i+1]),f(o[i+2]),f(o[i+3]),f(o[i+4]),o[i+5]);
                    i+=6;break;
                case TEXT:
                    mode(FONT);
                    label(strings[line++],f(o[i+1]),f(o[i+2]),f(o[i+3]),o[i+4],o[i+5]!=0,f(o[i+6]),f(o[i+7]),f(o[i+8]));
                    i+=9;break;
                case ICON:
                    if(!iconsFailed){String error=icon(mc,o[i+1],f(o[i+2]),f(o[i+3]));if(error!=null)problem=error;}
                    i+=4;break;
                case CLIP:{
                    mode(NONE);
                    int x1=Math.round(f(o[i+1])*unit),y1=Math.round(f(o[i+2])*unit),x2=Math.round(f(o[i+3])*unit),y2=Math.round(f(o[i+4])*unit);
                    GL11.glEnable(GL11.GL_SCISSOR_TEST);
                    GL11.glScissor(view[0]+x1,view[1]+view[3]-y2,Math.max(0,x2-x1),Math.max(0,y2-y1));
                    i+=5;break;}
                case UNCLIP:
                    mode(NONE);GL11.glDisable(GL11.GL_SCISSOR_TEST);
                    i++;break;
                default:throw new IllegalStateException("display list op "+o[i]+" at "+i);
            }
        }
        return problem;
    }
    private static float width(String s)throws Exception{return ((Number)stringWidth.invoke(font,s)).floatValue();}
    private static void print(String s,float x,float y,int color,boolean shadow)throws Exception{drawString.invoke(font,s,x,y,color,shadow);}
    private static void label(String s,float x,float y,float size,int color,boolean shadow,float max,float centre,float slide)throws Exception{
        float width=width(s)*size;
        if(width>max&&width>0){
            float less=max/width;
            y+=4*size*(1-less);                         // stay on the same middle line
            size*=less;width=max;
        }
        x+=(centre-width/2-x)*slide;
        GL11.glPushMatrix();
        GL11.glTranslated(Math.round(x*unitX)/unitX,Math.round(y*unitY)/unitY,0);       // whole pixels keep the font sharp
        GL11.glScalef(size,size,1);
        print(s,0,0,color,shadow);
        GL11.glPopMatrix();
    }
    /** Draws an item stack, 16 units wide at scale 1. */
    static void item(Object mc,Object stack,float x,float y,float scale)throws Exception{
        push();GL11.glTranslatef(x,y,0);scale(scale,scale,scale);
        lighting(false);lighting(true);                 // off first, in case GlStateManager wrongly believes it is on
        MyauTargetHud.call(MyauTargetHud.call(mc,"func_175599_af","getRenderItem",MyauTargetHud.NONE),"func_175042_a","renderItemIntoGUI",
            new Class<?>[]{MyauTargetHud.type("net.minecraft.item.ItemStack"),int.class,int.class},stack,0,0);
        lighting(false);                                // draws a collected item, so before its matrix is gone
        pop();
    }
    // An item as the title's icon. A failure only costs the icons.
    private static String icon(Object mc,int id,float x,float y)throws Exception{
        int depth=GL11.glGetInteger(GL11.GL_MODELVIEW_STACK_DEPTH);
        String error=null;
        mode(NONE);mode(MODEL);
        try{
            Class<?> item=MyauTargetHud.type("net.minecraft.item.Item"),stack=MyauTargetHud.type("net.minecraft.item.ItemStack");
            Object icon=icons.get(id);
            if(icon==null)icons.put(id,icon=stack.getConstructor(item,int.class,int.class).newInstance(
                MyauTargetHud.call(item,"func_150899_d","getItemById",MyauTargetHud.INT,id),1,0));
            item(mc,icon,x,y,.5f);
        }catch(Exception ex){iconsFailed=true;error="icons: "+reason(ex);}
        finally{unwind(depth);}
        lighting(false);GL11.glDisable(GL11.GL_LIGHTING);
        mode(NONE);
        return error;
    }
    // The player, looking at the mouse. A failure only costs the model.
    private static String model(Object mc,int w,int h,float mouseX,float mouseY,float opened)throws Exception{
        Object player=MyauTargetHud.field(mc,"field_71439_g","thePlayer");
        if(player==null)return null;
        int depth=GL11.glGetInteger(GL11.GL_MODELVIEW_STACK_DEPTH);
        String error=null;
        mode(NONE);mode(MODEL);
        clearDepth();                                   // in front of the icons
        try{
            MyauTargetHud.call(MyauTargetHud.type("net.minecraft.client.gui.inventory.GuiInventory"),"func_147046_a","drawEntityOnScreen",
                new Class<?>[]{int.class,int.class,int.class,float.class,float.class,MyauTargetHud.type("net.minecraft.entity.EntityLivingBase")},
                w+15-Math.round(40*opened),h-10,40,w-25-mouseX,h-50-mouseY,player);
        }catch(Exception ex){modelFailed=true;error="player model: "+reason(ex);}
        finally{unwind(depth);}
        lighting(false);GL11.glDisable(GL11.GL_LIGHTING);
        mode(NONE);
        return error;
    }

    // ---- title ----
    private static void title(float cx,float cy,long now)throws Exception{
        float since=now-openedAt,scale=2.5f*(1+(float)Math.sin(now*.0017)*.012f),spacing=.8f,width=-spacing*scale;
        String title="slinky";
        for(char c:title.toCharArray())width+=(width(String.valueOf(c))+spacing)*scale;
        sparkles(cx,cy+3,width*.58f,20,clamp(since/950f),now);
        float x=cx-width/2,bob=(float)Math.sin(now*.0021)*1.2f;
        for(int i=0;i<title.length();i++){
            String c=title.substring(i,i+1);
            float cw=width(c),t=clamp((since-i*70f)/760f);
            if(t>0){
                float e=1+2.70158f*(t-1)*(t-1)*(t-1)+1.70158f*(t-1)*(t-1);                 // ease out, a little too far and back
                float angle=-1.3f+i*.48f,away=(1-e)*(36+i*3.5f);
                glow(c,x+cw*scale/2+(float)Math.cos(angle)*away,cy+bob+(float)Math.sin(angle)*away*.55f+(1-e)*14,
                    scale*(.72f+.28f*e),(1-e)*((i&1)==0?-86:86),RavenTargetHud.rainbow(2,-i*320L),(int)(255*t));
            }
            x+=(cw+spacing)*scale;
        }
        float t=clamp((since-420f)/850f);
        if(t<=0)return;
        float e=1-(1-t)*(1-t)*(1-t),size=1.05f*(.82f+.18f*e);
        float rock=(float)Math.sin(now%4200L/4200f*Math.PI*2)*7;
        glow("b4",cx+width*.28f+(float)Math.sin(now*.00115)*2.2f+6+width("b4")*size/2,cy+17+(1-e)*10+(float)Math.sin(now*.0021)*.9f,
            size,(1-e)*8+rock,RavenTargetHud.rainbow(2,-1700),(int)(235*t));
    }
    private static void sparkles(float cx,float cy,float rx,float ry,float intro,long now)throws Exception{
        String[] signs={".","+","x","*",".","+"};
        for(int i=0;i<signs.length;i++){
            boolean even=(i&1)==0;
            double angle=i*(Math.PI*2/signs.length)+(even?0:Math.PI/signs.length)+now*(even?4.2E-4:-3.1E-4);
            int alpha=(int)(120*intro*(.65f+.35f*(float)Math.sin(now*.0042+i*1.37)));
            if(alpha<=3)continue;
            float size=.85f;
            double turn=0;
            if(signs[i].equals("+")){size=.72f;turn=now*.045+i*37;}
            else if(signs[i].equals("x")){size=.72f;turn=now*.04+i*53;}
            else if(signs[i].equals("*")){size=.78f;turn=now*.03+i*29;}
            GL11.glPushMatrix();
            GL11.glTranslated(cx+Math.cos(angle)*rx*(even?1.02:.78),cy+Math.sin(angle)*ry*(even?1:.72),0);
            GL11.glRotatef((float)(turn%360),0,0,1);GL11.glScalef(size,size,1);
            print(signs[i],-width(signs[i])/2,-4.5f,RavenTargetHud.alpha(RavenTargetHud.rainbow(2,i*430L),alpha),true);
            GL11.glPopMatrix();
        }
    }
    private static void glow(String s,float x,float y,float scale,float turn,int color,int alpha)throws Exception{
        if(alpha<=3)return;
        alpha=Math.min(255,alpha);
        float left=-width(s)/2,top=-4.5f;
        GL11.glPushMatrix();
        GL11.glTranslatef(x,y,0);GL11.glRotatef(turn,0,0,1);GL11.glScalef(scale,scale,1);
        for(int i=2;i>=1;i--){
            int faint=(int)(alpha*(.1f+i*.035f));
            if(faint<4)continue;
            GL11.glPushMatrix();GL11.glScalef(1+i*.055f,1+i*.055f,1);
            print(s,left,top,RavenTargetHud.alpha(color,faint),false);
            GL11.glPopMatrix();
        }
        print(s,left,top,RavenTargetHud.alpha(color,alpha),true);
        GL11.glPopMatrix();
    }

    // ---- watermark ----
    private static void watermark(Object mc,int x,int y,long now)throws Exception{
        print("welcome, ",x,y-20,WATERMARK,true);
        Object session=MyauTargetHud.call(mc,"func_110432_I","getSession",MyauTargetHud.NONE);
        String user=(String)MyauTargetHud.call(session,"func_111285_a","getUsername",MyauTargetHud.NONE);
        float cx=x+45;
        for(int i=0;i<user.length();i++){
            String c=user.substring(i,i+1);
            print(c,cx,y-20,RavenTargetHud.rainbow(3,-90L*i),true);
            cx+=width(c);
        }
        print("slinky v1.0.0",x,y-10,WATERMARK,true);
        print("dev. ",x,y,WATERMARK,true);
        cx=x+width("dev. ");
        String name="HokageER";
        for(int i=0;i<name.length();i++){
            float shown=clamp((now-openedAt-i*110f)/400f);
            if(shown<=0)continue;
            char c=name.charAt(i);
            if(shown<.75f&&(now/45+i)%3!=0)c=(char)('a'+Math.abs((int)(now/35+i*13))%26);      // letters shuffle before they settle
            double wave=now%1800L/1800.0*(name.length()+4)-2;
            float shine=(float)Math.max(0,1-Math.abs(i-wave)/1.5)*.8f;
            int color=(int)(255*shown)<<24;
            for(int shift=0;shift<24;shift+=8){int part=WATERMARK>>shift&255;color|=Math.min(255,(int)(part+(255-part)*shine))<<shift;}
            print(String.valueOf(c),cx,y+(float)Math.sin(now/220.0+i*.7)*.6f*shown,color,true);
            cx+=width(name.substring(i,i+1));
        }
    }
}

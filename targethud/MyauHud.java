// SPDX-License-Identifier: GPL-3.0-only
// Module list layout, colour modes and toggle sound adapted from 60124808866/OpenMyau:
// module/modules/HUD.java, module/ModuleManager.java and util/SoundUtil.java.
package local.slinky.targethud;

import java.awt.Color;
import java.lang.reflect.*;
import java.util.*;
import org.lwjgl.opengl.GL11;

public final class MyauHud {
    private static final class Row {String name,suffix;int nameWidth,width;}
    private static final int BAR=1,SHADOW=2,SUFFIXES=4,LOWER=8,BLINK=16;
    // GL capabilities the list touches, each with its GlStateManager enable / disable method.
    static final int[] CAPS={GL11.GL_BLEND,GL11.GL_TEXTURE_2D,GL11.GL_CULL_FACE,GL11.GL_ALPHA_TEST,GL11.GL_DEPTH_TEST};
    private static final String[][] CAP_NAMES={
        {"func_179147_l","enableBlend","func_179084_k","disableBlend"},
        {"func_179098_w","enableTexture2D","func_179090_x","disableTexture2D"},
        {"func_179089_o","enableCull","func_179129_p","disableCull"},
        {"func_179141_d","enableAlpha","func_179118_c","disableAlpha"},
        {"func_179126_j","enableDepth","func_179097_i","disableDepth"}};
    private static Method[][] capMethods;
    static Method blendFunc,setColor,resetColor;
    static Constructor<?> resolution;
    static Class<?> chatScreen;

    private static int options,colorMode,custom1,custom2,custom3,posX,posY,offsetX,offsetY;
    private static float colorSpeed=1,saturation=50,brightness=100,scale=1,background=25;
    private static Row[] rows=new Row[0];
    private static long measured;

    public static void configure(int flags,int mode,int c1,int c2,int c3,int x,int y,int ox,int oy,
                                 float speed,float sat,float bright,float size,float alpha){
        options=flags;colorMode=mode;custom1=c1;custom2=c2;custom3=c3;posX=x;posY=y;offsetX=ox;offsetY=oy;
        colorSpeed=speed;saturation=sat;brightness=bright;scale=Math.max(.5f,Math.min(1.5f,size));background=alpha;
        measured=0;
    }
    /** Enabled modules as "name\nsuffix\n" pairs. */
    public static void modules(String list){
        String[] parts=list.split("\n",-1);
        Row[] next=new Row[parts.length/2];
        for(int i=0;i<next.length;i++){next[i]=new Row();next[i].name=parts[i*2];next[i].suffix=parts[i*2+1];}
        rows=next;measured=0;
    }

    private static float cycle(long time,long offset){
        long speed=(long)(3000.0/Math.pow(Math.min(Math.max(.5f,colorSpeed),1.5f),3.0));
        return 1f-(float)(Math.abs(time-offset*300L)%speed)/(float)speed;
    }
    private static int color(long time,long offset){
        Color color=Color.white;
        switch(colorMode){
            case 0:color=MyauColor.fromHSB(cycle(time,offset),1f,1f);break;
            case 1:color=MyauColor.fromHSB(cycle(time/3L,0L),1f,1f);break;
            case 2:{float c=cycle(time,offset);if(c%1f<.5f)c=1f-c%1f;color=MyauColor.fromHSB(c,1f,1f);break;}
            case 3:color=new Color(custom1);break;
            case 4:color=MyauColor.interpolate(wave(time,offset),new Color(custom1),new Color(custom2));break;
            case 5:{
                float w=wave(time,offset);
                color=w<=.5f?MyauColor.interpolate(w*2f,new Color(custom1),new Color(custom2))
                            :MyauColor.interpolate((w-.5f)*2f,new Color(custom2),new Color(custom3));
                break;}
            default:
        }
        float[] hsb=Color.RGBtoHSB(color.getRed(),color.getGreen(),color.getBlue(),null);
        return Color.HSBtoRGB(hsb[0],hsb[1]*(saturation/100f),hsb[2]*(brightness/100f));
    }
    private static float wave(long time,long offset){
        double c=cycle(time,offset);
        return (float)(2.0*Math.abs(c-Math.floor(c+.5)));
    }

    static void resolve()throws Exception{
        if(capMethods!=null)return;
        Class<?> state=MyauTargetHud.type("net.minecraft.client.renderer.GlStateManager");
        Method[][] found=new Method[CAPS.length][2];
        for(int i=0;i<CAPS.length;i++){
            found[i][0]=MyauTargetHud.method(state,CAP_NAMES[i][0],CAP_NAMES[i][1]);
            found[i][1]=MyauTargetHud.method(state,CAP_NAMES[i][2],CAP_NAMES[i][3]);
        }
        blendFunc=MyauTargetHud.method(state,"func_179112_b","blendFunc",int.class,int.class);
        setColor=MyauTargetHud.method(state,"func_179131_c","color",float.class,float.class,float.class,float.class);
        resetColor=MyauTargetHud.method(state,"func_179117_G","resetColor");
        resolution=MyauTargetHud.type("net.minecraft.client.gui.ScaledResolution").getConstructor(MyauTargetHud.type("net.minecraft.client.Minecraft"));
        chatScreen=MyauTargetHud.type("net.minecraft.client.gui.GuiChat");
        capMethods=found;
    }
    // GlStateManager skips a call when its cache already holds the value, and native code changes GL behind
    // it. Setting both keeps the cache and the driver equal.
    static void cap(int index,boolean on)throws Exception{
        capMethods[index][on?0:1].invoke(null);
        if(on)GL11.glEnable(CAPS[index]);else GL11.glDisable(CAPS[index]);
    }
    private static void rect(float x1,float y1,float x2,float y2,int argb){
        if(argb==0)return;
        GL11.glColor4f((argb>>16&255)/255f,(argb>>8&255)/255f,(argb&255)/255f,(argb>>>24)/255f);
        GL11.glBegin(GL11.GL_POLYGON);
        GL11.glVertex2f(x1,y1);GL11.glVertex2f(x1,y2);GL11.glVertex2f(x2,y2);GL11.glVertex2f(x2,y1);GL11.glEnd();
    }

    /** Draws one frame. Returns null, or the error text when it failed. */
    public static String render(Object mc,int blinked){
        try{
            if(MyauTargetHud.field(mc,"field_71439_g","thePlayer")==null||MyauTargetHud.field(mc,"field_71441_e","theWorld")==null)return null;
            Object settings=MyauTargetHud.field(mc,"field_71474_y","gameSettings");
            if((Boolean)MyauTargetHud.field(settings,"field_74319_N","hideGUI")||(Boolean)MyauTargetHud.field(settings,"field_74330_P","showDebugInfo"))return null;
            resolve();
            // Myau draws below open screens. This runs after them, so leave the list out instead of covering them.
            Object screen=MyauTargetHud.field(mc,"field_71462_r","currentScreen");
            if(screen!=null&&!chatScreen.isInstance(screen))return null;
            Object font=MyauTargetHud.field(mc,"field_71466_p","fontRendererObj");
            measure(font);
            Object res=resolution.newInstance(mc);
            double w=((Number)MyauTargetHud.call(res,"func_78327_c","getScaledWidth_double",MyauTargetHud.NONE)).doubleValue();
            double h=((Number)MyauTargetHud.call(res,"func_78324_d","getScaledHeight_double",MyauTargetHud.NONE)).doubleValue();
            int scaledW=((Number)MyauTargetHud.call(res,"func_78326_a","getScaledWidth",MyauTargetHud.NONE)).intValue();
            int scaledH=((Number)MyauTargetHud.call(res,"func_78328_b","getScaledHeight",MyauTargetHud.NONE)).intValue();
            boolean[] before=new boolean[CAPS.length];
            for(int i=0;i<CAPS.length;i++)before[i]=GL11.glIsEnabled(CAPS[i]);
            boolean lighting=GL11.glIsEnabled(GL11.GL_LIGHTING);
            int mode=GL11.glGetInteger(GL11.GL_MATRIX_MODE);
            GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glPushMatrix();GL11.glLoadIdentity();GL11.glOrtho(0,w,h,0,1000,3000);
            GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glPushMatrix();GL11.glLoadIdentity();GL11.glTranslatef(0,0,-2000);
            GL11.glScalef(scale,scale,1);
            try{
                if(lighting)GL11.glDisable(GL11.GL_LIGHTING);
                draw(font,scaledW,scaledH,blinked);
            }finally{
                GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glPopMatrix();
                GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glPopMatrix();
                GL11.glMatrixMode(mode);
                if(lighting)GL11.glEnable(GL11.GL_LIGHTING);
                for(int i=0;i<CAPS.length;i++)cap(i,before[i]);
                resetColor.invoke(null);setColor.invoke(null,1f,1f,1f,1f);
            }
            return null;
        }catch(Throwable ex){
            Throwable cause=ex instanceof InvocationTargetException&&ex.getCause()!=null?ex.getCause():ex;
            return cause.toString();
        }
    }
    // Widths and order, refreshed once per game tick like Myau's onTick.
    private static void measure(Object font)throws Exception{
        long now=System.currentTimeMillis();
        if(measured!=0&&now-measured<50)return;
        measured=now;
        Row[] list=rows;
        Method width=MyauTargetHud.method(font.getClass(),"func_78256_a","getStringWidth",String.class);
        for(Row row:list){
            row.nameWidth=((Number)width.invoke(font,shown(row.name))).intValue();
            row.width=row.nameWidth+(suffix(row)?3+((Number)width.invoke(font,shown(row.suffix))).intValue():0);
        }
        Arrays.sort(list,new Comparator<Row>(){public int compare(Row a,Row b){return b.width-a.width;}});
    }
    private static boolean suffix(Row row){return (options&SUFFIXES)!=0&&!row.suffix.isEmpty();}
    private static String shown(String text){return (options&LOWER)!=0?text.toLowerCase(Locale.ROOT):text;}

    private static void draw(Object font,int screenW,int screenH,int blinked)throws Exception{
        boolean bar=(options&BAR)!=0,shadow=(options&SHADOW)!=0,right=posX==1,bottom=posY==1;
        float height=8; // FONT_HEIGHT - 1
        float x=offsetX+(1f+(bar?(shadow?2f:1f):0f))*scale,y=offsetY+scale;
        if(right)x=screenW-x;
        if(bottom)y=screenH-y-height*scale;
        x/=scale;y/=scale;
        float step=(height+(shadow?1f:0f))*(bottom?-1f:1f);
        long now=System.currentTimeMillis();
        Row[] list=rows;
        int[] colors=new int[list.length];
        int back=new Color(0f,0f,0f,Math.max(0,Math.min(100,background))/100f).getRGB();

        for(int i=0;i<CAPS.length;i++)cap(i,i==0);      // blend only: no texture, cull, alpha test or depth
        blendFunc.invoke(null,770,771);GL11.glBlendFunc(770,771);
        float top=y;
        for(int i=0;i<list.length;i++,top+=step){
            float total=list[i].width-(shadow?0:1);
            float first=i==0?1f:0f;
            int color=colors[i]=color(now,i);
            if(background>0)rect(x-1f-(right?total:0f),top-(bottom?(shadow?1f:0f):first),
                                 x+1f+(right?0f:total),top+height+(bottom?first:(shadow?1f:0f)),back);
            if(!bar)continue;
            if(shadow){
                float y1=top-(bottom?1f:first),y2=top+height+(bottom?first:1f);
                rect(x+(right?1f:-3f),y1,x+(right?2f:-2f),y2,color);
                rect(x+(right?2f:-2f),y1,x+(right?3f:-1f),y2,(color&16579836)>>2|color&0xff000000);
            }else rect(x+(right?1f:-2f),top-(bottom?0f:first),x+(right?2f:-1f),top+height+(bottom?first:0f),color);
        }
        resetColor.invoke(null);

        cap(1,true);cap(3,true);                         // texture and alpha test for the font
        Method text=MyauTargetHud.method(font.getClass(),"func_175065_a","drawString",String.class,float.class,float.class,int.class,boolean.class);
        top=y;
        for(int i=0;i<list.length;i++,top+=step){
            float left=x-(right?list[i].width-(shadow?0:1):0f),line=top+(!shadow&&bottom?1f:0f);
            text.invoke(font,shown(list[i].name),left,line,colors[i],shadow);
            if(suffix(list[i]))text.invoke(font,shown(list[i].suffix),left+list[i].nameWidth+3f,line,0xffaaaaaa,shadow);
        }
        if((options&BLINK)!=0&&blinked>0){
            String count=String.valueOf(blinked);
            float width=((Number)MyauTargetHud.method(font.getClass(),"func_78256_a","getStringWidth",String.class).invoke(font,count)).floatValue();
            text.invoke(font,count,screenW/2f/scale-width/2f,screenH/5f*3f/scale,color(now,list.length)&0xffffff|0xbf000000,shadow);
        }
    }

    /** Myau's toggle sound: random.click through the sound handler. */
    public static String click(Object mc){
        try{
            Class<?> location=MyauTargetHud.type("net.minecraft.util.ResourceLocation");
            Object sounds=MyauTargetHud.call(mc,"func_147118_V","getSoundHandler",MyauTargetHud.NONE);
            if(sounds==null)return null;
            Object sound=MyauTargetHud.call(MyauTargetHud.type("net.minecraft.client.audio.PositionedSoundRecord"),"func_147673_a","create",
                new Class<?>[]{location},location.getConstructor(String.class).newInstance("random.click"));
            MyauTargetHud.call(sounds,"func_147682_a","playSound",new Class<?>[]{MyauTargetHud.type("net.minecraft.client.audio.ISound")},sound);
            return null;
        }catch(Throwable ex){return (ex.getCause()!=null?ex.getCause():ex).toString();}
    }
}

// SPDX-License-Identifier: GPL-3.0-only
// Layout, health interpolation and drawing adapted from 60124808866/OpenMyau:
// module/modules/TargetHUD.java, util/RenderUtil.java and util/ColorUtil.java.
package local.slinky.targethud;

import java.awt.Color;
import java.lang.reflect.*;
import java.text.*;
import java.util.*;
import org.lwjgl.opengl.GL11;

public final class MyauTargetHud {
    private static final DecimalFormat HEALTH=new DecimalFormat("0.0",new DecimalFormatSymbols(Locale.US));
    private static final DecimalFormat DIFFERENCE=new DecimalFormat("+0.0;-0.0",new DecimalFormatSymbols(Locale.US));
    private static final Map<String,Method> METHODS=new java.util.concurrent.ConcurrentHashMap<String,Method>();
    private static final Map<String,Field> FIELDS=new java.util.concurrent.ConcurrentHashMap<String,Field>();
    private static MyauTargetHud listener;
    private static volatile Object pendingAttack;
    private static volatile String failure;
    private static volatile int flags;
    private static int anchorX=1,anchorY=1;
    private static float offsetX,offsetY=40,scale=1,background=25;
    private Object lastTarget,target,headTexture,lastWorld;
    private long lastAttack,animationTime;
    private float oldHealth,newHealth,maxHealth;
    private boolean warned;
    static Class<?> type(String name)throws Exception{
        try{return Class.forName(name);}catch(ClassNotFoundException ex){return Class.forName(MyauMappings.className(name));}
    }
    static Method method(Class<?> cls,String srg,String mcp,Class<?>... args)throws Exception {
        String key=cls.getName()+srg+Arrays.toString(args);
        Method m=METHODS.get(key);
        if(m==null){try{m=cls.getMethod(srg,args);}catch(NoSuchMethodException ex){try{m=cls.getMethod(mcp,args);}catch(NoSuchMethodException second){try{m=cls.getMethod(srg.replace("func_","m_"),args);}catch(NoSuchMethodException third){m=cls.getMethod(MyauMappings.memberName(srg),args);}}}METHODS.put(key,m);}
        return m;
    }
    static Object call(Object object,String srg,String mcp,Class<?>[] args,Object... values)throws Exception {
        Class<?> cls=object instanceof Class?(Class<?>)object:object.getClass();
        return method(cls,srg,mcp,args).invoke(object instanceof Class?null:object,values);
    }
    static Object field(Object object,String srg,String mcp)throws Exception {
        String key=object.getClass().getName()+srg;Field f=FIELDS.get(key);
        if(f==null){try{f=object.getClass().getField(srg);}catch(NoSuchFieldException ex){try{f=object.getClass().getField(mcp);}catch(NoSuchFieldException second){try{f=object.getClass().getField(srg.replace("field_","f_"));}catch(NoSuchFieldException third){f=object.getClass().getField(MyauMappings.memberName(srg));}}}FIELDS.put(key,f);}
        return f.get(object);
    }
    static final Class<?>[] NONE=new Class<?>[0],FLOAT={float.class},INT={int.class},STRING={String.class};
    static float number(Object object,String srg,String mcp)throws Exception{return ((Number)call(object,srg,mcp,NONE)).floatValue();}
    private static void gl(String srg,String mcp)throws Exception{call(type("net.minecraft.client.renderer.GlStateManager"),srg,mcp,NONE);}
    private static void color(int argb)throws Exception {
        call(type("net.minecraft.client.renderer.GlStateManager"),"func_179131_c","color",new Class<?>[]{float.class,float.class,float.class,float.class},
            (argb>>16&255)/255f,(argb>>8&255)/255f,(argb&255)/255f,(argb>>>24)/255f);
    }
    private static void blend()throws Exception {
        call(type("net.minecraft.client.renderer.GlStateManager"),"func_179112_b","blendFunc",new Class<?>[]{int.class,int.class},770,771);
    }
    private static void renderState(boolean on)throws Exception {
        if(on){gl("func_179147_l","enableBlend");blend();gl("func_179090_x","disableTexture2D");gl("func_179129_p","disableCull");gl("func_179118_c","disableAlpha");gl("func_179097_i","disableDepth");}
        else{gl("func_179126_j","enableDepth");gl("func_179141_d","enableAlpha");gl("func_179089_o","enableCull");gl("func_179098_w","enableTexture2D");gl("func_179084_k","disableBlend");}
    }
    private static void rect(float x1,float y1,float x2,float y2,int argb)throws Exception {
        if(argb==0)return;color(argb);GL11.glBegin(GL11.GL_POLYGON);
        GL11.glVertex2f(x1,y1);GL11.glVertex2f(x1,y2);GL11.glVertex2f(x2,y2);GL11.glVertex2f(x2,y1);GL11.glEnd();
        gl("func_179117_G","resetColor");
    }
    private static void outline(float width,int argb)throws Exception {
        if(argb==0)return;color(argb);GL11.glLineWidth(1.5f);GL11.glEnable(GL11.GL_LINE_SMOOTH);
        GL11.glHint(GL11.GL_LINE_SMOOTH_HINT,GL11.GL_NICEST);GL11.glBegin(GL11.GL_LINES);
        GL11.glVertex2f(0,0);GL11.glVertex2f(0,27);GL11.glVertex2f(width,27);GL11.glVertex2f(width,0);
        GL11.glVertex2f(0,0);GL11.glVertex2f(width,0);GL11.glVertex2f(0,27);GL11.glVertex2f(width,27);GL11.glEnd();
        GL11.glDisable(GL11.GL_LINE_SMOOTH);GL11.glLineWidth(2);
    }
    static int width(Object font,String text)throws Exception{return ((Number)call(font,"func_78256_a","getStringWidth",STRING,text)).intValue();}
    static void text(Object font,String text,float x,float y,int color,boolean shadow)throws Exception {
        call(font,"func_175065_a","drawString",new Class<?>[]{String.class,float.class,float.class,int.class,boolean.class},text,x,y,color,shadow);
    }
    public static synchronized void install(){if(listener==null){listener=new MyauTargetHud();failure=null;}}
    public static String failure(){return failure;}
    public static synchronized void uninstall(){flags=0;pendingAttack=null;if(listener!=null){listener.clear();listener=null;}METHODS.clear();FIELDS.clear();}
    public static void configure(int options,int xAnchor,int yAnchor,float x,float y,float size,float alpha){
        anchorX=xAnchor;anchorY=yAnchor;offsetX=x;offsetY=y;scale=Math.max(.5f,Math.min(1.5f,size));background=Math.max(0,Math.min(100,alpha));flags=options;
        if((options&1)==0){pendingAttack=null;if(listener!=null)listener.clear();}
    }
    private void clear(){lastTarget=null;target=null;headTexture=null;lastWorld=null;lastAttack=0;}
    public static void attackPacket(Object packet){
        if((flags&1)==0)return;
        if(isAttack(packet))pendingAttack=packet;
    }
    static boolean isAttack(Object packet){
        try{return "ATTACK".equals(((Enum<?>)call(packet,"func_149565_c","getAction",NONE)).name());}catch(Exception ignored){return false;}
    }
    /** The entity an attack packet hits, or null when it is not a living one. */
    static Object attacked(Object packet,Object world)throws Exception{
        Object entity=call(packet,"func_149564_a","getEntityFromWorld",new Class<?>[]{type("net.minecraft.world.World")},world);
        return entity!=null&&type("net.minecraft.entity.EntityLivingBase").isInstance(entity)
            &&!type("net.minecraft.entity.item.EntityArmorStand").isInstance(entity)?entity:null;
    }
    private void warn(Exception ex){failure=ex.toString();if(!warned){warned=true;System.err.println("[Slinky TargetHUD] "+ex.toString());}}
    public static void renderFrame(Object mc){
        if(listener==null||(flags&1)==0)return;
        listener.render(mc);
    }
    private void render(Object mc){
        boolean pushed=false;
        try{
            Object player=field(mc,"field_71439_g","thePlayer"),world=field(mc,"field_71441_e","theWorld");
            if(player==null||world==null){clear();return;}
            Object gameSettings=field(mc,"field_71474_y","gameSettings");
            if((Boolean)field(gameSettings,"field_74319_N","hideGUI"))return;
            if(lastWorld!=world){clear();lastWorld=world;}
            Object packet=pendingAttack;pendingAttack=null;
            if(packet!=null){
                Object entity=attacked(packet,world);
                if(entity!=null){lastTarget=entity;lastAttack=System.currentTimeMillis();}
            }
            Object previous=target;target=null;
            long now=System.currentTimeMillis();
            if(lastTarget!=null&&now-lastAttack<1500&&!((Boolean)field(lastTarget,"field_70128_L","isDead"))
                    &&field(lastTarget,"field_70170_p","worldObj")==world)target=lastTarget;
            if(target==null&&(flags&64)!=0){Object screen=field(mc,"field_71462_r","currentScreen");if(screen!=null&&type("net.minecraft.client.gui.GuiChat").isInstance(screen))target=player;}
            if(target==null)return;
            float health=(number(player,"func_110143_aJ","getHealth")+number(player,"func_110139_bj","getAbsorptionAmount"))/2;
            float abs=number(target,"func_110139_bj","getAbsorptionAmount")/2;
            float heal=number(target,"func_110143_aJ","getHealth")/2+abs;
            if(target!=previous){headTexture=null;animationTime=0;oldHealth=heal;newHealth=heal;}
            if((flags&16)==0||now-animationTime>=150){oldHealth=newHealth;newHealth=heal;maxHealth=number(target,"func_110138_aP","getMaxHealth")/2;if(oldHealth!=newHealth)animationTime=now;}
            float elapsed=Math.min(Math.max(now-animationTime,0),150);
            float ratio=Math.min(Math.max((oldHealth+(newHealth-oldHealth)*(elapsed/150f))/Math.max(.001f,maxHealth),0),1);
            Object font=field(mc,"field_71466_p","fontRendererObj");
            Object displayName=call(target,"func_145748_c_","getDisplayName",NONE);
            String name=((String)call(displayName,"func_150254_d","getFormattedText",NONE)).replaceAll("\u00a7\\S$","").replaceAll("(?i)\u00a7r","\u00a7f").trim();
            String healthText="\u00a7r\u00a7f"+HEALTH.format(heal)+(abs>0?"\u00a76":"\u00a7c")+"\u2764\u00a7r";
            String status="\u00a7r\u00a7l"+(heal==health?"D":heal<health?"W":"L")+"\u00a7r";
            String diff="\u00a7r"+(heal==health?"0.0":DIFFERENCE.format(health-heal))+"\u00a7r";
            Color bar=MyauColor.getHealthBlend(ratio),delta=MyauColor.getHealthBlend(Math.min(Math.max((health-heal+1)/2,0),1));
            int targetColor=teamColor(font,name);
            if((flags&2)!=0&&type("net.minecraft.entity.player.EntityPlayer").isInstance(target)){
                Object network=call(mc,"func_147114_u","getNetHandler",NONE);
                Object info=call(network,"func_175104_a","getPlayerInfo",STRING,call(target,"func_70005_c_","getName",NONE));
                if(info!=null)headTexture=call(info,"func_178837_g","getLocationSkin",NONE);
            }
            float head=(flags&2)!=0&&headTexture!=null?25:0;
            int sw=width(font,status),dw=width(font,diff);
            float content=Math.max(width(font,name)+((flags&4)!=0?4+sw:0),width(font,healthText)+((flags&4)!=0?4+dw:0));
            float total=Math.max(head+70,head+4+content);
            Object resolution=type("net.minecraft.client.gui.ScaledResolution").getConstructor(type("net.minecraft.client.Minecraft")).newInstance(mc);
            float screenW=((Number)call(resolution,"func_78326_a","getScaledWidth",NONE)).floatValue();
            float screenH=((Number)call(resolution,"func_78328_b","getScaledHeight",NONE)).floatValue();
            float x=offsetX/scale,y=offsetY/scale;
            if(anchorX==1)x+=screenW/scale/2-total/2;else if(anchorX==2)x=-x+screenW/scale-total;
            if(anchorY==1)y+=screenH/scale/2-13.5f;else if(anchorY==2)y=-y+screenH/scale-27;
            gl("func_179094_E","pushMatrix");pushed=true;
            call(type("net.minecraft.client.renderer.GlStateManager"),"func_179152_a","scale",new Class<?>[]{float.class,float.class,float.class},scale,scale,1f);
            call(type("net.minecraft.client.renderer.GlStateManager"),"func_179109_b","translate",new Class<?>[]{float.class,float.class,float.class},x,y,-450f);
            renderState(true);
            rect(0,0,total,27,new Color(0f,0f,0f,background/100).getRGB());outline(total,(flags&8)!=0?targetColor:0);
            rect(head+2,22,total-2,25,MyauColor.darker(bar,.2f).getRGB());rect(head+2,22,head+2+ratio*(total-head-4),25,bar.getRGB());
            renderState(false);gl("func_179097_i","disableDepth");gl("func_179147_l","enableBlend");blend();
            boolean shadow=(flags&32)!=0;
            text(font,"\u00a7r"+name+"\u00a7r",head+2,2,-1,shadow);text(font,healthText,head+2,12,-1,shadow);
            if((flags&4)!=0){text(font,status,total-2-sw,2,delta.getRGB(),shadow);text(font,diff,total-2-dw,12,MyauColor.darker(delta,.8f).getRGB(),shadow);}
            if(head>0){
                color(-1);Object textures=call(mc,"func_110434_K","getTextureManager",NONE);
                call(textures,"func_110577_a","bindTexture",new Class<?>[]{type("net.minecraft.util.ResourceLocation")},headTexture);
                Class<?>[] signature={int.class,int.class,float.class,float.class,int.class,int.class,int.class,int.class,float.class,float.class};
                for(float u:new float[]{8,40})call(type("net.minecraft.client.gui.Gui"),"func_152125_a","drawScaledCustomSizeModalRect",signature,2,2,u,8f,8,8,23,23,64f,64f);
                color(-1);
            }
        }catch(Exception ex){warn(ex);}
        finally{if(pushed)try{renderState(false);gl("func_179121_F","popMatrix");}catch(Exception ignored){}}
    }
    public static void drawOverlay(Object mc){
        if(listener==null||(flags&1)==0)return;
        int mode=GL11.glGetInteger(GL11.GL_MATRIX_MODE);
        GL11.glPushAttrib(GL11.GL_ALL_ATTRIB_BITS);
        GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glPushMatrix();
        GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glPushMatrix();
        try{
            Object resolution=type("net.minecraft.client.gui.ScaledResolution").getConstructor(type("net.minecraft.client.Minecraft")).newInstance(mc);
            double w=((Number)call(resolution,"func_78326_a","getScaledWidth",NONE)).doubleValue();
            double h=((Number)call(resolution,"func_78328_b","getScaledHeight",NONE)).doubleValue();
            GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glLoadIdentity();GL11.glOrtho(0,w,h,0,1000,3000);
            GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glLoadIdentity();GL11.glTranslatef(0,0,-2000);
            renderFrame(mc);
        }catch(Exception ex){listener.warn(ex);}
        finally{
            GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glPopMatrix();
            GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glPopMatrix();
            GL11.glMatrixMode(mode);GL11.glPopAttrib();
        }
    }
    private static int teamColor(Object font,String name)throws Exception {
        for(int i=0;i+1<name.length();i++)if(name.charAt(i)=='\u00a7'&&"0123456789abcdef".indexOf(Character.toLowerCase(name.charAt(i+1)))>=0)
            return 0xff000000|((Number)call(font,"func_175064_b","getColorCode",new Class<?>[]{char.class},name.charAt(i+1))).intValue();
        return -1;
    }
}

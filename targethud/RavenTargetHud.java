// Raven B4's target HUD, ported from OpenB4 (https://github.com/zyq2012zyq/OpenB4-UI-ScriptFix, commit 6f27edc):
// module/render/TargetHudModule.java, gui/TargetHudEditor.java, module/combat/KillAuraModule.java (timing) and
// util/{RenderUtils,Strings,Theme,Animation,Blur,GlowShader,EspShaders,Shader,ShaderSources}.java.
package local.slinky.targethud;

import java.awt.Color;
import java.lang.reflect.*;
import org.lwjgl.input.Mouse;
import org.lwjgl.opengl.*;

public final class RavenTargetHud {
    private static final int ON=1,LEGACY=2,DIFFERENCE=4,HEALTH=8,WIN_LOSS=16,TRADITIONAL=32,EDIT=64;
    private static final int TEXT=0xffdcdcdc,LIMIT_X=1000,LIMIT_Y=600;
    private static final long TARGET=1500,HOLD=250,FADE=400;
    private static final int NOT_DRAGGED=Integer.MIN_VALUE;

    // Colour pairs in the order of Raven's Theme enum. 0 follows Raven's default theme (Frost), 1 is the rainbow.
    private static final int FROST=8;
    private static final int[][] THEMES={null,null,
        {0xff7800c8,0xff00ffb4},{0xffffc8c8,0xfff33a6a},{0xff63f9ff,0xffff68cc},{0xfff12711,0xfff5af19},
        {0xffd7a6e7,0xffd35ae8},{0xff228b22,0xff9acd32},{0xfffdfdfd,0xffd2e1e6},{0xfffffa00,0xfffffdc3},
        {0xfff0f0f0,0xff6e6e6e},{0xffff3300,0xff320000},{0xff7dccf1,0xff1e47aa},{0xffc2b280,0xffffecb3},
        {0xff8cfefa,0xff0ed2f7},{0xff00ff19,0xffb4ffb4}};

    private static volatile int options;
    private static volatile Object pendingAttack;
    private static int theme,offsetX=70,offsetY=40;

    private static Object lastTarget,lastWorld;
    private static boolean live;
    private static long lastAttack,since;
    private static String name="";
    private static float health;
    private static double ratio;
    // Health bar animation.
    private static double shown,target=-1,from=-1;
    private static long changedAt=-1;
    // "Edit position": dragging while the chat is open.
    private static boolean dragging;
    private static int dragX,dragY,draggedTo=NOT_DRAGGED;

    public static void configure(int flags,int themeIndex,int x,int y){
        options=flags;theme=Math.max(0,Math.min(THEMES.length-1,themeIndex));offsetX=x;offsetY=y;
        if((flags&ON)==0){pendingAttack=null;clear();target=from=-1;changedAt=-1;}
        if((flags&(ON|LEGACY))!=ON)release();
    }
    private static void clear(){lastTarget=null;lastWorld=null;live=false;since=0;dragging=false;}
    public static void attackPacket(Object packet){if((options&ON)!=0&&MyauTargetHud.isAttack(packet))pendingAttack=packet;}
    /** The entity the HUD is showing, or null. */
    public static Object target(){return live?lastTarget:null;}
    /** The position chosen by dragging since the last call (x in the high half, y in the low half). */
    public static int dragged(){int result=draggedTo;draggedTo=NOT_DRAGGED;return result;}

    /** Draws one frame. Returns null, or the error text when it failed. */
    public static String render(Object mc){
        if((options&ON)==0)return null;
        try{
            Object player=MyauTargetHud.field(mc,"field_71439_g","thePlayer"),world=MyauTargetHud.field(mc,"field_71441_e","theWorld");
            if(player==null||world==null){clear();return null;}
            if(lastWorld!=world){clear();lastWorld=world;}
            long now=System.currentTimeMillis();
            track(world,now);

            MyauHud.resolve();
            Object settings=MyauTargetHud.field(mc,"field_71474_y","gameSettings"),screen=MyauTargetHud.field(mc,"field_71462_r","currentScreen");
            boolean chat=screen!=null&&MyauHud.chatScreen.isInstance(screen),editing=chat&&(options&EDIT)!=0;
            if(!editing)dragging=false;
            int alpha=255;
            if(editing){
                if(!live)describe(player,false);
            }else{
                long age=now-since;
                if(since==0||age>=HOLD+FADE)return null;
                if(age>=HOLD)alpha=255-Math.round(Math.min(255f,255f*ease((age-HOLD)/(float)FADE)));
            }
            if((Boolean)MyauTargetHud.field(settings,"field_74330_P","showDebugInfo")||screen!=null&&!chat||alpha<=0)return null;
            draw(mc,label(player),alpha,editing);
            return null;
        }catch(Throwable ex){
            Throwable cause=ex instanceof InvocationTargetException&&ex.getCause()!=null?ex.getCause():ex;
            return cause.toString();
        }
    }

    // Raven shows KillAura's target. Here it is the entity attacked last, as in the Myau style.
    private static void track(Object world,long now)throws Exception{
        Object packet=pendingAttack;pendingAttack=null;
        Object entity=packet==null?null:MyauTargetHud.attacked(packet,world);
        if(entity!=null){lastTarget=entity;lastAttack=now;}
        live=lastTarget!=null&&now-lastAttack<TARGET&&!(Boolean)MyauTargetHud.field(lastTarget,"field_70128_L","isDead")
            &&MyauTargetHud.field(lastTarget,"field_70170_p","worldObj")==world;
        if(!live){lastTarget=null;return;}
        describe(lastTarget,true);
        since=now;
        if(health<=0){live=false;lastTarget=null;}       // dead: leave the empty bar to fade out
    }
    private static void describe(Object entity,boolean absorption)throws Exception{
        Object display=MyauTargetHud.call(entity,"func_145748_c_","getDisplayName",MyauTargetHud.NONE);
        name=(String)MyauTargetHud.call(display,"func_150260_c","getUnformattedText",MyauTargetHud.NONE);
        health=MyauTargetHud.number(entity,"func_110143_aJ","getHealth")+(absorption?MyauTargetHud.number(entity,"func_110139_bj","getAbsorptionAmount"):0);
        ratio=Math.min(health/MyauTargetHud.number(entity,"func_110138_aP","getMaxHealth"),1f);
    }
    private static float ease(float t){return t<.5f?4f*t*t*t:(t-1f)*(2f*t-2f)*(2f*t-2f)+1f;}

    // ---- text ----
    private static String number(float value){
        double d=Math.round(value*10.0)/10.0;
        return d==Math.floor(d)?Long.toString((long)d):Double.toString(d);
    }
    private static String label(Object player)throws Exception{
        StringBuilder out=new StringBuilder(name);
        if((options&HEALTH)!=0)out.append(" \u00a7").append(ratio<.3?'c':ratio<.5?'6':ratio<.7?'e':'a').append(number(health));
        float own=MyauTargetHud.number(player,"func_110143_aJ","getHealth")+MyauTargetHud.number(player,"func_110139_bj","getAbsorptionAmount");
        if((options&DIFFERENCE)!=0){
            float d=own-health;
            out.append(" \u00a7").append(d>=8?'2':d>2?'a':d>-2?'e':d>-6?'6':'c');
            if(d>=0)out.append('+');
            out.append(number(d));
        }
        if((options&WIN_LOSS)!=0)
            out.append(ratio<=(double)(own/MyauTargetHud.number(player,"func_110138_aP","getMaxHealth"))?" \u00a7aW":" \u00a7cL");
        if(out.length()<14){
            String pad="          ".substring(0,(16-out.length()+1)/2);
            out.insert(0,pad).append(pad);
        }
        return out.toString();
    }

    // ---- colours ----
    static int rainbow(long speed,long offset){
        long time=System.currentTimeMillis()+offset;
        return Color.getHSBColor((float)(time%(15000L/speed))/(15000f/(float)speed),.75f,1f).getRGB();
    }
    static int alpha(int rgb,int alpha){return rgb&0xffffff|alpha<<24;}
    private static int blend(int a,int b,double amount){
        int n=(int)(amount*255),m=255-n,out=0;
        for(int shift=0;shift<32;shift+=8)out|=((a>>shift&255)*n+(b>>shift&255)*m>>8)<<shift;
        return out;
    }
    private static int healthColor(double d){return d<.3?0xffff2626:d<.5?0xffffd026:d<.7?0xffffff26:0xff26ff26;}
    private static int[] pair(){
        if(theme==1){int c=rainbow(2,0);return new int[]{c,c};}
        return THEMES[theme==0?FROST:theme];
    }
    /** A theme's colour at this moment. */
    static int themeColor(int theme){return themeColor(theme,0);}
    static int themeColor(int theme,double offset){
        if(theme==1)return rainbow(1,(long)offset);
        int[] pair=THEMES[theme==0?FROST:theme];
        return blend(pair[0],pair[1],(Math.sin(System.currentTimeMillis()/1.0E8*.5*400000.0+offset*.55f)+1)*.5);
    }

    // ---- drawing ----
    private static void draw(Object mc,String text,int alpha,boolean editing)throws Exception{
        Object font=MyauTargetHud.field(mc,"field_71466_p","fontRendererObj"),res=MyauHud.resolution.newInstance(mc);
        double w=((Number)MyauTargetHud.call(res,"func_78327_c","getScaledWidth_double",MyauTargetHud.NONE)).doubleValue();
        double h=((Number)MyauTargetHud.call(res,"func_78324_d","getScaledHeight_double",MyauTargetHud.NONE)).doubleValue();
        int scaledW=((Number)MyauTargetHud.call(res,"func_78326_a","getScaledWidth",MyauTargetHud.NONE)).intValue();
        int scaledH=((Number)MyauTargetHud.call(res,"func_78328_b","getScaledHeight",MyauTargetHud.NONE)).intValue();
        int width=MyauTargetHud.width(font,text)+8;
        if(editing)drag(scaledW/2-width/2,scaledH/2,width,w,h);
        int x=scaledW/2-width/2+offsetX,y=scaledH/2+offsetY;

        boolean[] before=new boolean[MyauHud.CAPS.length];
        for(int i=0;i<before.length;i++)before[i]=GL11.glIsEnabled(MyauHud.CAPS[i]);
        boolean lighting=GL11.glIsEnabled(GL11.GL_LIGHTING);
        int mode=GL11.glGetInteger(GL11.GL_MATRIX_MODE);
        GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glPushMatrix();GL11.glLoadIdentity();GL11.glOrtho(0,w,h,0,1000,3000);
        GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glPushMatrix();GL11.glLoadIdentity();GL11.glTranslatef(0,0,-2000);
        try{
            if(lighting)GL11.glDisable(GL11.GL_LIGHTING);
            // Shapes go to GL directly. Texture bindings stay out of the saved state: GlStateManager caches them,
            // and the shader passes put back the ones they change.
            GL11.glPushAttrib(GL11.GL_ALL_ATTRIB_BITS&~GL11.GL_TEXTURE_BIT);
            try{
                GL11.glDisable(GL11.GL_DEPTH_TEST);GL11.glDisable(GL11.GL_CULL_FACE);GL11.glDisable(GL11.GL_ALPHA_TEST);
                GL11.glDisable(GL11.GL_TEXTURE_2D);GL11.glEnable(GL11.GL_BLEND);GL11.glBlendFunc(770,771);
                shapes(x-8,y-8,x+width,y+16,alpha,w,h);
            }finally{GL11.glPopAttrib();}
            MyauHud.cap(0,true);MyauHud.cap(1,true);MyauHud.cap(2,false);MyauHud.cap(3,true);MyauHud.cap(4,false);
            MyauHud.blendFunc.invoke(null,770,771);GL11.glBlendFunc(770,771);
            MyauTargetHud.text(font,text,x,y,alpha(TEXT,Math.max(4,alpha)),true);
            if(editing)hint(font,scaledW/2-84,scaledH/2-20);
        }finally{
            GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glPopMatrix();
            GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glPopMatrix();
            GL11.glMatrixMode(mode);
            if(lighting)GL11.glEnable(GL11.GL_LIGHTING);
            for(int i=0;i<before.length;i++)MyauHud.cap(i,before[i]);
            MyauHud.resetColor.invoke(null);MyauHud.setColor.invoke(null,1f,1f,1f,1f);
        }
    }
    private static void drag(int x,int y,int width,double w,double h){
        if(!Mouse.isCreated()||!Mouse.isButtonDown(0)){dragging=false;return;}
        int mx=(int)(Mouse.getX()*w/Math.max(1,Display.getWidth())),my=(int)(h-Mouse.getY()*h/Math.max(1,Display.getHeight()))-1;
        if(dragging){
            offsetX=Math.max(-LIMIT_X,Math.min(LIMIT_X,mx-dragX));offsetY=Math.max(-LIMIT_Y,Math.min(LIMIT_Y,my-dragY));
            draggedTo=offsetX<<16|offsetY&0xffff;
        }else if(mx>x+offsetX-8&&mx<x+offsetX+width&&my>y+offsetY-8&&my<y+offsetY+29){
            dragging=true;dragX=mx-offsetX;dragY=my-offsetY;
        }
    }
    static void hint(Object font,int x,int y)throws Exception{
        long offset=0;
        for(char c:"Edit the HUD position by dragging.".toCharArray()){
            String s=String.valueOf(c);
            MyauTargetHud.text(font,s,x,y,rainbow(2,offset),true);
            x+=MyauTargetHud.width(font,s);
            if(c!=' ')offset-=90;
        }
    }
    private static void shapes(int x1,int y1,int x2,int y2,int alpha,double w,double h){
        boolean legacy=(options&LEGACY)!=0,traditional=(options&TRADITIONAL)!=0;
        int back=Math.min(alpha,100),bar=Math.min(alpha,210),left=x1+6,right=x2-6;
        int[] rgb=pair();
        boolean falling=!legacy&&target<from;
        animate(legacy,falling);
        double d=shown,front=falling?target:d;
        if(legacy)border(x1,y1,x2,y2+13,10,alpha(0,back),alpha(rgb[0],alpha),alpha(rgb[1],alpha));
        else if(ready())glass(x1,y1,x2,y2+13,bar,w,h);
        else rounded(x1,y1,x2,y2+13,5,alpha(0,back),alpha(0,back));
        if(d<1)rounded(left,y2,right,y2+5,4,alpha(0,back),alpha(0,back));
        int first=traditional?healthColor(d):rgb[0];
        if(falling&&target<1)
            rounded(left,y2,(float)(right+(left-right)*(1-d)),y2+5,4,alpha(first,back),alpha(traditional?first:blend(rgb[0],rgb[1],1-d),back));
        rounded(left,y2,(float)(right+(left-right)*(1-front)),y2+5,4,alpha(first,bar),alpha(traditional?first:blend(rgb[0],rgb[1],1-front),bar));
    }
    // Legacy slides for 125 ms. Modern eases out, 500 ms up or 800 ms down, with a lighter bar trailing a loss.
    private static void animate(boolean legacy,boolean falling){
        if(target==-1){target=shown=ratio;return;}
        long now=System.currentTimeMillis(),age=now-changedAt,duration=legacy?125:falling?800:500;
        if(ratio!=target){
            from=age>duration?target:shown;
            target=ratio;changedAt=now;
        }else if(age<=duration){
            double t=Math.min(1.0,(double)age/duration);
            shown=from+(target-from)*(legacy?t:1-Math.pow(1-t,5));
        }else shown=ratio;
    }

    private static void color(int argb){GL11.glColor4f((argb>>16&255)/255f,(argb>>8&255)/255f,(argb&255)/255f,(argb>>>24)/255f);}
    // Half of a rounded rectangle's edge, in half pixels: the left side downwards or the right side upwards.
    private static void side(boolean left,float x1,float y1,float x2,float y2,float r){
        float s=left?-r:r,x=left?x1+r:x2-r;
        for(int i=0;i<=30;i++){double a=Math.toRadians(i*3);GL11.glVertex2d(x+Math.sin(a)*s,(left?y1+r:y2-r)+Math.cos(a)*s);}
        for(int i=30;i<=60;i++){double a=Math.toRadians(i*3);GL11.glVertex2d(x+Math.sin(a)*s,(left?y2-r:y1+r)+Math.cos(a)*s);}
    }
    static void rounded(float x1,float y1,float x2,float y2,float r,int c1,int c2){
        x1*=2;y1*=2;x2*=2;y2*=2;r=Math.min(r,Math.min((x2-x1)/2,(y2-y1)/2));
        GL11.glPushMatrix();GL11.glScaled(.5,.5,.5);
        GL11.glShadeModel(GL11.GL_SMOOTH);
        GL11.glBegin(GL11.GL_POLYGON);
        color(c1);side(true,x1,y1,x2,y2,r);
        color(c2);side(false,x1,y1,x2,y2,r);
        GL11.glEnd();
        GL11.glPopMatrix();
    }
    static void border(float x1,float y1,float x2,float y2,float r,int fill,int c1,int c2){
        rounded(x1,y1,x2,y2,r,fill,fill);
        x1*=2;y1*=2;x2*=2;y2*=2;
        GL11.glPushMatrix();GL11.glScaled(.5,.5,.5);
        GL11.glEnable(GL11.GL_LINE_SMOOTH);GL11.glLineWidth(2);
        GL11.glBegin(GL11.GL_LINE_LOOP);
        color(c1);side(true,x1,y1,x2,y2,r);
        color(c2);side(false,x1,y1,x2,y2,r);
        GL11.glEnd();
        GL11.glDisable(GL11.GL_LINE_SMOOTH);
        GL11.glPopMatrix();
    }

    /** "Render ESP": fills the target's box. Coordinates are relative to the camera. */
    public static void box(float x1,float y1,float z1,float x2,float y2,float z2){
        box(x1,y1,z1,x2,y2,z2,alpha(themeColor(theme),94));         // 0.37
    }
    static void box(float x1,float y1,float z1,float x2,float y2,float z2,int argb){
        GL11.glPushAttrib(GL11.GL_ALL_ATTRIB_BITS&~GL11.GL_TEXTURE_BIT);
        GL11.glEnable(GL11.GL_BLEND);GL11.glBlendFunc(770,771);GL11.glDisable(GL11.GL_TEXTURE_2D);
        GL11.glDisable(GL11.GL_DEPTH_TEST);GL11.glDepthMask(false);
        GL11.glEnable(GL11.GL_CULL_FACE);       // one layer: only the faces turned to the camera
        color(argb);
        float[] v={x1,y1,z1,x1,y2,z1,x2,y2,z1,x2,y1,z1, x1,y1,z2,x2,y1,z2,x2,y2,z2,x1,y2,z2,
                   x1,y1,z1,x1,y1,z2,x1,y2,z2,x1,y2,z1, x2,y1,z1,x2,y2,z1,x2,y2,z2,x2,y1,z2,
                   x1,y1,z1,x2,y1,z1,x2,y1,z2,x1,y1,z2, x1,y2,z1,x1,y2,z2,x2,y2,z2,x2,y2,z1};
        GL11.glBegin(GL11.GL_QUADS);
        for(int i=0;i<v.length;i+=3)GL11.glVertex3f(v[i],v[i+1],v[i+2]);
        GL11.glEnd();
        GL11.glColor4f(1,1,1,1);
        GL11.glPopAttrib();
    }

    /** A square column of light standing at x, z. The world hides it. */
    static void beam(float x,float y,float z,float height,float r,int argb){
        GL11.glPushAttrib(GL11.GL_ALL_ATTRIB_BITS&~GL11.GL_TEXTURE_BIT);
        GL11.glEnable(GL11.GL_BLEND);GL11.glBlendFunc(770,771);GL11.glDisable(GL11.GL_TEXTURE_2D);
        GL11.glEnable(GL11.GL_DEPTH_TEST);GL11.glDepthFunc(GL11.GL_LEQUAL);GL11.glDepthMask(false);GL11.glDisable(GL11.GL_CULL_FACE);
        color(argb);
        float[] v={x-r,z-r,x+r,z-r,x+r,z+r,x-r,z+r,x-r,z-r};
        GL11.glBegin(GL11.GL_QUAD_STRIP);
        for(int i=0;i<v.length;i+=2){GL11.glVertex3f(v[i],y+height,v[i+1]);GL11.glVertex3f(v[i],y,v[i+1]);}
        GL11.glEnd();
        GL11.glColor4f(1,1,1,1);
        GL11.glPopAttrib();
    }

    // ---- Modern's glow and blurred background ----
    // Framebuffers are bound from Java on purpose. OneClient's Pylon follows the binding through LWJGL and cannot
    // see binds made from native code.
    private static final int SCENE=0,MASK=1,OUT=2,HALF=3,QUARTER=4,MASK_UNIT=GL13.GL_TEXTURE0+16;
    private static final int[] buffers=new int[5],textures=new int[5];
    private static int bufferW,bufferH;
    private static int rectangle,blurDown,blurUp,glowDown,glowUp;
    private static boolean unsupported;

    private static final String VERTEX="#version 120\nvoid main(){gl_TexCoord[0]=gl_MultiTexCoord0;gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;}";
    private static final String RECTANGLE="#version 120\nuniform vec2 u_size;uniform float u_radius;uniform vec4 u_color;\n"
        +"void main(){gl_FragColor=vec4(u_color.rgb,u_color.a*smoothstep(1.0,0.0,length(max((abs(gl_TexCoord[0].st-0.5)+0.5)*u_size-u_size+u_radius,0.0))-u_radius+0.5));}";
    private static final String PASS="#version 120\nuniform sampler2D inTexture,textureToCheck;uniform vec2 offset,halfpixel,iResolution;uniform float check;\n";
    private static final String BLUR_READ="vec4 at(vec2 p){return texture2D(inTexture,gl_FragCoord.xy/iResolution+p*offset);}\n";
    // The glow weights every sample by its alpha, so that empty pixels do not darken it.
    private static final String GLOW_READ="vec4 at(vec2 p){vec4 c=texture2D(inTexture,gl_FragCoord.xy/iResolution+p*offset);return vec4(c.rgb*c.a,c.a);}\n";
    private static final String DOWN="void main(){vec2 h=halfpixel;vec2 f=vec2(h.x,-h.y);vec4 sum=(at(vec2(0.0))*4.0+at(-h)+at(h)+at(f)+at(-f))/8.0;\n";
    private static final String UP_REST="+at(vec2(-h.x,h.y))*2.0+at(vec2(0.0,h.y*2.0))+at(h)*2.0+at(vec2(h.x*2.0,0.0))+at(vec2(h.x,-h.y))*2.0+at(vec2(0.0,-h.y*2.0))+at(-h)*2.0)/12.0;"
        +"float mask=texture2D(textureToCheck,gl_TexCoord[0].st).a;\n";
    private static final String GLOW_COLOR="sum.rgb/max(sum.a,0.0001)";

    private static int program(String fragment){return program(VERTEX,fragment);}
    static int program(String vertex,String fragment){
        int[] shaders={GL20.glCreateShader(GL20.GL_VERTEX_SHADER),GL20.glCreateShader(GL20.GL_FRAGMENT_SHADER)};
        int program=GL20.glCreateProgram();
        for(int i=0;i<2;i++){
            GL20.glShaderSource(shaders[i],i==0?vertex:fragment);GL20.glCompileShader(shaders[i]);
            if(GL20.glGetShaderi(shaders[i],GL20.GL_COMPILE_STATUS)==0)throw new IllegalStateException(GL20.glGetShaderInfoLog(shaders[i],512));
            GL20.glAttachShader(program,shaders[i]);
        }
        GL20.glLinkProgram(program);
        for(int shader:shaders)GL20.glDeleteShader(shader);
        if(GL20.glGetProgrami(program,GL20.GL_LINK_STATUS)==0)throw new IllegalStateException(GL20.glGetProgramInfoLog(program,512));
        return program;
    }
    // False when the driver cannot run the shaders. Modern then keeps a plain translucent background.
    private static boolean ready(){
        if(unsupported)return false;
        if(glowUp!=0)return true;
        try{
            rectangle=program(RECTANGLE);
            blurDown=program(PASS+BLUR_READ+DOWN+"gl_FragColor=vec4(sum.rgb,1.0);}");
            blurUp=program(PASS+BLUR_READ+"void main(){vec2 h=halfpixel;vec4 sum=(at(vec2(-h.x*2.0,0.0))"+UP_REST+"gl_FragColor=vec4(sum.rgb,mix(1.0,mask,check));}");
            glowDown=program(PASS+GLOW_READ+DOWN+"gl_FragColor=vec4("+GLOW_COLOR+",sum.a);}");
            glowUp=program(PASS+GLOW_READ+"void main(){vec2 h=halfpixel;vec4 sum=(at(vec2(-h.x,0.0))"+UP_REST+"gl_FragColor=vec4("+GLOW_COLOR+",sum.a*mix(1.0,1.0-mask,check));}");
            return true;
        }catch(RuntimeException ex){
            unsupported=true;
            System.err.println("[Slinky TargetHUD] Raven Modern without blur: "+ex.getMessage());
            return false;
        }
    }
    private static void allocate(int w,int h){
        if(buffers[SCENE]!=0&&bufferW==w&&bufferH==h)return;
        releaseBuffers();
        for(int i=0;i<buffers.length;i++){
            boolean small=i>=HALF;
            textures[i]=GL11.glGenTextures();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D,textures[i]);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D,GL11.GL_TEXTURE_MIN_FILTER,small?GL11.GL_LINEAR:GL11.GL_NEAREST);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D,GL11.GL_TEXTURE_MAG_FILTER,small?GL11.GL_LINEAR:GL11.GL_NEAREST);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D,GL11.GL_TEXTURE_WRAP_S,small?GL14.GL_MIRRORED_REPEAT:GL12.GL_CLAMP_TO_EDGE);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D,GL11.GL_TEXTURE_WRAP_T,small?GL14.GL_MIRRORED_REPEAT:GL12.GL_CLAMP_TO_EDGE);
            GL11.glTexImage2D(GL11.GL_TEXTURE_2D,0,GL11.GL_RGBA8,size(i,w),size(i,h),0,GL11.GL_RGBA,GL11.GL_UNSIGNED_BYTE,(java.nio.ByteBuffer)null);
            buffers[i]=GL30.glGenFramebuffers();
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER,buffers[i]);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER,GL30.GL_COLOR_ATTACHMENT0,GL11.GL_TEXTURE_2D,textures[i],0);
        }
        bufferW=w;bufferH=h;
    }
    private static int size(int buffer,int full){return Math.max(1,full>>(buffer<HALF?0:buffer-OUT));}
    private static void releaseBuffers(){
        for(int i=0;i<buffers.length;i++){
            if(buffers[i]!=0)GL30.glDeleteFramebuffers(buffers[i]);
            if(textures[i]!=0)GL11.glDeleteTextures(textures[i]);
            buffers[i]=textures[i]=0;
        }
    }
    // Needs the game's GL context: configure() runs on the render thread.
    private static void release(){
        releaseBuffers();
        RavenPlayerEsp.releasePrograms();
        for(int program:new int[]{rectangle,blurDown,blurUp,glowDown,glowUp})if(program!=0)GL20.glDeleteProgram(program);
        rectangle=blurDown=blurUp=glowDown=glowUp=0;
    }
    /** The ClickGUI closed: keep only what the target HUD needs. `all` when the client unloads. */
    static void releaseIfUnused(boolean all){
        if(all)release();
        else if((options&(ON|LEGACY))!=ON)releaseBuffers();
    }
    // What the passes change: viewport, framebuffers, program, texture units.
    private static int[] save(){
        java.nio.IntBuffer view=java.nio.ByteBuffer.allocateDirect(64).order(java.nio.ByteOrder.nativeOrder()).asIntBuffer();
        GL11.glGetInteger(GL11.GL_VIEWPORT,view);
        int unit=GL11.glGetInteger(GL13.GL_ACTIVE_TEXTURE);
        GL13.glActiveTexture(MASK_UNIT);int maskBinding=GL11.glGetInteger(GL11.GL_TEXTURE_BINDING_2D);
        GL13.glActiveTexture(GL13.GL_TEXTURE0);int binding=GL11.glGetInteger(GL11.GL_TEXTURE_BINDING_2D);
        return new int[]{view.get(0),view.get(1),view.get(2),view.get(3),
            GL11.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING),GL11.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING),
            GL11.glGetInteger(GL20.GL_CURRENT_PROGRAM),unit,maskBinding,binding};
    }
    private static void restore(int[] s){
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER,s[5]);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER,s[4]);
        GL20.glUseProgram(s[6]);
        GL13.glActiveTexture(MASK_UNIT);GL11.glBindTexture(GL11.GL_TEXTURE_2D,s[8]);
        GL13.glActiveTexture(GL13.GL_TEXTURE0);GL11.glBindTexture(GL11.GL_TEXTURE_2D,s[9]);
        GL13.glActiveTexture(s[7]);
        GL11.glViewport(s[0],s[1],s[2],s[3]);
        GL11.glDisable(GL11.GL_TEXTURE_2D);GL11.glEnable(GL11.GL_BLEND);
    }
    private static void copyScreen(int[] s){
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER,s[4]);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER,buffers[SCENE]);
        GL30.glBlitFramebuffer(s[0],s[1],s[0]+s[2],s[1]+s[3],0,0,s[2],s[3],GL11.GL_COLOR_BUFFER_BIT,GL11.GL_NEAREST);
    }
    /** Blurs everything drawn so far. */
    static void blurScreen(float offset,double w,double h){
        if(offset<=0||!ready())return;
        int[] s=save();
        try{
            GL11.glDisable(GL11.GL_SCISSOR_TEST);
            allocate(s[2],s[3]);
            copyScreen(s);
            passes(textures[SCENE],blurDown,blurUp,offset,false,w,h);
            composite(s[4],s[0],s[1],s[2],s[3],w,h);
        }finally{restore(s);}
    }
    private static void glass(float x1,float y1,float x2,float y2,int alpha,double w,double h){
        int[] s=save();
        try{
            GL11.glDisable(GL11.GL_SCISSOR_TEST);
            allocate(s[2],s[3]);
            float strength=alpha/210f;
            // Glow around the panel.
            mask(x1,y1,x2,y2,alpha(0,alpha));
            passes(textures[MASK],glowDown,glowUp,1.3f*strength,true,w,h);
            composite(s[4],s[0],s[1],s[2],s[3],w,h);
            // Blurred copy of what is on screen so far, inside the panel.
            copyScreen(s);
            mask(x1,y1,x2,y2,-1);
            passes(textures[SCENE],blurDown,blurUp,2f*strength,true,w,h);
            composite(s[4],s[0],s[1],s[2],s[3],w,h);
        }finally{restore(s);}
    }
    private static void bind(int buffer,float r,float g,float b){
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER,buffers[buffer]);
        GL11.glViewport(0,0,size(buffer,bufferW),size(buffer,bufferH));
        GL11.glClearColor(r,g,b,0);GL11.glClear(GL11.GL_COLOR_BUFFER_BIT);
    }
    private static void mask(float x1,float y1,float x2,float y2,int argb){
        bind(MASK,1,1,1);               // Minecraft clears its framebuffers to transparent white
        GL11.glEnable(GL11.GL_BLEND);
        GL20.glUseProgram(rectangle);
        GL20.glUniform2f(uniform(rectangle,"u_size"),x2-x1,y2-y1);
        GL20.glUniform1f(uniform(rectangle,"u_radius"),5);
        GL20.glUniform4f(uniform(rectangle,"u_color"),(argb>>16&255)/255f,(argb>>8&255)/255f,(argb&255)/255f,(argb>>>24)/255f);
        quad(x1,y1,x2-x1,y2-y1);
    }
    // Two steps down and two up again. The last one leaves the result in OUT, cut with the mask if asked to.
    private static void passes(int source,int down,int up,float offset,boolean cut,double w,double h){
        GL11.glDisable(GL11.GL_BLEND);
        pass(HALF,source,down,offset,false,w,h);
        pass(QUARTER,textures[HALF],down,offset,false,w,h);
        pass(HALF,textures[QUARTER],up,offset,false,w,h);
        pass(OUT,textures[HALF],up,offset,cut,w,h);
    }
    private static void pass(int buffer,int source,int program,float offset,boolean check,double w,double h){
        bind(buffer,0,0,0);
        GL13.glActiveTexture(MASK_UNIT);GL11.glBindTexture(GL11.GL_TEXTURE_2D,check?textures[MASK]:0);
        GL13.glActiveTexture(GL13.GL_TEXTURE0);GL11.glBindTexture(GL11.GL_TEXTURE_2D,source);
        GL20.glUseProgram(program);
        float bw=size(buffer,bufferW),bh=size(buffer,bufferH);
        GL20.glUniform1i(uniform(program,"inTexture"),0);GL20.glUniform1i(uniform(program,"textureToCheck"),16);
        GL20.glUniform2f(uniform(program,"offset"),offset,offset);GL20.glUniform1f(uniform(program,"check"),check?1:0);
        GL20.glUniform2f(uniform(program,"halfpixel"),1/bw,1/bh);GL20.glUniform2f(uniform(program,"iResolution"),bw,bh);
        quad(0,0,w,h);
    }
    private static void composite(int framebuffer,int x,int y,int width,int height,double w,double h){
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER,framebuffer);
        GL11.glViewport(x,y,width,height);
        GL20.glUseProgram(0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D,textures[OUT]);
        GL11.glEnable(GL11.GL_TEXTURE_2D);GL11.glEnable(GL11.GL_BLEND);GL11.glColor4f(1,1,1,1);
        quad(0,0,w,h);
        GL11.glDisable(GL11.GL_TEXTURE_2D);
    }
    // ---- PlayerESP's outlines (RavenPlayerEsp.java) ----
    // The caller sets a 1 x 1 orthographic view first, top left at 0, 0.
    /** Binds the mask buffer, cleared, at the size of the current viewport. Null when the shaders cannot run. */
    static int[] beginMask(){
        if(!ready())return null;
        int[] s=save();
        allocate(s[2],s[3]);
        // allocate() may have bound its textures; the game's cache still thinks the old ones are bound
        GL13.glActiveTexture(MASK_UNIT);GL11.glBindTexture(GL11.GL_TEXTURE_2D,s[8]);
        GL13.glActiveTexture(GL13.GL_TEXTURE0);GL11.glBindTexture(GL11.GL_TEXTURE_2D,s[9]);
        GL13.glActiveTexture(s[7]);
        bind(MASK,0,0,0);
        return s;
    }
    static int maskTexture(){return textures[MASK];}
    /** For PlayerESP's wide outlines: OUT, cleared, as the target; the mask on MASK_UNIT (sampler 16) to read. */
    static void bindOut(){
        bind(OUT,0,0,0);
        GL13.glActiveTexture(MASK_UNIT);GL11.glBindTexture(GL11.GL_TEXTURE_2D,textures[MASK]);GL13.glActiveTexture(GL13.GL_TEXTURE0);
    }
    static int outTexture(){return textures[OUT];}
    /** Back to the framebuffer and viewport that were bound. */
    static void unbindMask(int[] s){
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER,s[5]);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER,s[4]);
        GL11.glViewport(s[0],s[1],s[2],s[3]);
    }
    /** Raven's bloom around the mask's shapes, not inside them, onto the framebuffer that was bound. */
    static void glowMask(int[] s,float offset){
        passes(textures[MASK],glowDown,glowUp,offset,true,1,1);
        composite(s[4],s[0],s[1],s[2],s[3],1,1);
    }
    /** Puts back what beginMask changed. `texture`: what unit 0 has bound now, as GlStateManager knows it. */
    static void endMask(int[] s,int texture){
        restore(s);
        int unit=GL11.glGetInteger(GL13.GL_ACTIVE_TEXTURE);
        GL13.glActiveTexture(GL13.GL_TEXTURE0);GL11.glBindTexture(GL11.GL_TEXTURE_2D,texture);GL13.glActiveTexture(unit);
    }
    static void screenQuad(){quad(0,0,1,1);}

    private static int uniform(int program,String name){return GL20.glGetUniformLocation(program,name);}
    private static void quad(double x,double y,double w,double h){
        GL11.glBegin(GL11.GL_QUADS);
        GL11.glTexCoord2f(0,0);GL11.glVertex2d(x,y+h);
        GL11.glTexCoord2f(1,0);GL11.glVertex2d(x+w,y+h);
        GL11.glTexCoord2f(1,1);GL11.glVertex2d(x+w,y);
        GL11.glTexCoord2f(0,1);GL11.glVertex2d(x,y);
        GL11.glEnd();
    }
}

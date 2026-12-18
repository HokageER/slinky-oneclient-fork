// Raven B4's PlayerESP. Ported from OpenB4 (https://github.com/zyq2012zyq/OpenB4-UI-ScriptFix, commit 6f27edc):
// module/render/PlayerESPModule.java, client/RenderDispatcher.java and
// util/{Render3D,RenderUtils,EspShaders,GlowShader,ShaderSources,Strings,Theme}.java.
//
// Slinky decides who is a bot (Raven's BotCheck is for Hypixel). The native side sends the other players once a
// tick; this class draws them every frame from Slinky's world pass.
package local.slinky.targethud;

import java.lang.ref.WeakReference;
import java.lang.reflect.*;
import java.nio.*;
import java.util.*;
import org.lwjgl.opengl.*;

public final class RavenPlayerEsp {
    private static final int RAINBOW=1,HEALTH_BAR=2,RED_ON_DAMAGE=4,SELF=8,TEAM_COLOR=16,SHOW_INVIS=32,CONSTANT_GLOW=64;
    // Raven's "Type", in the order of its choice. The outlines are drawn by shaders. Slinky's Multi draws several at
    // once, so the native side sends a set: bit 1<<OUTLINE for Outline, and so on.
    private static final int NONE=0,OUTLINE=1,LIGHT_GLOW=2,HEAVY_GLOW=3,BOX=4,SHADED=5,FLAT=6,RING=7;
    private static final int OUTLINES=1<<OUTLINE|1<<LIGHT_GLOW|1<<HEAVY_GLOW,SHAPES=1<<BOX|1<<SHADED|1<<FLAT|1<<RING;
    private static final int FLARE=0xfff12711,FRAME=0xff0c0c0c,BAR_BACK=0xff494949;
    private static final Object[] EMPTY=new Object[0];

    private static int types=1<<OUTLINE,color=0xff00ffff,options=HEALTH_BAR|SHOW_INVIS,width=2;
    static final int MAX_WIDTH=10,MAX_GLOW=64;
    // How far the glows reach, in pixels. Raven's: about 12 for Light (blur 1.5) and 56 for Heavy (blur 6.5).
    static final int LIGHT_REACH=12,HEAVY_REACH=56;
    private static int lightGlow=LIGHT_REACH,heavyGlow=HEAVY_REACH;
    // Slinky's Saturation and Brightness, on whatever colour Raven's settings give: 0 saturation is grey.
    private static float saturation=1,brightness=1;
    private static int tone(int argb){
        if(saturation>=1&&brightness>=1)return argb;
        float[] hsb=java.awt.Color.RGBtoHSB(argb>>16&255,argb>>8&255,argb&255,null);
        return argb&0xff000000|java.awt.Color.HSBtoRGB(hsb[0],hsb[1]*saturation,hsb[2]*brightness)&0xffffff;
    }
    private static int rainbow(long speed,long offset){return tone(RavenTargetHud.rainbow(speed,offset));}
    private static Object[] players=EMPTY;
    private static WeakReference<Object> playersWorld=new WeakReference<Object>(null);

    private static boolean has(int kind){return (types&1<<kind)!=0;}
    /** Raven's settings. kinds: the types to draw, one bit each. rgb: Red, Green and Blue. lineWidth: the outline's, in
     *  pixels (Raven's is 2). lightBlur, heavyBlur: how far each glow reaches, in pixels. */
    public static void configure(int kinds,int rgb,int flags,int lineWidth,int lightBlur,int heavyBlur,int saturationPercent,int brightnessPercent){
        saturation=Math.max(0,Math.min(100,saturationPercent))/100f;brightness=Math.max(0,Math.min(100,brightnessPercent))/100f;
        types=kinds&(OUTLINES|SHAPES);color=0xff000000|rgb;options=flags;width=Math.max(1,Math.min(MAX_WIDTH,lineWidth));
        lightGlow=Math.max(2,Math.min(MAX_GLOW,lightBlur));heavyGlow=Math.max(2,Math.min(MAX_GLOW,heavyBlur));
    }
    /** Once a tick: the players to draw besides yourself, without bots. */
    public static void players(Object world,Object[] list){players=list==null?EMPTY:list;playersWorld=new WeakReference<Object>(world);}
    public static void clear(){players=EMPTY;playersWorld.clear();}

    // ---- colours (PlayerESPModule.color and teamColor) ----
    private static int color(Object mc,Object e,float pt)throws Exception{
        int n=(options&TEAM_COLOR)!=0?teamColor(mc,e):(options&RAINBOW)!=0?0:color;
        int hurt=intField(e,"field_70737_aN","hurtTime");
        if((options&RED_ON_DAMAGE)!=0&&hurt>1){
            if(n==0)n=RavenTargetHud.rainbow(2,0);   // toned once, below
            double d=Math.max(0,Math.min(1,(hurt-pt-1f)/7.0));
            n=blend(FLARE,n,d);
        }
        return n==0?0:tone(n);   // 0: rainbow, toned where it is drawn
    }
    private static int teamColor(Object mc,Object e)throws Exception{
        int n=0xffffff;
        Object team=MyauTargetHud.call(e,"func_96124_cp","getTeam",MyauTargetHud.NONE);
        if(team!=null){
            String prefix=(String)MyauTargetHud.call(team,"func_96668_e","getColorPrefix",MyauTargetHud.NONE);
            Object font=MyauTargetHud.field(mc,"field_71466_p","fontRendererObj");
            String s=(String)MyauTargetHud.call(font.getClass(),"func_78282_e","getFormatFromString",MyauTargetHud.STRING,prefix);
            if(s.length()>=2)n=((Number)MyauTargetHud.call(font,"func_175064_b","getColorCode",new Class<?>[]{char.class},s.charAt(1))).intValue();
        }
        return 0xff000000|n&0xffffff;
    }
    private static int blend(int a,int b,double amount){
        int n=(int)(amount*255),m=255-n,out=0;
        for(int shift=0;shift<32;shift+=8)out|=((a>>shift&255)*n+(b>>shift&255)*m>>8)<<shift;
        return out;
    }
    private static int healthColor(double d){return d<.3?0xffff2626:d<.5?0xffffd026:d<.7?0xffffff26:0xff26ff26;}

    // ---- entities ----
    private static int intField(Object o,String srg,String mcp)throws Exception{return ((Number)MyauTargetHud.field(o,srg,mcp)).intValue();}
    private static double num(Object o,String srg,String mcp)throws Exception{return ((Number)MyauTargetHud.field(o,srg,mcp)).doubleValue();}
    private static boolean is(Object o,String srg,String mcp)throws Exception{return (Boolean)MyauTargetHud.call(o,srg,mcp,MyauTargetHud.NONE);}
    private static boolean invisible(Object e)throws Exception{return is(e,"func_82150_aj","isInvisible");}
    private static boolean dead(Object e)throws Exception{return intField(e,"field_70725_aQ","deathTime")!=0;}
    // Where the entity is drawn this frame, relative to where the world is drawn from.
    private static double[] at(Object e,float pt,double vx,double vy,double vz)throws Exception{
        double x=num(e,"field_70165_t","posX"),y=num(e,"field_70163_u","posY"),z=num(e,"field_70161_v","posZ");
        double lx=num(e,"field_70142_S","lastTickPosX"),ly=num(e,"field_70137_T","lastTickPosY"),lz=num(e,"field_70136_U","lastTickPosZ");
        return new double[]{lx+(x-lx)*pt-vx,ly+(y-ly)*pt-vy,lz+(z-lz)*pt-vz,x,y,z};
    }
    // The bounding box grown by 0.1, moved to where the entity is drawn.
    private static double[] box(Object e,double[] p)throws Exception{
        Object bb=MyauTargetHud.call(e,"func_174813_aQ","getEntityBoundingBox",MyauTargetHud.NONE);
        return new double[]{num(bb,"field_72340_a","minX")-.1-p[3]+p[0],num(bb,"field_72338_b","minY")-.1-p[4]+p[1],num(bb,"field_72339_c","minZ")-.1-p[5]+p[2],
                            num(bb,"field_72336_d","maxX")+.1-p[3]+p[0],num(bb,"field_72337_e","maxY")+.1-p[4]+p[1],num(bb,"field_72334_f","maxZ")+.1-p[5]+p[2]};
    }

    // Raven's frustum check: is any of the box in view?
    private static final FloatBuffer modelView=ByteBuffer.allocateDirect(64).order(ByteOrder.nativeOrder()).asFloatBuffer(),
        projection=ByteBuffer.allocateDirect(64).order(ByteOrder.nativeOrder()).asFloatBuffer(),
        clear=ByteBuffer.allocateDirect(64).order(ByteOrder.nativeOrder()).asFloatBuffer();
    private static boolean visible(double[] b){
        int outside=63;
        for(int i=0;i<8;i++){
            double x=(i&1)==0?b[0]:b[3],y=(i&2)==0?b[1]:b[4],z=(i&4)==0?b[2]:b[5];
            double[] eye=new double[4],p=new double[4];
            for(int k=0;k<4;k++)eye[k]=modelView.get(k)*x+modelView.get(4+k)*y+modelView.get(8+k)*z+modelView.get(12+k);
            for(int k=0;k<4;k++)for(int j=0;j<4;j++)p[k]+=projection.get(j*4+k)*eye[j];
            int out=0;
            for(int k=0;k<3;k++){if(p[k]<-p[3])out|=1<<k;if(p[k]>p[3])out|=8<<k;}
            outside&=out;
        }
        return outside==0;
    }

    /** One frame, from Slinky's world pass. The arguments are where the world is drawn from. Null, or the error. */
    public static String render(Object mc,float pt,double vx,double vy,double vz){
        if(types==0&&(options&HEALTH_BAR)==0)return null;
        try{
            Object world=MyauTargetHud.field(mc,"field_71441_e","theWorld"),self=MyauTargetHud.field(mc,"field_71439_g","thePlayer");
            if(world==null||self==null)return null;
            Object[] others=playersWorld.get()==world?players:EMPTY;
            Object settings=MyauTargetHud.field(mc,"field_71474_y","gameSettings");
            boolean drawSelf=(options&SELF)!=0&&intField(settings,"field_74320_O","thirdPersonView")!=0&&!is(self,"func_70608_bn","isPlayerSleeping");
            GL11.glGetFloat(GL11.GL_MODELVIEW_MATRIX,modelView);
            GL11.glGetFloat(GL11.GL_PROJECTION_MATRIX,projection);
            MyauHud.resolve();
            if((types&OUTLINES)!=0){
                List<Object> outlined=new ArrayList<Object>();
                for(Object p:others)if(!dead(p)&&((options&SHOW_INVIS)!=0||!invisible(p)))outlined.add(p);
                if(drawSelf&&!dead(self)&&((options&SHOW_INVIS)!=0||!invisible(self)))outlined.add(self);
                outlines(mc,settings,outlined,pt,vx,vy,vz);
            }
            Object manager=MyauTargetHud.call(mc,"func_175598_ae","getRenderManager",MyauTargetHud.NONE);
            float viewYaw=(float)num(manager,"field_78735_i","playerViewY");
            for(Object p:others){
                if(dead(p)||(options&SHOW_INVIS)==0&&invisible(p))continue;
                double[] at=at(p,pt,vx,vy,vz);
                if(visible(box(p,at)))draw(mc,p,at,pt,viewYaw);
            }
            if(drawSelf)draw(mc,self,at(self,pt,vx,vy,vz),pt,viewYaw);
            return null;
        }catch(Throwable ex){
            return (ex instanceof InvocationTargetException&&ex.getCause()!=null?ex.getCause():ex).toString();
        }
    }

    // ---- boxes, 2D, ring and health bar (Render3D.entityBox) ----
    private static void draw(Object mc,Object e,double[] at,float pt,float viewYaw)throws Exception{
        if((options&HEALTH_BAR)==0&&(types&SHAPES)==0)return;
        int n=color(mc,e,pt);
        GL11.glPushAttrib(GL11.GL_ALL_ATTRIB_BITS&~GL11.GL_TEXTURE_BIT);
        GL11.glPushMatrix();
        try{
            noTextures();GL11.glDisable(GL11.GL_LIGHTING);GL11.glDisable(GL11.GL_CULL_FACE);GL11.glDisable(GL11.GL_ALPHA_TEST);
            GL11.glEnable(GL11.GL_BLEND);GL11.glBlendFunc(770,771);
            GL11.glDisable(GL11.GL_DEPTH_TEST);GL11.glDepthMask(false);
            if((options&HEALTH_BAR)!=0){GL11.glPushMatrix();healthBar(e,at,viewYaw);GL11.glPopMatrix();}
            if(has(FLAT)){GL11.glPushMatrix();flat(at,viewYaw,n);GL11.glPopMatrix();}
            if(has(RING))ring(at[0],at[1],at[2],.7,45,1.5f,n,n==0);
            if(has(BOX)||has(SHADED)){
                int c=n==0?rainbow(2,0):n;
                double[] b=box(e,at);
                if(has(SHADED)){   // one layer, as in Raven: the game draws its world-last pass with back faces culled
                    GL11.glEnable(GL11.GL_CULL_FACE);GL11.glCullFace(GL11.GL_BACK);GL11.glFrontFace(GL11.GL_CCW);
                    filled(b,c&0xffffff|94<<24);  // 0.37
                    GL11.glDisable(GL11.GL_CULL_FACE);
                }
                if(has(BOX)){color(c);GL11.glEnable(GL11.GL_LINE_SMOOTH);GL11.glLineWidth(2);outline(b);GL11.glDisable(GL11.GL_LINE_SMOOTH);}
            }
        }finally{
            GL11.glPopMatrix();
            GL11.glColor4f(1,1,1,1);
            GL11.glPopAttrib();
        }
    }
    // Plain colour: neither the texture nor the light map (unit 1) may tint it. Within glPushAttrib's enable bits.
    private static void noTextures(){
        int unit=GL11.glGetInteger(GL13.GL_ACTIVE_TEXTURE);
        GL13.glActiveTexture(GL13.GL_TEXTURE1);GL11.glDisable(GL11.GL_TEXTURE_2D);
        GL13.glActiveTexture(GL13.GL_TEXTURE0);GL11.glDisable(GL11.GL_TEXTURE_2D);
        GL13.glActiveTexture(unit);
    }
    private static void color(int argb){GL11.glColor4f((argb>>16&255)/255f,(argb>>8&255)/255f,(argb&255)/255f,(argb>>>24)/255f);}
    // RenderGlobal.drawSelectionBoundingBox: the bottom, the top, then the four edges between them.
    private static void outline(double[] b){
        for(int top=0;top<2;top++){
            double y=top==0?b[1]:b[4];
            GL11.glBegin(GL11.GL_LINE_STRIP);
            GL11.glVertex3d(b[0],y,b[2]);GL11.glVertex3d(b[3],y,b[2]);GL11.glVertex3d(b[3],y,b[5]);GL11.glVertex3d(b[0],y,b[5]);GL11.glVertex3d(b[0],y,b[2]);
            GL11.glEnd();
        }
        GL11.glBegin(GL11.GL_LINES);
        for(int i=0;i<4;i++){double x=i==1||i==2?b[3]:b[0],z=i>=2?b[5]:b[2];GL11.glVertex3d(x,b[1],z);GL11.glVertex3d(x,b[4],z);}
        GL11.glEnd();
    }
    private static void filled(double[] b,int argb){
        color(argb);
        double[] v={b[0],b[1],b[2],b[0],b[4],b[2],b[3],b[4],b[2],b[3],b[1],b[2], b[0],b[1],b[5],b[3],b[1],b[5],b[3],b[4],b[5],b[0],b[4],b[5],
                    b[0],b[1],b[2],b[0],b[1],b[5],b[0],b[4],b[5],b[0],b[4],b[2], b[3],b[1],b[2],b[3],b[4],b[2],b[3],b[4],b[5],b[3],b[1],b[5],
                    b[0],b[1],b[2],b[3],b[1],b[2],b[3],b[1],b[5],b[0],b[1],b[5], b[0],b[4],b[2],b[0],b[4],b[5],b[3],b[4],b[5],b[3],b[4],b[2]};
        GL11.glBegin(GL11.GL_QUADS);
        for(int i=0;i<v.length;i+=3)GL11.glVertex3d(v[i],v[i+1],v[i+2]);
        GL11.glEnd();
    }
    // Raven's "2D": a frame facing the camera, 0.03 blocks to the unit.
    private static void flat(double[] at,float viewYaw,int n){
        GL11.glTranslated(at[0],at[1]-.2,at[2]);
        GL11.glRotated(-viewYaw,0,1,0);
        GL11.glScalef(.03f,.03f,.03f);
        float f=.5f;
        rect(-20-f,75,20+f,75+f,FRAME);rect(-20-f,-1-f,20+f,-1,FRAME);rect(-20-f,-1,-20,75,FRAME);rect(20+f,-1,20,75,FRAME);
        f=1.5f;
        if(n==0){
            int top=rainbow(2,0),bottom=rainbow(2,1000);
            gradient(-20,-1+f,-20+f,75-f,top,bottom);gradient(20,-1+f,20-f,75-f,top,bottom);
            rect(-20,75,20,75-f,top);rect(-20,-1,20,-1+f,bottom);
        }else{
            rect(-20,75,20,75-f,n);rect(-20,-1,20,-1+f,n);rect(-20,-1+f,-20+f,75-f,n);rect(20,-1+f,20-f,75-f,n);
        }
    }
    private static void rect(float x1,float y1,float x2,float y2,int argb){
        color(argb);
        GL11.glBegin(GL11.GL_QUADS);
        GL11.glVertex2f(Math.max(x1,x2),Math.min(y1,y2));GL11.glVertex2f(Math.min(x1,x2),Math.min(y1,y2));
        GL11.glVertex2f(Math.min(x1,x2),Math.max(y1,y2));GL11.glVertex2f(Math.max(x1,x2),Math.max(y1,y2));
        GL11.glEnd();
    }
    // `top` at the upper edge, `bottom` at the lower one.
    private static void gradient(float x1,float y1,float x2,float y2,int top,int bottom){
        GL11.glShadeModel(GL11.GL_SMOOTH);
        GL11.glBegin(GL11.GL_QUADS);
        color(top);GL11.glVertex2f(Math.min(x1,x2),Math.max(y1,y2));GL11.glVertex2f(Math.max(x1,x2),Math.max(y1,y2));
        color(bottom);GL11.glVertex2f(Math.max(x1,x2),Math.min(y1,y2));GL11.glVertex2f(Math.min(x1,x2),Math.min(y1,y2));
        GL11.glEnd();
    }
    // A circle of lines at the feet. Rainbow: each segment its own colour, as Raven does it.
    private static void ring(double x,double y,double z,double radius,int segments,float width,int argb,boolean rainbow){
        GL11.glEnable(GL11.GL_LINE_SMOOTH);GL11.glLineWidth(width);
        if(!rainbow)color(argb);
        GL11.glBegin(GL11.GL_LINES);
        long offset=0,step=15000L/segments,half=step/2;
        for(int i=0;i<segments*2;i++){
            if(rainbow){
                if(i%2!=0){if(i==47)offset=half;offset+=step;}
                color(rainbow(2,offset)|0xff000000);
            }
            double a=Math.PI*2*i/segments+Math.toRadians(180);
            GL11.glVertex3d(x+Math.cos(a)*radius,y,z+Math.sin(a)*radius);
        }
        GL11.glEnd();
        GL11.glDisable(GL11.GL_LINE_SMOOTH);
    }
    private static void healthBar(Object e,double[] at,float viewYaw)throws Exception{
        GL11.glTranslated(at[0],at[1]-.1,at[2]);
        GL11.glRotated(-viewYaw,0,1,0);
        GL11.glScalef(.03f,.03f,.03f);
        double health=MyauTargetHud.number(e,"func_110143_aJ","getHealth")/MyauTargetHud.number(e,"func_110138_aP","getMaxHealth");
        if(health>1)health=1;
        boolean child=is(e,"func_70631_g_","isChild");
        float height=num(e,"field_70131_O","height")<1.1||child?40:70,filled=(float)(height*health);
        int x=child?16:21;
        rect(x,-1,x+4,height+1,FRAME);
        rect(x+1,filled,x+3,height,BAR_BACK);
        rect(x+1,0,x+3,filled,healthColor(health));
    }

    // ---- outlines (PlayerESPModule.renderShader, EspShaders, GlowShader) ----
    private static final String FILL_VERTEX="#version 120\nvarying float v_glint;\nvoid main(){mat4 m=gl_TextureMatrix[0];"
        +"float delta=abs(m[0][0]-1.0)+abs(m[0][1])+abs(m[1][0])+abs(m[1][1]-1.0)+abs(m[3][0])+abs(m[3][1]);"
        +"v_glint=step(0.001,delta);gl_TexCoord[0]=gl_MultiTexCoord0;gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;}";
    private static final String FILL="#version 120\nuniform sampler2D u_texture;uniform vec3 u_color;uniform float u_alpha_threshold;varying float v_glint;\n"
        +"void main(){if(v_glint>0.5)discard;float a=texture2D(u_texture,gl_TexCoord[0].st).a;if(a<=u_alpha_threshold)discard;gl_FragColor=vec4(u_color,1.0);}";
    // The outline: every pixel within `width` of a player in the mask, outside the player, takes the nearest one's
    // colour. Raven samples rings at 1 and 2 pixels; wider lines need every pixel between, so this grows the mask in
    // two passes, sideways into a spare buffer and then up and down onto the screen: 2 x (2w+1) reads, not (2w+1)^2.
    private static final String DILATE="#version 120\nuniform sampler2D u_texture,u_mask;uniform vec2 u_step;uniform float u_radius,u_alpha_threshold,u_cut;\n"
        +"void main(){vec2 uv=gl_TexCoord[0].st;if(u_cut>0.5&&texture2D(u_mask,uv).a>u_alpha_threshold)discard;\n"
        +"for(int i=0;i<="+MAX_WIDTH+";i++){float d=float(i);if(d>u_radius)break;"
        +"vec4 c=texture2D(u_texture,uv+u_step*d);if(c.a>u_alpha_threshold){gl_FragColor=vec4(c.rgb,1.0);return;}"
        +"c=texture2D(u_texture,uv-u_step*d);if(c.a>u_alpha_threshold){gl_FragColor=vec4(c.rgb,1.0);return;}}\n"
        +"discard;}";
    // Constant glow. Raven's glow blurs the mask, so a far player, a few pixels wide, blurs away to almost nothing.
    // This one fades with the distance to the nearest player pixel instead, the same for every size: the distance is
    // found in two passes (sideways into the spare buffer, its alpha holding how far; then up and down).
    private static final String NEAREST="#version 120\nuniform sampler2D u_texture;uniform vec2 u_step;uniform float u_radius,u_alpha_threshold;\n"
        +"void main(){vec2 uv=gl_TexCoord[0].st;\n"
        +"for(int i=0;i<="+MAX_GLOW+";i++){float d=float(i);if(d>u_radius)break;"
        +"vec4 c=texture2D(u_texture,uv+u_step*d);if(c.a>u_alpha_threshold){gl_FragColor=vec4(c.rgb,1.0-d/(u_radius+1.0));return;}"
        +"c=texture2D(u_texture,uv-u_step*d);if(c.a>u_alpha_threshold){gl_FragColor=vec4(c.rgb,1.0-d/(u_radius+1.0));return;}}\n"
        +"discard;}";
    private static final String GLOW="#version 120\nuniform sampler2D u_texture,u_mask;uniform vec2 u_step;uniform float u_radius,u_alpha_threshold,u_peak;\n"
        +"vec3 col=vec3(0.0);float best=0.0;\n"
        +"void near(vec4 c,float dy){if(c.a<=0.0)return;float dx=floor((1.0-c.a)*(u_radius+1.0)+0.5);float d2=dx*dx+dy*dy;if(d2<best){best=d2;col=c.rgb;}}\n"
        +"void main(){vec2 uv=gl_TexCoord[0].st;if(texture2D(u_mask,uv).a>u_alpha_threshold)discard;best=u_radius*u_radius+1.0;\n"
        +"for(int i=0;i<="+MAX_GLOW+";i++){float dy=float(i);if(dy>u_radius||dy*dy>=best)break;"
        +"near(texture2D(u_texture,uv+u_step*dy),dy);near(texture2D(u_texture,uv-u_step*dy),dy);}\n"
        +"float d=sqrt(best);if(d>u_radius)discard;float t=1.0-d/u_radius;gl_FragColor=vec4(col,u_peak*t*t);}";
    private static final String QUAD_VERTEX="#version 120\nvoid main(){gl_TexCoord[0]=gl_MultiTexCoord0;gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;}";
    private static int fill,outline,nearest,glow;
    private static boolean unsupported;

    private static boolean programs(){
        if(unsupported)return false;
        if(glow!=0)return true;
        try{
            fill=RavenTargetHud.program(FILL_VERTEX,FILL);
            outline=RavenTargetHud.program(QUAD_VERTEX,DILATE);
            nearest=RavenTargetHud.program(QUAD_VERTEX,NEAREST);
            glow=RavenTargetHud.program(QUAD_VERTEX,GLOW);
            return true;
        }catch(RuntimeException ex){
            releasePrograms();unsupported=true;
            System.err.println("[Slinky PlayerESP] Raven outlines unavailable: "+ex.getMessage());
            return false;
        }
    }
    static void releasePrograms(){
        if(fill!=0)GL20.glDeleteProgram(fill);
        for(int program:new int[]{outline,nearest,glow})if(program!=0)GL20.glDeleteProgram(program);
        fill=outline=nearest=glow=0;
    }
    private static Method alphaFunc,depthMask,activeTexture,lightingOn,lightingOff;
    private static void gl()throws Exception{
        if(lightingOff!=null)return;
        Class<?> state=MyauTargetHud.type("net.minecraft.client.renderer.GlStateManager");
        alphaFunc=MyauTargetHud.method(state,"func_179092_a","alphaFunc",int.class,float.class);
        depthMask=MyauTargetHud.method(state,"func_179132_a","depthMask",boolean.class);
        activeTexture=MyauTargetHud.method(state,"func_179138_g","setActiveTexture",int.class);
        lightingOn=MyauTargetHud.method(state,"func_179145_e","enableLighting");
        lightingOff=MyauTargetHud.method(state,"func_179140_f","disableLighting");
    }
    // GlStateManager keeps a copy of the state and skips calls that would not change it. Set both, as MyauHud.cap does.
    private static void lighting(boolean on)throws Exception{(on?lightingOn:lightingOff).invoke(null);if(on)GL11.glEnable(GL11.GL_LIGHTING);else GL11.glDisable(GL11.GL_LIGHTING);}
    private static void depthWrite(boolean on)throws Exception{depthMask.invoke(null,on);GL11.glDepthMask(on);}
    private static void alphaTest(int func,float ref)throws Exception{alphaFunc.invoke(null,func,ref);GL11.glAlphaFunc(func,ref);}
    private static void unit(int unit)throws Exception{activeTexture.invoke(null,unit);GL13.glActiveTexture(unit);}

    // Raven draws the players again into a mask with a flat colour, then outlines the mask on screen, with a bloom
    // around it for the glow types.
    private static void outlines(Object mc,Object settings,List<Object> list,float pt,double vx,double vy,double vz)throws Exception{
        List<Object> shown=new ArrayList<Object>();
        for(Object p:list)if(visible(box(p,at(p,pt,vx,vy,vz))))shown.add(p);
        if(shown.isEmpty()||!programs())return;
        gl();
        Object manager=MyauTargetHud.call(mc,"func_175598_ae","getRenderManager",MyauTargetHud.NONE);
        Method renderStatic=MyauTargetHud.method(manager.getClass(),"func_147936_a","renderEntityStatic",entityClass(shown.get(0)),float.class,boolean.class);
        Field hideGui=settings.getClass().getField(fieldName(settings,"field_74319_N","hideGUI"));

        // What the players' rendering and the mask change, to put back after.
        boolean[] caps=new boolean[MyauHud.CAPS.length];
        for(int i=0;i<caps.length;i++)caps[i]=GL11.glIsEnabled(MyauHud.CAPS[i]);
        boolean lit=GL11.glIsEnabled(GL11.GL_LIGHTING),writes=GL11.glGetBoolean(GL11.GL_DEPTH_WRITEMASK);
        int alphaFn=GL11.glGetInteger(GL11.GL_ALPHA_TEST_FUNC);float alphaRef=GL11.glGetFloat(GL11.GL_ALPHA_TEST_REF);
        int unitBefore=GL11.glGetInteger(GL13.GL_ACTIVE_TEXTURE);
        GL13.glActiveTexture(GL13.GL_TEXTURE1);boolean lightmap=GL11.glIsEnabled(GL11.GL_TEXTURE_2D);GL13.glActiveTexture(unitBefore);
        boolean shadow=(Boolean)MyauTargetHud.call(manager,"func_178627_a","isRenderShadow",MyauTargetHud.NONE);
        boolean hidden=hideGui.getBoolean(settings);
        int mode=GL11.glGetInteger(GL11.GL_MATRIX_MODE);
        GL11.glGetFloat(GL11.GL_COLOR_CLEAR_VALUE,clear);  // clearing the mask changes it

        float[] area=(types&(1<<LIGHT_GLOW|1<<HEAVY_GLOW))!=0&&(options&CONSTANT_GLOW)!=0?area(shown,pt,vx,vy,vz):null;
        int[] saved=RavenTargetHud.beginMask();
        if(saved==null)return;
        int texture=GL11.glGetInteger(GL11.GL_TEXTURE_BINDING_2D);
        try{
            MyauTargetHud.call(manager,"func_178633_a","setRenderShadow",new Class<?>[]{boolean.class},false);
            hideGui.setBoolean(settings,true);      // no name tags in the mask: Raven cancels them while it draws
            lighting(false);MyauHud.cap(0,false);MyauHud.cap(3,true);alphaTest(GL11.GL_GREATER,.001f);depthWrite(false);
            unit(GL13.GL_TEXTURE1);MyauHud.cap(1,false);unit(GL13.GL_TEXTURE0);MyauHud.cap(1,true);
            MyauHud.resetColor.invoke(null);MyauHud.setColor.invoke(null,1f,1f,1f,1f);
            for(Object p:shown){
                int n=color(mc,p,pt);
                if(n==0)n=rainbow(2,0);
                GL20.glUseProgram(fill);
                GL20.glUniform1i(GL20.glGetUniformLocation(fill,"u_texture"),0);
                GL20.glUniform3f(GL20.glGetUniformLocation(fill,"u_color"),(n>>16&255)/255f,(n>>8&255)/255f,(n&255)/255f);
                GL20.glUniform1f(GL20.glGetUniformLocation(fill,"u_alpha_threshold"),.001f);
                try{renderStatic.invoke(manager,p,pt,true);}finally{GL20.glUseProgram(0);}
            }
            texture=GL11.glGetInteger(GL11.GL_TEXTURE_BINDING_2D);
            RavenTargetHud.unbindMask(saved);

            // Onto the screen: a 1 x 1 view of the whole framebuffer.
            GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glPushMatrix();GL11.glLoadIdentity();GL11.glOrtho(0,1,1,0,-1,1);
            GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glPushMatrix();GL11.glLoadIdentity();
            GL11.glPushAttrib(GL11.GL_ALL_ATTRIB_BITS&~GL11.GL_TEXTURE_BIT);
            try{
                GL11.glDisable(GL11.GL_DEPTH_TEST);GL11.glDepthMask(false);GL11.glDisable(GL11.GL_LIGHTING);GL11.glDisable(GL11.GL_CULL_FACE);
                GL11.glEnable(GL11.GL_ALPHA_TEST);GL11.glAlphaFunc(GL11.GL_GREATER,0);
                GL11.glEnable(GL11.GL_BLEND);GL14.glBlendFuncSeparate(770,771,1,0);GL11.glColor4f(1,1,1,1);
                if(has(HEAVY_GLOW))glow(saved,heavyGlow,HEAVY_REACH,6.5f,area);
                if(has(LIGHT_GLOW))glow(saved,lightGlow,LIGHT_REACH,1.5f,area);
                GL11.glEnable(GL11.GL_TEXTURE_2D);
                GL20.glUseProgram(outline);
                GL20.glUniform1i(GL20.glGetUniformLocation(outline,"u_texture"),0);
                GL20.glUniform1i(GL20.glGetUniformLocation(outline,"u_mask"),16);
                GL20.glUniform1f(GL20.glGetUniformLocation(outline,"u_radius"),width);
                GL20.glUniform1f(GL20.glGetUniformLocation(outline,"u_alpha_threshold"),.1f);
                // sideways, into the spare buffer
                RavenTargetHud.bindOut();
                GL11.glDisable(GL11.GL_BLEND);
                GL20.glUniform2f(GL20.glGetUniformLocation(outline,"u_step"),1f/saved[2],0);
                GL20.glUniform1f(GL20.glGetUniformLocation(outline,"u_cut"),0);
                GL11.glBindTexture(GL11.GL_TEXTURE_2D,RavenTargetHud.maskTexture());
                RavenTargetHud.screenQuad();
                // up and down, onto the screen, but not over the players themselves
                RavenTargetHud.unbindMask(saved);
                GL11.glEnable(GL11.GL_BLEND);
                GL20.glUniform2f(GL20.glGetUniformLocation(outline,"u_step"),0,1f/saved[3]);
                GL20.glUniform1f(GL20.glGetUniformLocation(outline,"u_cut"),1);
                GL11.glBindTexture(GL11.GL_TEXTURE_2D,RavenTargetHud.outTexture());
                RavenTargetHud.screenQuad();
                GL20.glUseProgram(0);
            }finally{
                GL11.glPopAttrib();
                GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glPopMatrix();
                GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glPopMatrix();
            }
        }finally{
            GL20.glUseProgram(0);
            RavenTargetHud.endMask(saved,texture);
            GL11.glMatrixMode(mode);
            hideGui.setBoolean(settings,hidden);
            MyauTargetHud.call(manager,"func_178633_a","setRenderShadow",new Class<?>[]{boolean.class},shadow);
            GL11.glClearColor(clear.get(0),clear.get(1),clear.get(2),clear.get(3));
            unit(GL13.GL_TEXTURE1);MyauHud.cap(1,lightmap);unit(unitBefore);
            for(int i=0;i<caps.length;i++)MyauHud.cap(i,caps[i]);
            lighting(lit);depthWrite(writes);alphaTest(alphaFn,alphaRef);
            MyauHud.blendFunc.invoke(null,770,771);GL11.glBlendFunc(770,771);
            MyauHud.resetColor.invoke(null);MyauHud.setColor.invoke(null,1f,1f,1f,1f);
        }
    }
    // One glow, `reach` pixels out. Raven's blur grows with its strength; Constant glow fades with the distance.
    private static void glow(int[] s,int reach,int ravenReach,float ravenBlur,float[] area){
        if((options&CONSTANT_GLOW)==0){RavenTargetHud.glowMask(s,ravenBlur*reach/ravenReach);return;}
        int[] wide=pixels(area,s,2*reach),near=pixels(area,s,reach);
        if(wide!=null&&(wide[2]<=0||wide[3]<=0))return;   // all of them off screen
        GL20.glUseProgram(nearest);
        GL20.glUniform1i(GL20.glGetUniformLocation(nearest,"u_texture"),0);
        GL20.glUniform2f(GL20.glGetUniformLocation(nearest,"u_step"),1f/s[2],0);
        GL20.glUniform1f(GL20.glGetUniformLocation(nearest,"u_radius"),reach);
        GL20.glUniform1f(GL20.glGetUniformLocation(nearest,"u_alpha_threshold"),.1f);
        // Only around the players: the second pass reads up to `reach` above and below what it draws.
        if(wide!=null){GL11.glEnable(GL11.GL_SCISSOR_TEST);GL11.glScissor(wide[0],wide[1],wide[2],wide[3]);}
        RavenTargetHud.bindOut();
        GL11.glDisable(GL11.GL_BLEND);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D,RavenTargetHud.maskTexture());
        RavenTargetHud.screenQuad();
        RavenTargetHud.unbindMask(s);
        GL20.glUseProgram(glow);
        GL20.glUniform1i(GL20.glGetUniformLocation(glow,"u_texture"),0);
        GL20.glUniform1i(GL20.glGetUniformLocation(glow,"u_mask"),16);
        GL20.glUniform2f(GL20.glGetUniformLocation(glow,"u_step"),0,1f/s[3]);
        GL20.glUniform1f(GL20.glGetUniformLocation(glow,"u_radius"),reach);
        GL20.glUniform1f(GL20.glGetUniformLocation(glow,"u_alpha_threshold"),.1f);
        GL20.glUniform1f(GL20.glGetUniformLocation(glow,"u_peak"),.35f);   // about Raven's, next to the player
        if(near!=null)GL11.glScissor(s[0]+near[0],s[1]+near[1],near[2],near[3]);
        GL11.glEnable(GL11.GL_BLEND);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D,RavenTargetHud.outTexture());
        RavenTargetHud.screenQuad();
        GL11.glDisable(GL11.GL_SCISSOR_TEST);
        GL20.glUseProgram(0);
    }
    // Where the players are on screen, -1 to 1, with room for what they hold. Null: one is behind the camera.
    private static float[] area(List<Object> shown,float pt,double vx,double vy,double vz)throws Exception{
        float[] r={1,1,-1,-1};
        for(Object e:shown){
            double[] b=box(e,at(e,pt,vx,vy,vz));
            b[0]-=.6;b[2]-=.6;b[3]+=.6;b[5]+=.6;b[1]-=.2;b[4]+=.3;
            for(int i=0;i<8;i++){
                double x=(i&1)==0?b[0]:b[3],y=(i&2)==0?b[1]:b[4],z=(i&4)==0?b[2]:b[5];
                double[] eye=new double[4],p=new double[4];
                for(int k=0;k<4;k++)eye[k]=modelView.get(k)*x+modelView.get(4+k)*y+modelView.get(8+k)*z+modelView.get(12+k);
                for(int k=0;k<4;k++)for(int j=0;j<4;j++)p[k]+=projection.get(j*4+k)*eye[j];
                if(p[3]<=.05)return null;
                float nx=(float)(p[0]/p[3]),ny=(float)(p[1]/p[3]);
                r[0]=Math.min(r[0],nx);r[1]=Math.min(r[1],ny);r[2]=Math.max(r[2],nx);r[3]=Math.max(r[3],ny);
            }
        }
        return r;
    }
    // That area in the viewport's pixels, `grow` wider each way: x, y, width, height. Null: all of it.
    private static int[] pixels(float[] area,int[] s,int grow){
        if(area==null)return null;
        int x0=Math.max(0,(int)Math.floor((area[0]*.5+.5)*s[2])-grow),y0=Math.max(0,(int)Math.floor((area[1]*.5+.5)*s[3])-grow);
        int x1=Math.min(s[2],(int)Math.ceil((area[2]*.5+.5)*s[2])+grow),y1=Math.min(s[3],(int)Math.ceil((area[3]*.5+.5)*s[3])+grow);
        return new int[]{x0,y0,Math.max(0,x1-x0),Math.max(0,y1-y0)};
    }
    // Entity, the root of every entity's classes. Its name differs between Forge, vanilla and OneClient's Fabric.
    private static Class<?> entityClass(Object e){
        Class<?> c=e.getClass();
        while(c.getSuperclass()!=null&&c.getSuperclass()!=Object.class)c=c.getSuperclass();
        return c;
    }
    // The name a public field has here, as MyauTargetHud.field finds it.
    private static String fieldName(Object o,String srg,String mcp){
        for(String name:new String[]{srg,mcp,srg.replace("field_","f_"),MyauMappings.memberName(srg)})
            try{o.getClass().getField(name);return name;}catch(NoSuchFieldException ignored){}
        return srg;
    }
}

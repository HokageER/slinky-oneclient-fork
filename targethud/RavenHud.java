// Raven B4's module list, ported from OpenB4 (https://github.com/zyq2012zyq/OpenB4-UI-ScriptFix, commit 6f27edc):
// module/HudModule.java, module/Module.java (display name and toggle times), gui/HudPositionEditor.java and util/Theme.java.
package local.slinky.targethud;

import java.lang.reflect.*;
import java.util.*;
import org.lwjgl.input.Mouse;
import org.lwjgl.opengl.*;

public final class RavenHud {
    private static final int ALIGN_RIGHT=1,ALPHABETICAL=2,ANIMATE=4,BACKGROUND=8,LOWERCASE=16,INFO=32,EDIT=64;
    private static final int NO_OUTLINE=0,FULL=1,LEFT=2,BOTTOM_LEFT=3,RIGHT=4,BOTTOM_RIGHT=5;
    private static final int RAINBOW=1,NOT_DRAGGED=Integer.MIN_VALUE,LIMIT_X=2000,LIMIT_Y=1200;
    private static final int FONT=9,LINE=FONT+1;
    private static final float DURATION=135,SLIDE=12;
    private static final double THEME_OFFSET=0.5;

    private static final class Row {
        final String name;String info="",text;float width;boolean on;long since;      // since: when it was switched on or off
        Row(String name){this.name=name;}
        // 1 shown, down to 0.1 and then 0 when gone.
        float visibility(long now){
            float t=(options&ANIMATE)==0?1:Math.min(1,(now-since)/DURATION);
            return on?t<1?.1f+.9f*t:1:t<1?1-.9f*t:0;
        }
        // A switch halfway through an animation continues from where it is.
        void turn(boolean next,long now){
            float seen=Math.max(0,Math.min(1,(visibility(now)-.1f)/.9f));
            on=next;since=now-(long)((next?seen:1-seen)*DURATION);
        }
    }
    private static int options,outline=LEFT,theme,posX=5,posY=70;
    private static float scale=1;
    private static boolean listed;
    private static long measured;
    private static final Map<String,Row> known=new LinkedHashMap<String,Row>();
    private static List<Row> order=new ArrayList<Row>();
    private static boolean dragging;
    private static int dragX,dragY,draggedTo=NOT_DRAGGED;

    /** x and y: distance of the list from the left (or right, when aligned there) and top edge. */
    public static void configure(int flags,int outlineIndex,int themeIndex,int x,int y,float size){
        options=flags;outline=outlineIndex;theme=themeIndex;posX=x;posY=y;scale=size;measured=0;
    }
    /** The list is no longer drawn: the next one appears without animations. */
    public static void clear(){known.clear();order.clear();listed=false;dragging=false;measured=0;}
    /** Enabled modules as "name\ninfo\n" pairs. */
    public static void modules(String list){
        long now=System.currentTimeMillis();
        String[] parts=list.split("\n",-1);
        Set<String> names=new HashSet<String>();
        for(int i=0;i+1<parts.length;i+=2){
            names.add(parts[i]);
            Row row=known.get(parts[i]);
            if(row==null)known.put(parts[i],row=new Row(parts[i]));
            row.info=parts[i+1];
            if(row.on)continue;
            if(listed)row.turn(true,now);else row.on=true;
        }
        for(Row row:known.values())if(row.on&&!names.contains(row.name))row.turn(false,now);
        listed=true;measured=0;
    }
    /** The position chosen by dragging since the last call (x in the high half, y in the low half). */
    public static int dragged(){int result=draggedTo;draggedTo=NOT_DRAGGED;return result;}

    /** Draws one frame. Returns null, or the error text when it failed. */
    public static String render(Object mc){
        try{
            if(MyauTargetHud.field(mc,"field_71439_g","thePlayer")==null||MyauTargetHud.field(mc,"field_71441_e","theWorld")==null)return null;
            MyauHud.resolve();
            Object settings=MyauTargetHud.field(mc,"field_71474_y","gameSettings"),screen=MyauTargetHud.field(mc,"field_71462_r","currentScreen");
            boolean chat=screen!=null&&MyauHud.chatScreen.isInstance(screen),editing=chat&&(options&EDIT)!=0;
            if(!editing)dragging=false;
            if((Boolean)MyauTargetHud.field(settings,"field_74330_P","showDebugInfo")||screen!=null&&!chat)return null;
            Object font=MyauTargetHud.field(mc,"field_71466_p","fontRendererObj"),res=MyauHud.resolution.newInstance(mc);
            double w=((Number)MyauTargetHud.call(res,"func_78327_c","getScaledWidth_double",MyauTargetHud.NONE)).doubleValue();
            double h=((Number)MyauTargetHud.call(res,"func_78324_d","getScaledHeight_double",MyauTargetHud.NONE)).doubleValue();
            int scaledW=((Number)MyauTargetHud.call(res,"func_78326_a","getScaledWidth",MyauTargetHud.NONE)).intValue();
            int scaledH=((Number)MyauTargetHud.call(res,"func_78328_b","getScaledHeight",MyauTargetHud.NONE)).intValue();

            long now=System.currentTimeMillis();
            measure(font,now);
            List<Row> rows=new ArrayList<Row>();
            for(Row row:order)if(row.visibility(now)>.1f)rows.add(row);
            if(editing){
                if(rows.isEmpty())rows=example(font);
                drag(rows,scaledW,w,h);
            }
            if(rows.isEmpty())return null;

            boolean[] before=new boolean[MyauHud.CAPS.length];
            for(int i=0;i<before.length;i++)before[i]=GL11.glIsEnabled(MyauHud.CAPS[i]);
            boolean lighting=GL11.glIsEnabled(GL11.GL_LIGHTING);
            int mode=GL11.glGetInteger(GL11.GL_MATRIX_MODE);
            GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glPushMatrix();GL11.glLoadIdentity();GL11.glOrtho(0,w,h,0,1000,3000);
            GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glPushMatrix();GL11.glLoadIdentity();GL11.glTranslatef(0,0,-2000);
            try{
                if(lighting)GL11.glDisable(GL11.GL_LIGHTING);
                for(int i=0;i<before.length;i++)MyauHud.cap(i,i==0);                    // blend only
                MyauHud.blendFunc.invoke(null,770,771);GL11.glBlendFunc(770,771);
                draw(font,rows,scaledW,now);
                if(editing){textured(true);RavenTargetHud.hint(font,scaledW/2-84,scaledH/2-20);}
            }finally{
                GL11.glMatrixMode(GL11.GL_MODELVIEW);GL11.glPopMatrix();
                GL11.glMatrixMode(GL11.GL_PROJECTION);GL11.glPopMatrix();
                GL11.glMatrixMode(mode);
                if(lighting)GL11.glEnable(GL11.GL_LIGHTING);
                for(int i=0;i<before.length;i++)MyauHud.cap(i,before[i]);
                MyauHud.resetColor.invoke(null);MyauHud.setColor.invoke(null,1f,1f,1f,1f);
            }
            return null;
        }catch(Throwable ex){
            return (ex instanceof InvocationTargetException&&ex.getCause()!=null?ex.getCause():ex).toString();
        }
    }
    // Texts, widths and order, refreshed once per game tick like Raven's.
    private static void measure(Object font,long now)throws Exception{
        if(measured!=0&&now-measured<50)return;
        measured=now;
        for(Iterator<Row> it=known.values().iterator();it.hasNext();)if(it.next().visibility(now)<=0)it.remove();
        for(Row row:known.values())text(font,row);
        order=new ArrayList<Row>(known.values());
        final boolean alphabetical=(options&ALPHABETICAL)!=0;
        Collections.sort(order,new Comparator<Row>(){public int compare(Row a,Row b){
            return alphabetical?a.name.compareTo(b.name):Float.compare(b.width,a.width);}});
    }
    private static void text(Object font,Row row)throws Exception{
        String text=(options&INFO)!=0&&!row.info.isEmpty()?row.name+"\u00a77 "+row.info:row.name;
        row.text=(options&LOWERCASE)!=0?text.toLowerCase(Locale.ROOT):text;
        row.width=MyauTargetHud.width(font,row.text);
    }
    private static List<Row> example(Object font)throws Exception{
        List<Row> rows=new ArrayList<Row>();
        for(String name:new String[]{"This is an","example","HUD"}){Row row=new Row(name);row.on=true;text(font,row);rows.add(row);}
        return rows;
    }
    private static void drag(List<Row> rows,int scaledW,double w,double h){
        if(!Mouse.isCreated()||!Mouse.isButtonDown(0)){dragging=false;return;}
        boolean right=(options&ALIGN_RIGHT)!=0;
        int mx=(int)(Mouse.getX()*w/Math.max(1,Display.getWidth())),my=(int)(h-Mouse.getY()*h/Math.max(1,Display.getHeight()))-1;
        int fromEdge=right?scaledW-mx:mx;
        if(dragging){
            posX=Math.max(0,Math.min(LIMIT_X,fromEdge-dragX));posY=Math.max(0,Math.min(LIMIT_Y,my-dragY));
            draggedTo=posX<<16|posY;
            return;
        }
        float widest=0;
        for(Row row:rows)widest=Math.max(widest,row.width);
        if(fromEdge>posX-3&&fromEdge<posX+widest*scale+3&&my>posY-2&&my<posY+rows.size()*LINE*scale+2){
            dragging=true;dragX=fromEdge-posX;dragY=my-posY;
        }
    }

    // ---- drawing ----
    private static boolean textures;
    private static void textured(boolean on)throws Exception{
        if(textures==on)return;
        textures=on;MyauHud.cap(1,on);MyauHud.cap(3,on);        // texture and alpha test, for the font
        MyauHud.resetColor.invoke(null);
    }
    private static void rect(float x1,float y1,float x2,float y2,int argb){
        GL11.glColor4f((argb>>16&255)/255f,(argb>>8&255)/255f,(argb&255)/255f,(argb>>>24)/255f);
        GL11.glBegin(GL11.GL_QUADS);
        GL11.glVertex2f(x1,y1);GL11.glVertex2f(x1,y2);GL11.glVertex2f(x2,y2);GL11.glVertex2f(x2,y1);GL11.glEnd();
    }
    private static void draw(Object font,List<Row> rows,int scaledW,long now)throws Exception{
        textures=false;
        boolean right=(options&ALIGN_RIGHT)!=0,animate=(options&ANIMATE)!=0;
        float x0=(right?scaledW-posX:posX)/scale,y=posY/scale,offset=0,lastWidth=0;
        for(int i=0;i<rows.size();i++){
            Row row=rows.get(i);
            float seen=row.visibility(now),shown=(seen-.1f)/.9f,height=animate?LINE*shown:LINE;
            int color=RavenTargetHud.alpha(RavenTargetHud.themeColor(theme,offset),(int)(seen*255)&255);
            offset-=theme==RAINBOW?240*THEME_OFFSET:THEME_OFFSET;
            float w=row.width,x=right?x0-w:x0,top=y+(height-FONT)/2;
            GL11.glPushMatrix();
            try{
                GL11.glScalef(scale,scale,1);
                GL11.glTranslatef((right?SLIDE:-SLIDE)*(1-shown)/scale,0,0);
                textured(false);
                int back=((int)(26+shown*64)&255)<<24;
                if((options&BACKGROUND)!=0)
                    rect(x-1-(outline==LEFT||outline==BOTTOM_LEFT||outline==FULL?.5f:0),top-1,
                         x+w+(outline==RIGHT||outline==BOTTOM_RIGHT||outline==FULL?.5f:0),top+FONT,back);
                if(outline!=NO_OUTLINE)outline(i,i==rows.size()-1,right,x,top,w,lastWidth,color,back);
                textured(true);
                MyauTargetHud.text(font,row.text,x,top,color,true);
            }finally{GL11.glPopMatrix();}
            y+=height;
            lastWidth=w;
        }
    }
    // The line beside a row, the step to a row of another width, and the ends.
    private static void outline(int index,boolean last,boolean alignRight,float x,float top,float w,float lastWidth,int color,int back){
        boolean full=outline==FULL,left=full||outline==LEFT||outline==BOTTOM_LEFT,right=full||outline==RIGHT||outline==BOTTOM_RIGHT;
        boolean bare=(options&BACKGROUND)==0;
        float bottom=top+FONT,x2=x+w;
        if(left)rect(x-2.5f,top-1,x-1.5f,bottom,color);
        if(right)rect(x2+.5f,top-1,x2+1.5f,bottom,color);
        if(bare&&right)rect(x2+1.5f,top-1,x2+2,bottom,back);
        if(bare&&left)rect(x-1.5f,top-1,x-1,bottom,back);
        if(full&&index==0)rect(x-2.5f,top-2,x2+1.5f,top-1,color);
        else if(index>0&&alignRight&&left)rect(x-2.5f-(lastWidth-w),top-1,x-2.5f,top,color);
        else if(index>0&&!alignRight&&right)rect(x2+1.5f,top-1,x2+1.5f+(lastWidth-w),top,color);
        if(!last)return;
        if(full)rect(x-2.5f,bottom,x2+1.5f,bottom+1,color);
        else if(outline==BOTTOM_LEFT)rect(x-2.5f,bottom,x2,bottom+1,color);
        else if(outline==BOTTOM_RIGHT)rect(x-1,bottom,x2+1.5f,bottom+1,color);
    }
}

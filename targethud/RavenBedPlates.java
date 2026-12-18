// Raven B4's bed plates: the "Covering blocks" panel, box and beam of its BedESP module. Ported from OpenB4
// (https://github.com/zyq2012zyq/OpenB4-UI-ScriptFix, commit 6f27edc): module/render/BedESPModule.java and
// util/{BlockUtils,Render3D,RenderUtils,Theme}.java.
package local.slinky.targethud;

import java.lang.ref.WeakReference;
import java.lang.reflect.*;
import java.nio.*;
import java.util.*;
import org.lwjgl.opengl.GL11;

public final class RavenBedPlates {
    private static final int BOX=1,FULL_BLOCK=2,BEAM=4,FIRST_ONLY=8,TOOLS=16;
    private static final int BED=26,FROST=8;
    private static final int EXPOSED=0xff80ef7e,BACK=0x5a000000;
    private static final long FADE=250;

    // A bed by its foot; dx/dz lead to its head.
    private static final class Bed {
        final int x,y,z,dx,dz;
        List<Object> covering=Collections.emptyList();      // item stacks, top layer first
        boolean exposed;
        long broken;                                        // when it was destroyed, or 0
        Bed(int x,int y,int z,int facing){
            this.x=x;this.y=y;this.z=z;
            dx=facing==1?-1:facing==3?1:0;dz=facing==0?1:facing==2?-1:0;
        }
        boolean at(Bed other){return x==other.x&&y==other.y&&z==other.z;}
        // The order Raven scans in: from the top down, then along x and z.
        boolean before(Bed other){return y!=other.y?y>other.y:x!=other.x?x<other.x:z<other.z;}
    }

    private static final List<Bed> beds=new ArrayList<Bed>();
    private static WeakReference<Object> lastWorld=new WeakReference<Object>(null);
    private static int options,theme,range=80;
    private static float scale=1;
    private static double playerX,playerY,playerZ;

    // Minecraft members, looked up once.
    private static Method chunkAt,sections,data,stateAt,stateId,blockById,damageDropped,itemFromBlock,itemById;
    private static Constructor<?> blockPos,itemStack;
    private static Object world;                            // only set while tick() runs
    private static final Map<Integer,Object> stacks=new HashMap<Integer,Object>();

    private static void resolve()throws Exception{
        if(itemStack!=null)return;
        Class<?> block=MyauTargetHud.type("net.minecraft.block.Block"),state=MyauTargetHud.type("net.minecraft.block.state.IBlockState"),
            pos=MyauTargetHud.type("net.minecraft.util.BlockPos"),worlds=MyauTargetHud.type("net.minecraft.world.World"),
            item=MyauTargetHud.type("net.minecraft.item.Item");
        chunkAt=MyauTargetHud.method(worlds,"func_72964_e","getChunkFromChunkCoords",int.class,int.class);
        stateAt=MyauTargetHud.method(worlds,"func_180495_p","getBlockState",pos);
        sections=MyauTargetHud.method(MyauTargetHud.type("net.minecraft.world.chunk.Chunk"),"func_76587_i","getBlockStorageArray");
        data=MyauTargetHud.method(MyauTargetHud.type("net.minecraft.world.chunk.storage.ExtendedBlockStorage"),"func_177487_g","getData");
        stateId=MyauTargetHud.method(block,"func_176210_f","getStateId",state);
        blockById=MyauTargetHud.method(block,"func_149729_e","getBlockById",int.class);
        damageDropped=MyauTargetHud.method(block,"func_180651_a","damageDropped",state);
        itemFromBlock=MyauTargetHud.method(item,"func_150898_a","getItemFromBlock",block);
        itemById=MyauTargetHud.method(item,"func_150899_d","getItemById",int.class);
        blockPos=pos.getConstructor(int.class,int.class,int.class);
        itemStack=MyauTargetHud.type("net.minecraft.item.ItemStack").getConstructor(item,int.class,int.class);
    }

    public static void clear(){beds.clear();chunks=null;best=null;nextScan=0;lastWorld.clear();}

    /** One game tick: looks for beds and updates what covers them. Returns null, or the error text when it failed. */
    public static String tick(Object mc,int flags,int themeIndex,int reach,float rate,float size){
        options=flags;theme=themeIndex;range=reach;scale=size;
        try{
            Object player=MyauTargetHud.field(mc,"field_71439_g","thePlayer");
            world=MyauTargetHud.field(mc,"field_71441_e","theWorld");
            if(player==null||world==null){clear();return null;}
            if(lastWorld.get()!=world){clear();lastWorld=new WeakReference<Object>(world);}
            resolve();
            playerX=((Number)MyauTargetHud.field(player,"field_70165_t","posX")).doubleValue();
            playerY=((Number)MyauTargetHud.field(player,"field_70163_u","posY")).doubleValue();
            playerZ=((Number)MyauTargetHud.field(player,"field_70161_v","posZ")).doubleValue();
            long now=System.currentTimeMillis();
            for(Iterator<Bed> it=beds.iterator();it.hasNext();){
                Bed bed=it.next();
                if(bed.broken!=0){if(now-bed.broken>=FADE)it.remove();}
                else if(id(bed.x,bed.y,bed.z)!=BED)bed.broken=now;
                else if(!inRange(bed))it.remove();
                else cover(bed);
            }
            scan(now,(long)(rate*1000)-10);
            return null;
        }catch(Throwable ex){return reason(ex);}
        finally{world=null;}
    }
    private static String reason(Throwable ex){
        return (ex instanceof InvocationTargetException&&ex.getCause()!=null?ex.getCause():ex).toString();
    }

    // ---- finding beds ----
    // A scan covers the chunks in range over a few ticks. It reads their block arrays directly, where an entry is
    // block id << 4 | metadata. The foot of a bed has metadata 0-3, its direction.
    private static final int SPREAD=8;                      // most ticks a scan may take
    private static int[] chunks;                            // x and z of each chunk of the running scan
    private static int nextChunk,perTick;
    private static long nextScan;
    private static Bed best;                                // "Only render first bed": first in Raven's order so far

    private static void scan(long now,long interval)throws Exception{
        if(chunks==null){
            if(now<nextScan)return;
            nextScan=now+interval;
            int px=floor(playerX),pz=floor(playerZ),x1=px-range>>4,x2=px+range>>4,z1=pz-range>>4,z2=pz+range>>4,n=0;
            chunks=new int[(x2-x1+1)*(z2-z1+1)*2];
            for(int x=x1;x<=x2;x++)for(int z=z1;z<=z2;z++){chunks[n++]=x;chunks[n++]=z;}
            nextChunk=0;best=null;
            int ticks=(int)Math.max(1,Math.min(SPREAD,interval/50));
            perTick=(n/2+ticks-1)/ticks;
        }
        for(int i=0;i<perTick&&nextChunk<chunks.length;i++,nextChunk+=2)scan(chunks[nextChunk],chunks[nextChunk+1]);
        if(nextChunk<chunks.length)return;
        chunks=null;
        if((options&FIRST_ONLY)==0||best==null||id(best.x,best.y,best.z)!=BED)return;
        Bed first=best;
        for(Iterator<Bed> it=beds.iterator();it.hasNext();){
            Bed bed=it.next();
            if(bed.broken!=0)continue;
            if(bed.at(best))first=null;else it.remove();
        }
        if(first!=null)add(first);
    }
    private static void scan(int cx,int cz)throws Exception{
        Object[] storage=(Object[])sections.invoke(chunkAt.invoke(world,cx,cz));
        int bottom=Math.max(0,floor(playerY)-range>>4),top=Math.min(storage.length-1,floor(playerY)+range>>4);
        for(int s=top;s>=bottom;s--){
            if(storage[s]==null)continue;
            char[] blocks=(char[])data.invoke(storage[s]);
            for(int i=0;i<blocks.length;i++){
                if(blocks[i]>>3!=BED<<1)continue;           // another block, or a head
                Bed bed=new Bed(cx*16+(i&15),s*16+(i>>8),cz*16+(i>>4&15),blocks[i]&3);
                if(!inRange(bed))continue;
                if((options&FIRST_ONLY)!=0){if(best==null||bed.before(best))best=bed;}
                else if(!known(bed))add(bed);
            }
        }
    }
    private static boolean known(Bed bed){
        for(Bed other:beds)if(other.broken==0&&other.at(bed))return true;
        return false;
    }
    private static void add(Bed bed)throws Exception{cover(bed);beds.add(bed);}
    private static int floor(double d){return (int)Math.floor(d);}
    private static boolean inRange(Bed bed){
        double x=playerX-.5-bed.x,y=playerY-.5-bed.y,z=playerZ-.5-bed.z,limit=range*range+2;
        return x*x+y*y+z*z<=limit||(x-bed.dx)*(x-bed.dx)+y*y+(z-bed.dz)*(z-bed.dz)<=limit;
    }

    // ---- what covers a bed ----
    private static Object state(int x,int y,int z)throws Exception{return stateAt.invoke(world,blockPos.newInstance(x,y,z));}
    private static int id(int x,int y,int z)throws Exception{return (Integer)stateId.invoke(null,state(x,y,z))&4095;}

    // Up to four layers above the foot, or above the head when the foot is open. Each kind of block once.
    private static void cover(Bed bed)throws Exception{
        int x=bed.x,y=bed.y+1,z=bed.z;
        if(id(x,y,z)!=0)bed.exposed=exposed(bed.x,bed.y,bed.z)||exposed(bed.x+bed.dx,bed.y,bed.z+bed.dz);
        else{x+=bed.dx;z+=bed.dz;bed.exposed=true;}
        Set<Integer> seen=new HashSet<Integer>();
        List<Object> items=new ArrayList<Object>();
        for(int i=0;i<4;i++){
            Object state=state(x,y+i,z);
            int block=(Integer)stateId.invoke(null,state)&4095;
            if(block==0)break;
            if(seen.contains(block))continue;
            Object stack=(options&TOOLS)!=0?tool(block):stack(block,state);
            if(stack!=null){seen.add(block);items.add(0,stack);}
        }
        bed.covering=items;
    }
    private static Object stack(int id,Object state)throws Exception{
        Object block=blockById.invoke(null,id),item=itemFromBlock.invoke(null,block);
        return item==null?null:cached(id<<4|(Integer)damageDropped.invoke(block,state)&15,item);
    }
    private static Object tool(int block)throws Exception{
        int id;
        switch(block){
            case 35:id=359;break;                           // wool: shears
            case 5:case 17:case 162:id=258;break;           // planks, logs: iron axe
            case 121:case 159:case 172:id=257;break;        // end stone, clay: iron pickaxe
            case 49:id=278;break;                           // obsidian: diamond pickaxe
            default:return null;
        }
        return cached(id<<4,itemById.invoke(null,id));
    }
    private static Object cached(int key,Object item)throws Exception{
        Object stack=stacks.get(key);
        if(stack==null)stacks.put(key,stack=itemStack.newInstance(item,1,key&15));
        return stack;
    }
    // Can this half of the bed be reached: is there air, a liquid or a block that leaves gaps next to it?
    private static final Set<Integer> OPEN=new HashSet<Integer>(Arrays.asList(
        0,8,9,10,11,51,65,101,130,116,144,145,132,106,140,  // air, liquids, fire, ladder, iron bars, ender chest, enchanting table, skull, anvil, tripwire, vine, flower pot
        54,146,64,71,193,194,195,196,197,96,167,            // chests, doors, trapdoors
        85,113,188,189,190,191,192,107,183,184,185,186,187,139,     // fences, fence gates, walls
        53,67,108,109,114,128,134,135,136,156,163,164,180,203)),    // stairs
        SLABS=new HashSet<Integer>(Arrays.asList(43,44,125,126,181,182,204,205));
    private static boolean exposed(int x,int y,int z)throws Exception{
        boolean bed=id(x,y,z)==BED;
        for(int i=0;i<6;i++){                               // down, up, then the sides
            int block=id(x+(i==4?-1:i==5?1:0),y+(i==0?-1:i==1?1:0),z+(i==2?-1:i==3?1:0));
            if(OPEN.contains(block)||i!=1&&SLABS.contains(block)||i>=2&&(block==120||!bed&&block==BED))return true;
        }
        return false;
    }

    // ---- drawing ----
    private static final FloatBuffer modelView=ByteBuffer.allocateDirect(64).order(ByteOrder.nativeOrder()).asFloatBuffer(),
        projection=ByteBuffer.allocateDirect(64).order(ByteOrder.nativeOrder()).asFloatBuffer();

    /** One frame, with the world's matrices set. The arguments are where the world is drawn from. */
    public static String render(Object mc,double viewX,double viewY,double viewZ){
        if(beds.isEmpty())return null;
        try{
            Object player=MyauTargetHud.field(mc,"field_71439_g","thePlayer");
            if(player==null||MyauTargetHud.field(mc,"field_71441_e","theWorld")!=lastWorld.get())return null;
            GL11.glGetFloat(GL11.GL_MODELVIEW_MATRIX,modelView);
            GL11.glGetFloat(GL11.GL_PROJECTION_MATRIX,projection);
            Object settings=MyauTargetHud.field(mc,"field_71474_y","gameSettings");
            double[] eye=eye(settings,player);
            double size=zoomed(mc,settings)?scale*2:scale;
            long now=System.currentTimeMillis();
            for(int pass=0;pass<2;pass++)for(Bed bed:beds){ // destroyed beds last
                if(bed.broken!=0!=(pass==1))continue;
                float age=bed.broken==0?0:(now-bed.broken)/(float)FADE;
                if(age<1)draw(mc,bed,bed.broken==0?-1:(float)(.95-Math.max(0,age)*.95),size,eye,viewX,viewY,viewZ);
            }
            return null;
        }catch(Throwable ex){return reason(ex);}
    }
    // The camera, relative to where the world is drawn from.
    private static double[] eye(Object settings,Object player)throws Exception{
        if((Integer)MyauTargetHud.field(settings,"field_74320_O","thirdPersonView")==0)
            return new double[]{0,MyauTargetHud.number(player,"func_70047_e","getEyeHeight"),0};
        double[] eye=new double[3];
        for(int i=0;i<3;i++)for(int k=0;k<3;k++)eye[i]-=modelView.get(i*4+k)*modelView.get(12+k);
        return eye;
    }
    // Raven doubles the plate while OptiFine's zoom key is held. This works with any zoom: the view is far narrower than
    // the chosen field of view. Drawing a bow narrows it less.
    private static boolean zoomed(Object mc,Object settings)throws Exception{
        if(MyauTargetHud.field(mc,"field_71462_r","currentScreen")!=null)return false;
        double fov=((Number)MyauTargetHud.field(settings,"field_74334_X","fovSetting")).doubleValue();
        return projection.get(5)*Math.tan(Math.toRadians(fov)/2)>1.8;
    }
    // Clip coordinates of a point relative to where the world is drawn from.
    private static double[] clip(double x,double y,double z){
        double[] eye=new double[4],out=new double[4];
        for(int i=0;i<4;i++)eye[i]=modelView.get(i)*x+modelView.get(4+i)*y+modelView.get(8+i)*z+modelView.get(12+i);
        for(int i=0;i<4;i++)for(int k=0;k<4;k++)out[i]+=projection.get(k*4+i)*eye[k];
        return out;
    }
    private static boolean visible(double x1,double y1,double z1,double x2,double y2,double z2){
        int outside=63;
        for(int i=0;i<8;i++){
            double[] p=clip((i&1)==0?x1:x2,(i&2)==0?y1:y2,(i&4)==0?z1:z2);
            int out=0;
            for(int k=0;k<3;k++){if(p[k]<-p[3])out|=1<<k;if(p[k]>p[3])out|=8<<k;}
            outside&=out;
        }
        return outside==0;
    }

    private static void draw(Object mc,Bed bed,float fade,double size,double[] eye,double viewX,double viewY,double viewZ)throws Exception{
        double x1=Math.min(bed.x,bed.x+bed.dx)-viewX,y1=bed.y-viewY,z1=Math.min(bed.z,bed.z+bed.dz)-viewZ;
        double x2=x1+1+Math.abs(bed.dx),y2=y1+((options&FULL_BLOCK)!=0?1:.5625),z2=z1+1+Math.abs(bed.dz);
        double x=(x1+x2)/2,z=(z1+z2)/2;
        if((options&BEAM)!=0)RavenTargetHud.beam((float)x,(float)y1,(float)z,75,.1f,
            RavenTargetHud.alpha(RavenTargetHud.themeColor(FROST),Math.round((fade<0?1:fade)*.3f*255)));
        if(!visible(x1,y1,z1,x2,y2,z2))return;
        if((options&BOX)!=0)RavenTargetHud.box((float)x1,(float)y1,(float)z1,(float)x2,(float)y2,(float)z2,
            RavenTargetHud.alpha(RavenTargetHud.themeColor(theme),Math.round((fade<0?.42f:fade)*255)));
        if(bed.covering.isEmpty())return;

        if(fade>=0){                                        // pops up, then shrinks away
            double t=fade/.95;
            size=t>.55?size*1.3*(1+.3*Math.sin((t-.55)*Math.PI/.3)):1.3*Math.exp(-5*(1-t));
        }
        double y=y1+1,dx=eye[0]-x,dy=eye[1]-y,dz=eye[2]-z,distance=dx*dx+dy*dy+dz*dz;
        if(distance<81)size=Math.max(size*(9/Math.sqrt(distance)),size);
        double[] p=clip(x,y,z);
        if(p[3]==0||(p[2]/p[3]+1)/2>=1.0003684)return;      // behind the camera
        plate(mc,bed,(p[0]/p[3]+1)/2,(1-p[1]/p[3])/2,(float)size);
    }
    // x and y: the middle of the plate's lower edge as a fraction of the screen.
    private static void plate(Object mc,Bed bed,double x,double y,float size)throws Exception{
        MyauHud.resolve();
        Object res=MyauHud.resolution.newInstance(mc);
        double w=((Number)MyauTargetHud.call(res,"func_78327_c","getScaledWidth_double",MyauTargetHud.NONE)).doubleValue();
        double h=((Number)MyauTargetHud.call(res,"func_78324_d","getScaledHeight_double",MyauTargetHud.NONE)).doubleValue();
        int n=bed.covering.size();
        float left=(float)(x*w/size)-8*n,top=(float)((y*h-8)/size);

        boolean[] before=new boolean[MyauHud.CAPS.length];
        for(int i=0;i<before.length;i++)before[i]=GL11.glIsEnabled(MyauHud.CAPS[i]);
        boolean smooth=GL11.glIsEnabled(GL11.GL_LINE_SMOOTH);
        int matrix=GL11.glGetInteger(GL11.GL_MATRIX_MODE),depthFunc=GL11.glGetInteger(GL11.GL_DEPTH_FUNC);
        RavenClickGui.matrixMode(GL11.GL_PROJECTION);RavenClickGui.push();RavenClickGui.identity();RavenClickGui.ortho(w,h);
        RavenClickGui.matrixMode(GL11.GL_MODELVIEW);RavenClickGui.push();RavenClickGui.identity();GL11.glTranslatef(0,0,-2000);
        int depth=GL11.glGetInteger(GL11.GL_MODELVIEW_STACK_DEPTH);
        try{
            RavenClickGui.scale(size,size,size);
            GL11.glPushAttrib(GL11.GL_ALL_ATTRIB_BITS&~GL11.GL_TEXTURE_BIT);
            try{
                GL11.glDisable(GL11.GL_DEPTH_TEST);GL11.glDisable(GL11.GL_CULL_FACE);GL11.glDisable(GL11.GL_ALPHA_TEST);
                GL11.glDisable(GL11.GL_TEXTURE_2D);GL11.glEnable(GL11.GL_BLEND);GL11.glBlendFunc(770,771);
                int border=bed.exposed&&bed.broken==0?EXPOSED:BACK;
                RavenTargetHud.border(left-1.5f,top-1.5f,left+16*n+1.5f,top+17.5f,8,BACK,border,border);
            }finally{GL11.glPopAttrib();}
            GL11.glDisable(GL11.GL_LINE_SMOOTH);
            for(int i=0;i<MyauHud.CAPS.length;i++)MyauHud.cap(i,true);
            MyauHud.blendFunc.invoke(null,770,771);GL11.glBlendFunc(770,771);
            MyauHud.resetColor.invoke(null);MyauHud.setColor.invoke(null,1f,1f,1f,1f);
            GL11.glDepthFunc(GL11.GL_ALWAYS);               // over the world, faces in the order they come
            for(Object stack:bed.covering){RavenClickGui.item(mc,stack,left,top,1);left+=16;}
        }finally{
            GL11.glDepthFunc(depthFunc);
            RavenClickGui.lighting(false);GL11.glDisable(GL11.GL_LIGHTING);
            RavenClickGui.matrixMode(GL11.GL_MODELVIEW);RavenClickGui.unwind(depth);RavenClickGui.pop();
            RavenClickGui.matrixMode(GL11.GL_PROJECTION);RavenClickGui.pop();
            RavenClickGui.matrixMode(matrix);
            if(smooth)GL11.glEnable(GL11.GL_LINE_SMOOTH);
            for(int i=0;i<before.length;i++)MyauHud.cap(i,before[i]);
            MyauHud.blendFunc.invoke(null,770,771);GL11.glBlendFunc(770,771);       // what Slinky's 3D pass starts with
            MyauHud.resetColor.invoke(null);MyauHud.setColor.invoke(null,1f,1f,1f,1f);
        }
    }
}

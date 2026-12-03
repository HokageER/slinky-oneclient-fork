package local.slinky.view;
import org.objectweb.asm.*;
import org.objectweb.asm.tree.*;

/** Hooks are pure Java: disabling either option immediately restores its original method. */
public final class ViewOptions {
    private static volatile int flags;
    public static void configure(int value){flags=value;}
    public static boolean hideBoss(){return (flags&1)!=0;}
    public static boolean lockFov(){return (flags&2)!=0;}
    public static byte[] transform(byte[] bytes,int kind){
        ClassNode node=new ClassNode();new ClassReader(bytes).accept(node,0);int changed=0;
        for(Object value:node.methods){
            MethodNode method=(MethodNode)value;
            boolean matches=kind==2
                ? method.desc.equals("()F")&&(method.name.equals("func_175156_o")||method.name.equals("getFovModifier")||method.name.equals("o"))
                : method.desc.equals("()V")&&(method.name.equals("func_73828_d")||method.name.equals("renderBossHealth")||method.name.equals("j"));
            if(!matches)continue;
            for(AbstractInsnNode i:method.instructions.toArray())if(i instanceof MethodInsnNode&&((MethodInsnNode)i).owner.equals("local/slinky/view/ViewOptions"))return bytes;
            LabelNode original=new LabelNode();InsnList hook=new InsnList();
            hook.add(new MethodInsnNode(Opcodes.INVOKESTATIC,"local/slinky/view/ViewOptions",kind==2?"lockFov":"hideBoss","()Z",false));
            hook.add(new JumpInsnNode(Opcodes.IFEQ,original));
            if(kind==2)hook.add(new InsnNode(Opcodes.FCONST_1));
            hook.add(new InsnNode(kind==2?Opcodes.FRETURN:Opcodes.RETURN));
            hook.add(original);hook.add(new FrameNode(Opcodes.F_SAME,0,null,0,null));
            method.instructions.insert(hook);changed++;
        }
        if(changed!=1)throw new IllegalStateException("View hook not uniquely identified: "+node.name+", kind="+kind+", matches="+changed);
        ClassWriter writer=new ClassWriter(ClassWriter.COMPUTE_MAXS);node.accept(writer);return writer.toByteArray();
    }
}

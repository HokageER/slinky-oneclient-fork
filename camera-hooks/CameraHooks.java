package local.slinky.camera;
import org.objectweb.asm.*;import org.objectweb.asm.tree.*;
public final class CameraHooks {
 public static byte[] transform(byte[] bytes,String name){
  ClassNode cls=new ClassNode();new ClassReader(bytes).accept(cls,0);int count=0;
  for(MethodNode method:cls.methods){
   if(!method.name.equals(name)||!method.desc.equals("(FJ)V"))continue;
   for(AbstractInsnNode insn:method.instructions.toArray())if(insn instanceof MethodInsnNode){MethodInsnNode call=(MethodInsnNode)insn;if(call.owner.equals("SlinkyHooks13")&&call.name.equals("isDisplayActivePreRender"))return bytes;}
   InsnList pre=new InsnList();pre.add(new MethodInsnNode(Opcodes.INVOKESTATIC,"SlinkyHooks13","isDisplayActivePreRender","()Z",false));pre.add(new InsnNode(Opcodes.POP));method.instructions.insert(pre);count++;
  }
  if(count!=1)throw new IllegalStateException("Camera frame entry not uniquely identified: "+cls.name+"."+name+", matches="+count);
  ClassWriter out=new ClassWriter(ClassWriter.COMPUTE_MAXS);cls.accept(out);return out.toByteArray();
 }
}

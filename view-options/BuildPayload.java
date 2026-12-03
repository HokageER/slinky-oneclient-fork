import java.nio.file.*;
import java.util.*;
import java.util.jar.*;
import java.io.*;
import org.objectweb.asm.*;
import org.objectweb.asm.commons.*;

/** Relocate and embed ASM so the injected client does not depend on a launcher's ASM version. */
public final class BuildPayload {
    public static void main(String[] args)throws Exception{
        Map<String,byte[]> classes=new TreeMap<>();
        Remapper rename=new Remapper(){
            public String map(String name){return name.startsWith("org/objectweb/asm/")?"local/slinky/view/asm/"+name.substring(18):name;}
            public Object mapValue(Object value){
                if(value instanceof String){String text=(String)value;
                    if(text.startsWith("org.objectweb.asm."))return "local.slinky.view.asm."+text.substring(18);
                    if(text.startsWith("org/objectweb/asm/"))return "local/slinky/view/asm/"+text.substring(18);
                }
                return super.mapValue(value);
            }
        };
        try(JarFile jar=new JarFile(args[0])){
            Enumeration<JarEntry> entries=jar.entries();
            while(entries.hasMoreElements()){
                JarEntry entry=entries.nextElement();String name=entry.getName();
                if(!name.endsWith(".class")||!name.startsWith("org/objectweb/asm/")||name.contains("/analysis/")||name.contains("/commons/")||name.contains("/util/")||name.contains("/xml/"))continue;
                ByteArrayOutputStream out=new ByteArrayOutputStream();try(InputStream in=jar.getInputStream(entry)){byte[] b=new byte[8192];int n;while((n=in.read(b))!=-1)out.write(b,0,n);}
                ClassWriter writer=new ClassWriter(0);new ClassReader(out.toByteArray()).accept(new RemappingClassAdapter(writer,rename),ClassReader.EXPAND_FRAMES);
                byte[] bytes=writer.toByteArray();classes.put(new ClassReader(bytes).getClassName(),bytes);
            }
        }
        ClassWriter helper=new ClassWriter(0);new ClassReader(Files.readAllBytes(Paths.get(args[1]))).accept(new RemappingClassAdapter(helper,rename),ClassReader.EXPAND_FRAMES);
        classes.put(new ClassReader(helper.toByteArray()).getClassName(),helper.toByteArray());
        List<String> ordered=new ArrayList<>();Set<String> pending=new TreeSet<>(classes.keySet());
        while(!pending.isEmpty()){
            boolean progress=false;
            for(String name:new ArrayList<>(pending)){
                ClassReader reader=new ClassReader(classes.get(name));boolean ready=!pending.contains(reader.getSuperName());
                for(String iface:reader.getInterfaces())if(pending.contains(iface))ready=false;
                if(ready){ordered.add(name);pending.remove(name);progress=true;}
            }
            if(!progress)throw new IllegalStateException("Class inheritance dependency cycle");
        }
        StringBuilder output=new StringBuilder();int index=0;
        for(String name:ordered){output.append("static const unsigned char view_class_").append(index++).append("[] = {");for(byte b:classes.get(name))output.append(b&255).append(',');output.append("};\n");}
        output.append("static const struct { const char *name; const unsigned char *bytes; unsigned length; } view_classes[] = {\n");index=0;
        for(String name:ordered){output.append("{\"").append(name).append("\",view_class_").append(index).append(",sizeof view_class_").append(index++).append("},\n");}
        output.append("};\n");Files.write(Paths.get(args[2]),output.toString().getBytes("UTF-8"));
        if(args.length>3){
            Path directory=Paths.get(args[3]);Files.createDirectories(directory);
            Files.write(directory.resolve("load-order.txt"),ordered,java.nio.charset.StandardCharsets.UTF_8);
            for(String name:ordered){Path file=directory.resolve(name+".class");Files.createDirectories(file.getParent());Files.write(file,classes.get(name));}
        }
        System.out.println("Embedded isolated view hooks and "+(ordered.size()-1)+" private ASM classes.");
    }
}

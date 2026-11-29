package dev.xclipse.gpulab;

import java.util.*;
import java.util.regex.*;
final class ScheduleLab {
 private static final Pattern INST=Pattern.compile("^\\s*(\\w+)\\s*(.*?)\\s*//\\s*([0-9a-fA-F]+):\\s*([0-9a-fA-F]{8})(?:\\s+[0-9a-fA-F]{8})*\\s*$");
 private static final Pattern REG=Pattern.compile("(?<![\\w.])([sv])(?:\\[(\\d+):(\\d+)\\]|(\\d+))(?:\\.[lh])?(?!\\w)");
 private static final Pattern DELAY=Pattern.compile("instid([01])\\(([^)]+)\\)|instskip\\(([^)]+)\\)");
 private static final Pattern SINGLE=Pattern.compile("(supr[012]|skip[01])\\s*:\\s*(\\d+)");
 static int[] delay(int word){return new int[]{word&15,(word>>>4)&7,(word>>>7)&15,(word>>>11)&31};}
 static int[] single(int word){return new int[]{word&15,(word>>>4)&7,(word>>>7)&7,(word>>>10)&7,(word>>>13)&7};}
 static int delayId(String s){
  if(s.equals("NO_DEP"))return 0;
  if(s.matches("VALU_DEP_[1-4]"))return s.charAt(s.length()-1)-'0';
  if(s.matches("SALU_CYCLE_[1-3]"))return 8+s.charAt(s.length()-1)-'0';
  return -1; // Only names observed in the reference corpus are assigned.
 }
 static int skip(String s){if(s.equals("NEXT"))return 1;if(s.matches("SKIP_[1-6]"))return 1+s.charAt(s.length()-1)-'0';return -1;}
 static String verifyDelay(int word,String operands){
  if((word>>>16)!=0xbf87)return "PREFIX_MISMATCH";
  int[] b=delay(word),expected={0,0,0};boolean unknown=false;int found=0;
  Matcher m=DELAY.matcher(operands);while(m.find()){
   int k=m.group(3)!=null?1:Integer.parseInt(m.group(1))*2;
   int v=m.group(3)!=null?skip(m.group(3)):delayId(m.group(2));
   if(v<0)unknown=true;else expected[k]=v;found++;
  }
  if(found==0||unknown||b[3]!=0)return "UNMAPPED";
  return b[0]==expected[0]&&b[1]==expected[1]&&b[2]==expected[2]?"MATCH":"MISMATCH";
 }
 static String verifySingle(int word,String operands){
  if((word>>>16)!=0xbf8b)return "PREFIX_MISMATCH";
  int[] b=single(word),e=new int[5];int found=0;
  Matcher m=SINGLE.matcher(operands);while(m.find()){
   String k=m.group(1);int i=k.startsWith("supr")?2*(k.charAt(4)-'0'):2*(k.charAt(4)-'0')+1;
   e[i]=Integer.parseInt(m.group(2));found++;
  }
  return found==0?"UNMAPPED":Arrays.equals(b,e)?"MATCH":"MISMATCH";
 }
 private static Set<String> regs(String s){
  Set<String> r=new TreeSet<>();Matcher m=REG.matcher(s);
  while(m.find()){
   int a=Integer.parseInt(m.group(4)!=null?m.group(4):m.group(2));
   int b=m.group(4)!=null?a:Integer.parseInt(m.group(3));
   if(a<0||b<a||b>255||b-a>32)continue;
   for(int j=a;j<=b;j++)r.add(m.group(1)+j);
  }return r;
 }
 private static boolean alu(String op){
  // Explicit destination, no implicit carry/EXEC effects assumed.
  return op.matches("[vs]_(?:fma(?:_hp)?(?:_mix(?:lo|hi)?)?_(?:f16|f32)|pk_fma_f16|add_(?:f16|f32|u32)|mul_(?:f16|f32|lo_u32)|cvt_\\w+|mov_b32|and_b32|lshlrev_b32|min_u32|lshl_add_u32)");
 }
 static String summarize(String... reports){
  StringBuilder o=new StringBuilder("[MGFX2 scheduling and explicit dependency evidence]\n");
  o.append("Fields are fitted to observed Samsung words, not an architectural specification. Whole-register overlap is conservative for .l/.h. Only explicit allowlisted ALU operands within uninterrupted straight-line regions; no CFG, implicit registers, memory hazards or cycle claims.\n");
  int total=0,match=0,unknown=0,mismatch=0,edges=0,shaders=0;
  Map<String,Integer> encodings=new TreeMap<>();
  for(String raw:reports){
   if(raw==null||raw.isEmpty())continue;
   String label="?",wave="?";boolean amd=false;
   Map<String,String> writers=new HashMap<>();Map<String,Integer> writeIndex=new HashMap<>();int index=0;
   // Match one line at a time; avoid counting duplicate KHR executable text.
   for(String line:raw.split("\\r?\\n")){
    String t=line.trim();
    if(t.startsWith("[TEST] ")){label=t;amd=false;writers.clear();writeIndex.clear();index=0;wave="?";continue;}
    if(t.equals("[AMD driver disassembly]")){if(!amd)shaders++;amd=true;continue;}
    if(!amd)continue;
    if(t.startsWith("AMD statistics")||t.startsWith("Executable ")||t.startsWith("IR ")||t.startsWith("HPRB_ROWS")||t.startsWith("HPB_CONFIG")||t.startsWith("HPE_ROWS")||t.startsWith("HPR_ROWS")||t.startsWith("PASS")||t.startsWith("FAIL")){amd=false;continue;}
    if(t.startsWith("wave_size("))wave=t;
    if(t.matches("label_\\w+:")){writers.clear();writeIndex.clear();continue;}
    Matcher m=INST.matcher(line);if(!m.matches())continue;
    String op=m.group(1),args=m.group(2),pc=m.group(3),hex=m.group(4);int word=(int)Long.parseLong(hex,16);
    if(op.equals("s_delay_alu")||op.equals("s_singleuse_vdst")){
     boolean d=op.equals("s_delay_alu");String verdict=d?verifyDelay(word,args):verifySingle(word,args);int[] fields=d?delay(word):single(word);
     total++;if(verdict.equals("MATCH"))match++;else if(verdict.equals("UNMAPPED"))unknown++;else mismatch++;
     String key=op+"|"+hex+"|"+Arrays.toString(fields)+"|"+verdict;encodings.merge(key,1,Integer::sum);
     continue;
    }
    if(op.equals("s_round_mode")||op.equals("s_denorm_mode"))continue;
    if(!alu(op)||!args.contains(",")){writers.clear();writeIndex.clear();index++;continue;}
    int comma=args.indexOf(',');Set<String> dst=regs(args.substring(0,comma)),src=regs(args.substring(comma+1));
    if(dst.isEmpty()){writers.clear();writeIndex.clear();index++;continue;}
    for(String r:src)if(writers.containsKey(r)){
     edges++;if(edges<=400)o.append("SCHED_EDGE|").append(label).append("|").append(wave).append("|").append(r).append("|producer=").append(writers.get(r)).append("|consumer=").append(pc).append(":").append(op).append("|intervening_alu_or_other=").append(index-writeIndex.get(r)-1).append('\n');
    }
    // Partial-register destinations do not establish full-register producer identity.
    if(args.substring(0,comma).matches(".*\\.[lh].*")){for(String r:dst){writers.remove(r);writeIndex.remove(r);}}
    else for(String r:dst){writers.put(r,pc+":"+op);writeIndex.put(r,index);}
    index++;
   }
  }
  for(Map.Entry<String,Integer> e:encodings.entrySet())o.append("SCHED_ENCODING|").append(e.getKey()).append("|count=").append(e.getValue()).append('\n');
  o.append("SCHED_SUMMARY|shaders=").append(shaders).append("|words=").append(total).append("|match=").append(match).append("|unmapped=").append(unknown).append("|mismatch=").append(mismatch).append("|explicit_edges=").append(edges).append("|edge_rows_exported=").append(Math.min(edges,400)).append('\n');
  return o.toString();
 }
}

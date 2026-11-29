package dev.xclipse.gpulab;
public class ScheduleLabTest {
 static void check(boolean b){if(!b)throw new AssertionError();}
 public static void main(String[] args){
  check(ScheduleLab.verifyDelay(0xbf87052a,"instid0(SALU_CYCLE_2) | instskip(SKIP_1) | instid1(SALU_CYCLE_2)").equals("MATCH"));
  check(ScheduleLab.verifyDelay(0xbf870091,"instid0(VALU_DEP_1) | instskip(NEXT) | instid1(VALU_DEP_1)").equals("MATCH"));
  check(ScheduleLab.verifyDelay(0xbf870001,"instid0(VALU_DEP_2)").equals("MISMATCH"));
  check(ScheduleLab.verifyDelay(0xbf870005,"instid0(UNKNOWN)").equals("UNMAPPED"));
  check(ScheduleLab.verifySingle(0xbf8be38f,"{ supr0: 15, supr1: 7, supr2: 7 }").equals("MATCH"));
  check(ScheduleLab.verifySingle(0xbf8b08b1,"{ supr0: 1, skip0: 3, supr1: 1, skip1: 2 }").equals("MATCH"));
  String s="[TEST] synthetic | \n[AMD driver disassembly]\nwave_size(64)\n v_add_f32 v1, v2, v3 // 0000: 00000000\n s_delay_alu instid0(VALU_DEP_1) // 0004: BF870001\n v_mul_f32 v4, v1, v2 // 0008: 00000000\nlabel_000C:\n v_mul_f32 v5, v4, v2 // 000C: 00000000\nAMD statistics VGPR=4\nIR disassembly text=1 bytes=50\n s_delay_alu instid0(VALU_DEP_1) // 0004: BF870001\n";
  String r=ScheduleLab.summarize(s);check(r.contains("words=1|match=1|unmapped=0|mismatch=0|explicit_edges=1"));check(r.contains("producer=0000:v_add_f32|consumer=0008:v_mul_f32"));
  check(ScheduleLab.summarize("").contains("words=0"));
 }
}

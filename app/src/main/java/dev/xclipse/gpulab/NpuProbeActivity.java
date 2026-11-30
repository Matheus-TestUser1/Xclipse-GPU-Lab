package dev.xclipse.gpulab;

import android.app.Activity;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.widget.TextView;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.concurrent.atomic.AtomicBoolean;

/** Isolated NNAPI process with a checkpoint and a bounded UI wait. */
public class NpuProbeActivity extends Activity {
 private final AtomicBoolean finished = new AtomicBoolean();
 private final Handler handler = new Handler(Looper.getMainLooper());
 private File checkpoint;
 private final Runnable deadline = () -> stopWithPartial("TIMEOUT_STOP: processo NNAPI encerrado apos 90 segundos.");
 @Override public void onCreate(Bundle state) {
  super.onCreate(state);
  TextView text = new TextView(this);
  text.setText("Verificando NPU / DSP...\nO resultado sera salvo em Relatorios. Voltar interrompe o processo de teste.");
  text.setPadding(32,48,32,32);setContentView(text);
  checkpoint = new File(getFilesDir(),"npu-progress.txt");
  try { Files.write(checkpoint.toPath(),"NPU / DSP: iniciando consulta.\n".getBytes(StandardCharsets.UTF_8)); }
  catch(Exception e) { setResult(RESULT_CANCELED);finish();return; }
  boolean inventory = "inventory".equals(getIntent().getStringExtra("name"));
  handler.postDelayed(deadline,90000);
  new Thread(() -> {
   String report;
   try { report = Native.readNpu(inventory,checkpoint.getAbsolutePath()); }
   catch(Throwable e) { report = partial()+"\nPROBE_RESULT=ERROR "+e+"\n"; }
   final String result = report;
   handler.post(() -> {
    if(!finished.compareAndSet(false,true))return;
    handler.removeCallbacks(deadline);writeResult(result);finish();
   });
  },"npu-access-probe").start();
 }
 private String partial() {
  try { return new String(Files.readAllBytes(checkpoint.toPath()),StandardCharsets.UTF_8); }
  catch(Exception e) { return "Checkpoint indisponivel: "+e; }
 }
 private void writeResult(String report) {
  try { Files.write(new File(getFilesDir(),"native-report.txt").toPath(),report.getBytes(StandardCharsets.UTF_8));setResult(RESULT_OK); }
  catch(Exception e) { setResult(RESULT_CANCELED); }
 }
 private void stopWithPartial(String reason) {
  if(!finished.compareAndSet(false,true))return;
  handler.removeCallbacks(deadline);writeResult(partial()+"\n"+reason+"\nNao retentar automaticamente.\n");
  finish();android.os.Process.killProcess(android.os.Process.myPid());
 }
 @Override public void onBackPressed() { stopWithPartial("CANCELLED_STOP: teste interrompido pelo usuario."); }
 @Override protected void onDestroy() { handler.removeCallbacks(deadline);super.onDestroy(); }
}

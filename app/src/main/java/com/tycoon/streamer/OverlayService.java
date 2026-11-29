package com.tycoon.streamer;
import android.app.*;import android.content.*;import android.graphics.*;import android.graphics.drawable.*;
import android.os.*;import android.util.*;import android.view.*;import android.webkit.*;import android.widget.*;import java.io.*;
public class OverlayService extends Service{
 WindowManager wm;View bar,menu;WebView web;
 WindowManager.LayoutParams blp,mlp;int sy,sr;boolean moved,suppressed,wasOn;
 String WEB;
 public void onCreate(){super.onCreate();WEB=getFilesDir()+"/web";
  wm=(WindowManager)getSystemService(WINDOW_SERVICE);startForeground(1,nf());mkbar();addSafe(0);watch();}
 Notification nf(){
  NotificationManager nm=(NotificationManager)getSystemService(NOTIFICATION_SERVICE);
  nm.createNotificationChannel(new NotificationChannel("t","TycoOn",NotificationManager.IMPORTANCE_MIN));
  return new Notification.Builder(this,"t").setContentTitle("TycoOn Streamer")
   .setContentText("waiting for game").setSmallIcon(android.R.drawable.ic_menu_view).build();}

 String sh(String c){
  try{java.lang.Process p=Runtime.getRuntime().exec(new String[]{"sh","-c",c});
   BufferedReader r=new BufferedReader(new InputStreamReader(p.getInputStream()));
   StringBuilder b=new StringBuilder();String l;while((l=r.readLine())!=null)b.append(l).append('\n');
   p.waitFor();return b.toString();}catch(Exception e){return "";}}

 boolean procCheck(){
  try{File[] ps=new File("/proc").listFiles();if(ps==null)return false;
   for(File d:ps){String n=d.getName();if(n.isEmpty()||!Character.isDigit(n.charAt(0)))continue;
    try{BufferedReader r=new BufferedReader(new FileReader("/proc/"+n+"/cmdline"));
     String l=r.readLine();r.close();
     if(l!=null&&l.contains("com.dts.freefire"))return true;}catch(Exception e){}}}
  catch(Exception e){}
  return false;}

 boolean gameOn(){
  boolean seen=false;String last=null;
  try{
   long now=System.currentTimeMillis();
   android.app.usage.UsageStatsManager u=
    (android.app.usage.UsageStatsManager)getSystemService(USAGE_STATS_SERVICE);
   if(u!=null){
    android.app.usage.UsageEvents ev=u.queryEvents(now-8000,now);
    android.app.usage.UsageEvents.Event e=new android.app.usage.UsageEvents.Event();
    while(ev.hasNextEvent()){ev.getNextEvent(e);
     if(e.getEventType()==android.app.usage.UsageEvents.Event.ACTIVITY_RESUMED
      ||e.getEventType()==android.app.usage.UsageEvents.Event.MOVE_TO_FOREGROUND){
      seen=true;last=e.getPackageName();}}
   }
  }catch(Exception ex){}
  if(seen&&last!=null)return last.contains("com.dts.freefire");
  if(procCheck())return true;
  return true;}

 void watch(){
  new Handler(Looper.getMainLooper()).post(new Runnable(){public void run(){
   new Thread(()->{boolean g=gameOn();
    new Handler(Looper.getMainLooper()).post(()->{
     if(g){if(!wasOn)suppressed=false;wasOn=true;if(bar!=null&&bar.getParent()==null)addSafe(0);}
     else{wasOn=false;if(menu!=null)close();
      if(bar!=null&&bar.getParent()!=null)try{wm.removeView(bar);}catch(Exception e){}}});}).start();
   new Handler(Looper.getMainLooper()).postDelayed(this,2500);}});}

 void mkbar(){
  LinearLayout l=new LinearLayout(this);l.setGravity(Gravity.CENTER);
  GradientDrawable g=new GradientDrawable();g.setCornerRadius(90);g.setColor(0xE6140F11);g.setStroke(3,0xFFFF4A2F);
  l.setBackground(g);l.setPadding(32,18,32,18);l.setElevation(12);
  TextView t=new TextView(this);t.setText("T");t.setTextColor(0xFFFF9A3D);t.setTextSize(15);t.setTypeface(null,Typeface.BOLD);
  l.addView(t);
  blp=new WindowManager.LayoutParams(-2,-2,WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
   WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE|WindowManager.LayoutParams.FLAG_SECURE,PixelFormat.TRANSLUCENT);
  blp.gravity=Gravity.BOTTOM|Gravity.START;blp.x=24;blp.y=240;bar=l;
  l.setOnTouchListener((v,e)->{switch(e.getAction()){
   case MotionEvent.ACTION_DOWN:sy=blp.y;sr=(int)e.getRawY();moved=false;return true;
   case MotionEvent.ACTION_MOVE:if(Math.abs((int)e.getRawY()-sr)>14)moved=true;
    blp.y=sy+(sr-(int)e.getRawY());wm.updateViewLayout(bar,blp);return true;
   case MotionEvent.ACTION_UP:if(!moved){if(suppressed)suppressed=false;toggle();}return true;}return false;});}
 void addSafe(final int n){try{if(bar==null)mkbar();if(bar.getParent()==null)wm.addView(bar,blp);}
  catch(Exception e){if(n==0){try{Runtime.getRuntime().exec(new String[]{"am","start","-n","com.tycoon.streamer/.MainActivity"});}catch(Exception x){}}
  if(n<12)new Handler(Looper.getMainLooper()).postDelayed(()->addSafe(n+1),1500);}}
 void toggle(){if(menu!=null)close();else{if(!suppressed)open();else suppressed=false;}}
 void close(){try{if(menu!=null)wm.removeView(menu);}catch(Exception e){}menu=null;web=null;}
 void loadMenu(){
  File f=new File(WEB,"menu.html");
  if(!f.exists()){
   web.loadDataWithBaseURL("file://"+WEB+"/",
    "<body style='margin:0;background:#0b0809;color:#ff9a3d;font:13px monospace;padding:18px'>menu.html nahi mila<br>"+WEB+"</body>",
    "text/html","utf-8",null);return;}
  web.loadUrl("file://"+f.getAbsolutePath());}
 void open(){
  LinearLayout root=new LinearLayout(this);root.setOrientation(LinearLayout.VERTICAL);
  GradientDrawable g=new GradientDrawable();g.setCornerRadius(40);g.setColor(0xF00B0809);g.setStroke(2,0x66FF4A2F);
  root.setBackground(g);root.setClipToOutline(true);root.setElevation(18);
  LinearLayout hd=new LinearLayout(this);hd.setGravity(Gravity.CENTER_VERTICAL);hd.setPadding(30,0,8,0);
  GradientDrawable hg=new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
   new int[]{0x33FF4A2F,0x00FF4A2F});hd.setBackground(hg);
  TextView ti=new TextView(this);ti.setText("TycoOn  ·  header tap = close");
  ti.setTextColor(0xB3FFB9A4);ti.setTextSize(10);
  hd.addView(ti,new LinearLayout.LayoutParams(0,-2,1));
  TextView ex=new TextView(this);ex.setText("EXIT");ex.setTextColor(0xFFFF9A3D);ex.setTextSize(10);
  ex.setPadding(16,12,8,12);hd.addView(ex);
  TextView x=new TextView(this);x.setText("\u2715");x.setTextColor(0xFFFF4A2F);x.setTextSize(18);
  x.setPadding(28,12,28,12);hd.addView(x);
  root.addView(hd,new LinearLayout.LayoutParams(-1,(int)(30*getResources().getDisplayMetrics().density)));
  hd.setOnClickListener(v->close());x.setOnClickListener(v->close());
  ex.setOnClickListener(v->{suppressed=true;close();});
  web=new WebView(this);
  WebSettings s=web.getSettings();s.setJavaScriptEnabled(true);s.setDomStorageEnabled(true);
  s.setAllowFileAccess(true);s.setAllowFileAccessFromFileURLs(true);s.setAllowUniversalAccessFromFileURLs(true);
  s.setMediaPlaybackRequiresUserGesture(false);s.setUseWideViewPort(true);s.setLoadWithOverviewMode(true);
  web.setBackgroundColor(0x00000000);
  web.addJavascriptInterface(new Br(),"Tycoon");
  root.addView(web,new LinearLayout.LayoutParams(-1,0,1));
  DisplayMetrics dm=getResources().getDisplayMetrics();
  mlp=new WindowManager.LayoutParams((int)(dm.widthPixels*0.96),(int)(dm.heightPixels*0.72),
   WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,WindowManager.LayoutParams.FLAG_SECURE,PixelFormat.TRANSLUCENT);
  mlp.gravity=Gravity.BOTTOM|Gravity.CENTER_HORIZONTAL;mlp.y=40;
  wm.addView(root,mlp);menu=root;loadMenu();}
 class Br{
  @JavascriptInterface public void exit(){
   new Handler(Looper.getMainLooper()).post(()->{suppressed=true;close();});}
  @JavascriptInterface public void close(){
   new Handler(Looper.getMainLooper()).post(()->{close();});}
  @JavascriptInterface public void save(final String j){
   new Thread(()->{try{FileOutputStream o=new FileOutputStream(new File(WEB,"config.json"));
    o.write(j.getBytes());o.close();}catch(Exception e){}}).start();}}
 public IBinder onBind(Intent i){return null;}
}

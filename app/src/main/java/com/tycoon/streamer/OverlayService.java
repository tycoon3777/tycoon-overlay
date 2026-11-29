package com.tycoon.streamer;
import android.app.*;import android.content.*;import android.graphics.*;import android.graphics.drawable.*;
import android.os.*;import android.media.*;import android.view.*;import android.webkit.*;import android.widget.*;import java.io.*;
public class OverlayService extends Service{
 WindowManager wm;View bar,menu;WebView web;
 WindowManager.LayoutParams blp,mlp;int sy,sr;boolean moved,watched,suppressed,wasOn;
 String WEB;
 public void onCreate(){super.onCreate();WEB=getFilesDir()+"/web";
  wm=(WindowManager)getSystemService(WINDOW_SERVICE);startForeground(1,nf());watch();volWatch();}
 Notification nf(){
  NotificationManager nm=(NotificationManager)getSystemService(NOTIFICATION_SERVICE);
  nm.createNotificationChannel(new NotificationChannel("t","TycoOn",NotificationManager.IMPORTANCE_LOW));
  return new Notification.Builder(this,"t").setContentTitle("TycoOn Streamer")
   .setContentText("waiting for game").setSmallIcon(android.R.drawable.ic_menu_view).build();}

 boolean gameOn(){
  try{java.lang.Process p=Runtime.getRuntime().exec(new String[]{"sh","-c",
   "pidof com.dts.freefiremax || pidof com.dts.freefireth || echo 0"});
   BufferedReader r=new BufferedReader(new InputStreamReader(p.getInputStream()));
   String l=r.readLine();p.waitFor();
   return l!=null&&!l.trim().equals("0")&&!l.trim().isEmpty();
  }catch(Exception e){return false;}}

 void watch(){
  if(watched)return;watched=true;
  new Handler(Looper.getMainLooper()).post(new Runnable(){public void run(){
   new Thread(()->{boolean g=gameOn();
    new Handler(Looper.getMainLooper()).post(()->{
     if(g){if(!wasOn)suppressed=false;wasOn=true;if(bar.getParent()==null)addSafe(0);}
     else{wasOn=false;if(menu!=null)close();if(bar.getParent()!=null)try{wm.removeView(bar);}catch(Exception e){}}});}).start();
   new Handler(Looper.getMainLooper()).postDelayed(this,3000);}});}

 void mkbar(){
  LinearLayout l=new LinearLayout(this);l.setGravity(Gravity.CENTER);
  GradientDrawable g=new GradientDrawable();g.setCornerRadius(80);g.setColor(0xDD140F11);g.setStroke(3,0xFFFF4A2F);
  l.setBackground(g);l.setPadding(30,18,30,18);
  TextView t=new TextView(this);t.setText("T");t.setTextColor(0xFFFF9A3D);t.setTextSize(15);t.setTypeface(null,Typeface.BOLD);
  l.addView(t);
  blp=new WindowManager.LayoutParams(-2,-2,WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
   WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE|WindowManager.LayoutParams.FLAG_SECURE,PixelFormat.TRANSLUCENT);
  blp.gravity=Gravity.BOTTOM|Gravity.START;blp.x=24;blp.y=240;
  bar=l;
  l.setOnTouchListener((v,e)->{switch(e.getAction()){
   case MotionEvent.ACTION_DOWN:sy=blp.y;sr=(int)e.getRawY();moved=false;return true;
   case MotionEvent.ACTION_MOVE:if(Math.abs((int)e.getRawY()-sr)>14)moved=true;
    blp.y=sy+(sr-(int)e.getRawY());wm.updateViewLayout(bar,blp);return true;
   case MotionEvent.ACTION_UP:if(!moved){if(suppressed)suppressed=false;toggle();}return true;}return false;});}
 void addSafe(final int n){try{if(bar==null)mkbar();if(bar.getParent()==null)wm.addView(bar,blp);}
  catch(Exception e){if(n<12)new Handler(Looper.getMainLooper()).postDelayed(()->addSafe(n+1),1500);}}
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
  GradientDrawable g=new GradientDrawable();g.setCornerRadius(38);g.setColor(0xF00B0809);g.setStroke(2,0x55FF4A2F);
  root.setBackground(g);root.setClipToOutline(true);
  LinearLayout hd=new LinearLayout(this);hd.setGravity(Gravity.CENTER_VERTICAL);hd.setPadding(30,0,8,0);
  GradientDrawable hg=new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
   new int[]{0x22FF4A2F,0x00FF4A2F});hd.setBackground(hg);
  TextView ti=new TextView(this);ti.setText("TycoOn  ·  header tap = close");
  ti.setTextColor(0x99FFB9A4);ti.setTextSize(10);
  hd.addView(ti,new LinearLayout.LayoutParams(0,-2,1));
  TextView ex=new TextView(this);ex.setText("EXIT");ex.setTextColor(0xFFFF9A3D);ex.setTextSize(10);
  ex.setPadding(18,12,14,12);hd.addView(ex);
  TextView x=new TextView(this);x.setText("\u2715");x.setTextColor(0xFFFF4A2F);x.setTextSize(18);
  x.setPadding(18,12,28,12);hd.addView(x);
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
  mlp=new WindowManager.LayoutParams((int)(dm.widthPixels*0.94),(int)(dm.heightPixels*0.66),
   WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,WindowManager.LayoutParams.FLAG_SECURE,PixelFormat.TRANSLUCENT);
  mlp.gravity=Gravity.BOTTOM|Gravity.CENTER_HORIZONTAL;mlp.y=40;
  wm.addView(root,mlp);menu=root;loadMenu();}
 class Br{@JavascriptInterface public void save(final String j){
  new Thread(()->{try{FileOutputStream o=new FileOutputStream(new File(WEB,"config.json"));
   o.write(j.getBytes());o.close();}catch(Exception e){}}).start();}}
 void volWatch(){
  final AudioManager am=(AudioManager)getSystemService(AUDIO_SERVICE);
  new Handler(Looper.getMainLooper()).postDelayed(new Runnable(){
   int last=am.getStreamVolume(AudioManager.STREAM_MUSIC);
   public void run(){
    int v=am.getStreamVolume(AudioManager.STREAM_MUSIC);
    if(v!=last){last=v;if(gameOn())toggle();}
    new Handler(Looper.getMainLooper()).postDelayed(this,180);}},180);}
 public IBinder onBind(Intent i){return null;}
}

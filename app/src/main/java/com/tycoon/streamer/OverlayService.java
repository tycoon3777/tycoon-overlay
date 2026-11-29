package com.tycoon.streamer;
import android.app.*;import android.content.*;import android.graphics.*;import android.graphics.drawable.*;
import android.os.*;import android.view.*;import android.webkit.*;import android.widget.*;import java.io.*;
public class OverlayService extends Service{
 WindowManager wm;View bar,menu;WebView web;
 WindowManager.LayoutParams blp,mlp;int sy,sr;boolean moved;
 public void onCreate(){super.onCreate();wm=(WindowManager)getSystemService(WINDOW_SERVICE);
  startForeground(1,nf());copy();mkbar();}
 Notification nf(){
  NotificationManager nm=(NotificationManager)getSystemService(NOTIFICATION_SERVICE);
  nm.createNotificationChannel(new NotificationChannel("t","TycoOn",NotificationManager.IMPORTANCE_LOW));
  return new Notification.Builder(this,"t").setContentTitle("TycoOn Streamer")
   .setContentText("overlay active").setSmallIcon(android.R.drawable.ic_menu_view).build();}
 void copy(){new Thread(()->{try{Runtime.getRuntime().exec(new String[]{"su","-c",
  "mkdir -p "+getFilesDir()+"/web && cp -rf /data/adb/modules/tycoon_streamer/webroot/. "+getFilesDir()+"/web/ && chmod -R 777 "+getFilesDir()}).waitFor();}catch(Exception e){}}).start();}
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
   case MotionEvent.ACTION_UP:if(!moved)toggle();return true;}return false;});
  addSafe(0);}
 void addSafe(final int n){try{if(bar.getParent()==null)wm.addView(bar,blp);}catch(Exception e){if(n<12)new Handler(Looper.getMainLooper()).postDelayed(()->addSafe(n+1),1500);}}
 void toggle(){if(menu!=null)close();else open();}
 void close(){try{if(menu!=null)wm.removeView(menu);}catch(Exception e){}menu=null;web=null;}
 void open(){
  LinearLayout root=new LinearLayout(this);root.setOrientation(LinearLayout.VERTICAL);
  GradientDrawable g=new GradientDrawable();g.setCornerRadius(38);g.setColor(0xF00B0809);g.setStroke(2,0x55FF4A2F);
  root.setBackground(g);root.setClipToOutline(true);

  LinearLayout hd=new LinearLayout(this);hd.setGravity(Gravity.CENTER_VERTICAL);
  hd.setPadding(30,0,14,0);
  GradientDrawable hg=new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
   new int[]{0x22FF4A2F,0x00FF4A2F});hd.setBackground(hg);
  TextView ti=new TextView(this);ti.setText("TycoOn  ·  drag down to close");
  ti.setTextColor(0x99FFB9A4);ti.setTextSize(10);
  hd.addView(ti,new LinearLayout.LayoutParams(0,-2,1));
  TextView x=new TextView(this);x.setText("\u2715");x.setTextColor(0xFFFF4A2F);x.setTextSize(17);
  x.setPadding(26,14,26,14);
  x.setOnClickListener(v->close());
  hd.addView(x);
  hd.setOnClickListener(v->close());
  root.addView(hd,new LinearLayout.LayoutParams(-1,(int)(28*getResources().getDisplayMetrics().density)));

  web=new WebView(this);
  WebSettings s=web.getSettings();s.setJavaScriptEnabled(true);s.setDomStorageEnabled(true);
  s.setAllowFileAccess(true);s.setAllowFileAccessFromFileURLs(true);s.setAllowUniversalAccessFromFileURLs(true);
  s.setMediaPlaybackRequiresUserGesture(false);s.setLoadWithOverviewMode(true);s.setUseWideViewPort(true);
  web.setBackgroundColor(0x00000000);
  web.addJavascriptInterface(new Br(),"Tycoon");
  web.loadUrl("file://"+getFilesDir()+"/web/menu.html");
  root.addView(web,new LinearLayout.LayoutParams(-1,0,1));

  mlp=new WindowManager.LayoutParams(-1,(int)(getResources().getDisplayMetrics().heightPixels*0.66),
   WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,WindowManager.LayoutParams.FLAG_SECURE,PixelFormat.TRANSLUCENT);
  mlp.gravity=Gravity.BOTTOM;
  wm.addView(root,mlp);menu=root;}
 class Br{@JavascriptInterface public void save(final String j){
  new Thread(()->{try{java.lang.Process p=Runtime.getRuntime().exec(new String[]{"su","-c",
   "mkdir -p /data/adb/tycoon; cat > /data/adb/tycoon/config.json"});
   OutputStream o=p.getOutputStream();o.write(j.getBytes());o.close();p.waitFor();}catch(Exception e){}}).start();}}
 public IBinder onBind(Intent i){return null;}
}

package com.tycoon.streamer;
import android.app.Activity;import android.content.Intent;import android.net.Uri;
import android.os.Bundle;import android.provider.Settings;
public class MainActivity extends Activity{
 protected void onCreate(Bundle b){super.onCreate(b);go();}
 protected void onResume(){super.onResume();go();}
 void go(){
  startForegroundService(new Intent(this,OverlayService.class));
  if(!Settings.canDrawOverlays(this)){
   startActivity(new Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION,Uri.parse("package:"+getPackageName())));
   return;}
  finish();}
}

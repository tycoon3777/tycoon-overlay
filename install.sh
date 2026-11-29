if [ -f "$MODPATH/bin/tycoon.apk" ]; then
  pm install -r -g "$MODPATH/bin/tycoon.apk" >/dev/null 2>&1
  appops set ai.tycoon.streamer SYSTEM_ALERT_WINDOW allow 2>/dev/null
  pm grant ai.tycoon.streamer android.permission.POST_NOTIFICATIONS 2>/dev/null
  ui_print "- overlay installed (no icon)"
fi

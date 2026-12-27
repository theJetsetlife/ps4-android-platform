// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

/**
 * Foreground service keeping background OTA downloads and UpdateEngine
 * installations alive with live Android system notifications.
 */
public final class OtaForegroundService extends Service implements OtaUpdateManager.Listener {
    public static final String ACTION_CHECK = "com.ps4.android.updater.CHECK";
    public static final String ACTION_DOWNLOAD_INSTALL = "com.ps4.android.updater.DOWNLOAD_INSTALL";
    private static final String CHANNEL_ID = "ps4_system_updates";
    private static final int NOTIF_ID = 4017;

    private OtaUpdateManager mManager;
    private NotificationManager mNm;

    private boolean mListening;

    @Override
    public void onCreate() {
        super.onCreate();
        mNm = getSystemService(NotificationManager.class);
        if (mNm != null) {
            NotificationChannel ch = new NotificationChannel(
                    CHANNEL_ID, "System updates", NotificationManager.IMPORTANCE_LOW);
            mNm.createNotificationChannel(ch);
        }
        mManager = OtaUpdateManager.get(this);
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        startForeground(NOTIF_ID, buildNotification(mManager));
        if (!mListening) {
            mListening = true;
            mManager.addListener(this);
        }
        if (intent != null && ACTION_CHECK.equals(intent.getAction())) {
            mManager.checkForUpdates();
        } else if (intent != null && ACTION_DOWNLOAD_INSTALL.equals(intent.getAction())) {
            mManager.downloadAndInstall();
        }
        return START_NOT_STICKY;
    }

    @Override
    public void onDestroy() {
        if (mManager != null) {
            mManager.removeListener(this);
        }
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    @Override
    public void onStateChanged(OtaUpdateManager mgr) {
        if (mNm != null) {
            mNm.notify(NOTIF_ID, buildNotification(mgr));
        }
        OtaUpdateManager.State s = mgr.getState();
        if (s == OtaUpdateManager.State.IDLE || s == OtaUpdateManager.State.ERROR
                || s == OtaUpdateManager.State.AVAILABLE
                || s == OtaUpdateManager.State.UPDATED_NEED_REBOOT) {
            stopForeground(STOP_FOREGROUND_DETACH);
            stopSelf();
        }
    }

    private Notification buildNotification(OtaUpdateManager mgr) {
        Intent open = new Intent(this, MainActivity.class);
        PendingIntent pi = PendingIntent.getActivity(
                this, 0, open, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        Notification.Builder b = new Notification.Builder(this, CHANNEL_ID)
                .setSmallIcon(android.R.drawable.stat_sys_download)
                .setContentTitle("PS4 Android System Update")
                .setContentText(mgr.getStatusMessage())
                .setContentIntent(pi)
                .setOnlyAlertOnce(true);
        OtaUpdateManager.State s = mgr.getState();
        if (s == OtaUpdateManager.State.DOWNLOADING || s == OtaUpdateManager.State.INSTALLING
                || s == OtaUpdateManager.State.VERIFYING) {
            b.setOngoing(true).setProgress(100, mgr.getProgressPercent(), false);
        } else if (s == OtaUpdateManager.State.UPDATED_NEED_REBOOT) {
            b.setSmallIcon(android.R.drawable.stat_sys_download_done)
                    .setContentTitle("Restart to finish system update");
        }
        return b.build();
    }
}

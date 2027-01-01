// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import java.io.File;

/**
 * Foreground service keeping background OTA downloads and UpdateEngine
 * installations alive with GrapheneOS-style system notifications and
 * direct Reboot / Download action buttons.
 */
public final class OtaForegroundService extends Service implements OtaUpdateManager.Listener {
    public static final String ACTION_CHECK = "com.ps4.android.updater.CHECK";
    public static final String ACTION_DOWNLOAD_INSTALL = "com.ps4.android.updater.DOWNLOAD_INSTALL";
    public static final String ACTION_INSTALL_LOCAL = "com.ps4.android.updater.INSTALL_LOCAL";
    public static final String ACTION_REBOOT_NOW = "com.ps4.android.updater.REBOOT_NOW";
    public static final String ACTION_SWITCH_CHANNEL = "com.ps4.android.updater.SWITCH_CHANNEL";
    public static final String EXTRA_CHANNEL = "channel";
    public static final String EXTRA_LOCAL_PATH = "local_path";

    private static final String CHANNEL_PROGRESS = "ps4_system_updates";
    private static final String CHANNEL_ALERT = "ps4_system_updates_ready";
    private static final int NOTIF_ID = 4017;
    private static final int NOTIF_ALERT_ID = 4018;

    private final Handler mMainHandler = new Handler(Looper.getMainLooper());
    private OtaUpdateManager mManager;
    private NotificationManager mNm;
    private boolean mListening;
    private volatile boolean mDestroyed;

    @Override
    public void onCreate() {
        super.onCreate();
        mNm = getSystemService(NotificationManager.class);
        if (mNm != null) {
            mNm.createNotificationChannel(new NotificationChannel(
                    CHANNEL_PROGRESS, "System update progress", NotificationManager.IMPORTANCE_LOW));
            mNm.createNotificationChannel(new NotificationChannel(
                    CHANNEL_ALERT, "System updates ready", NotificationManager.IMPORTANCE_HIGH));
        }
        mManager = OtaUpdateManager.get(this);
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent != null && ACTION_REBOOT_NOW.equals(intent.getAction())) {
            if (mManager.getState() == OtaUpdateManager.State.UPDATED_NEED_REBOOT) {
                mManager.restartNow();
            }
            stopSelf();
            return START_NOT_STICKY;
        }
        startForeground(NOTIF_ID, buildNotification(mManager));

        if (intent != null && ACTION_CHECK.equals(intent.getAction())) {
            mManager.checkForUpdates();
        } else if (intent != null && ACTION_DOWNLOAD_INSTALL.equals(intent.getAction())) {
            mManager.downloadAndInstall();
        } else if (intent != null && ACTION_SWITCH_CHANNEL.equals(intent.getAction())) {
            mManager.switchChannel(intent.getStringExtra(EXTRA_CHANNEL));
        } else if (intent != null && ACTION_INSTALL_LOCAL.equals(intent.getAction())) {
            String path = intent.getStringExtra(EXTRA_LOCAL_PATH);
            if (path != null && !path.isEmpty()) {
                mManager.applyLocalPackage(new File(path));
            }
        }

        if (!mListening) {
            mListening = true;
            mManager.addListener(this);
        } else {
            onStateChanged(mManager);
        }
        return START_NOT_STICKY;
    }

    @Override
    public void onDestroy() {
        mDestroyed = true;
        mMainHandler.removeCallbacksAndMessages(null);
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
        if (Looper.myLooper() != Looper.getMainLooper()) {
            mMainHandler.post(() -> {
                if (!mDestroyed) {
                    updateNotifications(mgr);
                }
            });
            return;
        }
        updateNotifications(mgr);
    }

    private void updateNotifications(OtaUpdateManager mgr) {
        OtaUpdateManager.State s = mgr.getState();
        if (mNm != null) {
            if (s == OtaUpdateManager.State.UPDATED_NEED_REBOOT
                    || s == OtaUpdateManager.State.AVAILABLE) {
                mNm.cancel(NOTIF_ID);
                mNm.notify(NOTIF_ALERT_ID, buildAlertNotification(mgr));
            } else {
                mNm.cancel(NOTIF_ALERT_ID);
                mNm.notify(NOTIF_ID, buildNotification(mgr));
            }
        }
        if (s == OtaUpdateManager.State.IDLE || s == OtaUpdateManager.State.ERROR
                || s == OtaUpdateManager.State.AVAILABLE
                || s == OtaUpdateManager.State.UPDATED_NEED_REBOOT) {
            stopForeground(STOP_FOREGROUND_REMOVE);
            stopSelf();
        }
    }

    private Notification buildNotification(OtaUpdateManager mgr) {
        Intent open = new Intent(this, MainActivity.class);
        PendingIntent pi = PendingIntent.getActivity(
                this, 0, open, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        Notification.Builder b = new Notification.Builder(this, CHANNEL_PROGRESS)
                .setSmallIcon(android.R.drawable.stat_sys_download)
                .setContentTitle("System update")
                .setContentText(mgr.getStatusMessage())
                .setContentIntent(pi)
                .setOnlyAlertOnce(true);
        OtaUpdateManager.State s = mgr.getState();
        if (s == OtaUpdateManager.State.DOWNLOADING || s == OtaUpdateManager.State.INSTALLING
                || s == OtaUpdateManager.State.VERIFYING
                || s == OtaUpdateManager.State.CANCELLING) {
            b.setOngoing(true).setProgress(100, mgr.getProgressPercent(), false);
        }
        return b.build();
    }

    private Notification buildAlertNotification(OtaUpdateManager mgr) {
        Intent open = new Intent(this, MainActivity.class);
        PendingIntent openPi = PendingIntent.getActivity(
                this, 1, open, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        Notification.Builder b = new Notification.Builder(this, CHANNEL_ALERT)
                .setContentIntent(openPi)
                .setAutoCancel(false);

        if (mgr.getState() == OtaUpdateManager.State.UPDATED_NEED_REBOOT) {
            Intent reboot = new Intent(this, OtaForegroundService.class)
                    .setAction(ACTION_REBOOT_NOW);
            PendingIntent rebootPi = PendingIntent.getService(
                    this, 2, reboot, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
            b.setSmallIcon(android.R.drawable.stat_sys_download_done)
                    .setContentTitle("System update ready to install")
                    .setContentText("Update installed on inactive slot. Restart to apply.")
                    .setOngoing(true)
                    .addAction(new Notification.Action.Builder(
                            null, "Reboot now", rebootPi).build());
        } else {
            Intent dl = new Intent(this, OtaForegroundService.class)
                    .setAction(ACTION_DOWNLOAD_INSTALL);
            PendingIntent dlPi = PendingIntent.getForegroundService(
                    this, 3, dl, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
            b.setSmallIcon(android.R.drawable.stat_sys_download)
                    .setContentTitle("System update available")
                    .setContentText(mgr.getStatusMessage())
                    .addAction(new Notification.Action.Builder(
                            null, "Download & install", dlPi).build());
        }
        return b.build();
    }
}

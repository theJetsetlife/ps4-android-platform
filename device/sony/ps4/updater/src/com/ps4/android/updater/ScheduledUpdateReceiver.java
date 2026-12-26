// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import android.app.AlarmManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.os.SystemClock;

/**
 * Handles post-boot OTA completion tracking and periodic scheduled update checks.
 */
public final class ScheduledUpdateReceiver extends BroadcastReceiver {
    public static final String ACTION_CHECK_SCHEDULED =
            "com.ps4.android.updater.ACTION_CHECK_SCHEDULED";

    @Override
    public void onReceive(Context context, Intent intent) {
        if (intent == null || intent.getAction() == null) {
            return;
        }
        String action = intent.getAction();
        OtaUpdateManager mgr = OtaUpdateManager.get(context);
        if (Intent.ACTION_BOOT_COMPLETED.equals(action)
                || Intent.ACTION_LOCKED_BOOT_COMPLETED.equals(action)) {
            mgr.recordBootCompleted();
            scheduleDailyCheck(context);
        } else if (ACTION_CHECK_SCHEDULED.equals(action)) {
            Intent svc = new Intent(context, OtaForegroundService.class);
            svc.setAction(OtaForegroundService.ACTION_CHECK);
            context.startForegroundService(svc);
        }
    }

    private static void scheduleDailyCheck(Context context) {
        AlarmManager am = context.getSystemService(AlarmManager.class);
        if (am == null) {
            return;
        }
        Intent i = new Intent(context, ScheduledUpdateReceiver.class);
        i.setAction(ACTION_CHECK_SCHEDULED);
        PendingIntent pi = PendingIntent.getBroadcast(
                context, 1, i, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        am.setInexactRepeating(
                AlarmManager.ELAPSED_REALTIME,
                SystemClock.elapsedRealtime() + AlarmManager.INTERVAL_HALF_DAY,
                AlarmManager.INTERVAL_DAY,
                pi);
    }
}

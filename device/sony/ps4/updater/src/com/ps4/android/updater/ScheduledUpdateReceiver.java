// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import android.app.AlarmManager;
import android.app.PendingIntent;
import android.app.job.JobInfo;
import android.app.job.JobScheduler;
import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.util.Log;
import java.util.concurrent.TimeUnit;

/**
 * Handles post-boot OTA completion tracking and scheduled update-check setup.
 */
public final class ScheduledUpdateReceiver extends BroadcastReceiver {
    private static final String TAG = "Ps4SystemUpdater";
    private static final int DAILY_CHECK_JOB_ID = 0x50533401;

    // Kept to cancel alarms left by updater versions that used AlarmManager.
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
            if (!setScheduledCheckEnabled(context, mgr.isScheduledInstallEnabled())
                    && mgr.isScheduledInstallEnabled()) {
                Log.e(TAG, "Could not restore the scheduled update-check job");
            }
        } else if (ACTION_CHECK_SCHEDULED.equals(action)) {
            // Remove an alarm left behind by an older version and migrate its
            // enabled setting to a JobScheduler job. The job will perform the
            // network check under JobScheduler's background execution policy.
            if (!setScheduledCheckEnabled(context, mgr.isScheduledInstallEnabled())
                    && mgr.isScheduledInstallEnabled()) {
                Log.e(TAG, "Could not migrate the scheduled update-check job");
            }
        }
    }

    public static boolean setScheduledCheckEnabled(Context context, boolean enabled) {
        cancelLegacyAlarm(context);
        JobScheduler scheduler = context.getSystemService(JobScheduler.class);
        if (scheduler == null) {
            return false;
        }
        if (!enabled) {
            scheduler.cancel(DAILY_CHECK_JOB_ID);
            return true;
        }

        try {
            JobInfo job = new JobInfo.Builder(DAILY_CHECK_JOB_ID,
                    new ComponentName(context, ScheduledUpdateJobService.class))
                    .setRequiredNetworkType(JobInfo.NETWORK_TYPE_ANY)
                    .setPeriodic(TimeUnit.DAYS.toMillis(1))
                    .setPersisted(true)
                    .build();
            int result = scheduler.schedule(job);
            if (result != JobScheduler.RESULT_SUCCESS) {
                scheduler.cancel(DAILY_CHECK_JOB_ID);
                return false;
            }
            return true;
        } catch (RuntimeException e) {
            Log.e(TAG, "Could not schedule the automatic update-check job", e);
            return false;
        }
    }

    private static void cancelLegacyAlarm(Context context) {
        AlarmManager alarms = context.getSystemService(AlarmManager.class);
        if (alarms == null) {
            return;
        }
        Intent intent = new Intent(context, ScheduledUpdateReceiver.class);
        intent.setAction(ACTION_CHECK_SCHEDULED);
        PendingIntent alarm = PendingIntent.getBroadcast(context, 1, intent,
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_NO_CREATE);
        if (alarm != null) {
            alarms.cancel(alarm);
            alarm.cancel();
        }
    }
}

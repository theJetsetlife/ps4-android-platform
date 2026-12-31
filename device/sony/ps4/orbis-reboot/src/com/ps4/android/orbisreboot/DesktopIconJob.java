// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.orbisreboot;

import android.app.job.JobInfo;
import android.app.job.JobParameters;
import android.app.job.JobScheduler;
import android.app.job.JobService;
import android.content.ComponentName;
import android.content.ContentProviderClient;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.Process;
import android.os.UserManager;
import android.provider.Settings;
import android.util.Log;

import java.util.ArrayList;
import java.util.List;

/**
 * Puts the "Reboot to Orbis" icon on the desktop once for every user, new or updated.
 *
 * <p>The launcher keeps "add new apps to the home screen" off on desktops, so the icon is added
 * through the launcher's own provider (ACCESS_LAUNCHER_DATA). It is added one time only: an icon
 * that the user removes stays removed.
 */
public class DesktopIconJob extends JobService {
    private static final String TAG = "OrbisDesktopIcon";
    private static final int JOB_ID = 1;
    private static final long FIRST_DELAY_MS = 5_000;
    private static final long RETRY_MS = 30_000;
    private static final int EMPTY_DESKTOP_TRIES = 10;
    private static final int MAX_INSERTS = 3;

    private static final String PREFS = "desktop_icon";
    private static final String KEY_DONE = "done";
    private static final String KEY_EMPTY_TRIES = "empty_tries";
    private static final String KEY_INSERTS = "inserts";

    private static final Uri FAVORITES =
            Uri.parse("content://com.google.android.apps.nexuslauncher.settings/favorites");
    private static final int CONTAINER_DESKTOP = -100;
    private static final int ITEM_TYPE_APPLICATION = 0;

    /** Starts the job unless this user already got the icon. */
    static void schedule(Context context) {
        // The headless system user and work profiles have no desktop of their own.
        final boolean headless = UserManager.isHeadlessSystemUserMode()
                && Process.myUserHandle().isSystem();
        if (headless || context.getSystemService(UserManager.class).isProfile()
                || prefs(context).getBoolean(KEY_DONE, false)) {
            return;
        }
        context.getSystemService(JobScheduler.class).schedule(
                new JobInfo.Builder(JOB_ID, new ComponentName(context, DesktopIconJob.class))
                        .setMinimumLatency(FIRST_DELAY_MS)
                        .setOverrideDeadline(2 * FIRST_DELAY_MS)
                        .setBackoffCriteria(RETRY_MS, JobInfo.BACKOFF_POLICY_LINEAR)
                        .build());
    }

    @Override
    public boolean onStartJob(JobParameters params) {
        new Thread(() -> {
            boolean retry;
            try {
                retry = !addIcon();
            } catch (Exception e) {
                Log.w(TAG, "The launcher did not accept the icon, trying again", e);
                retry = true;
            }
            jobFinished(params, retry);
        }, "desktop-icon").start();
        return true;
    }

    @Override
    public boolean onStopJob(JobParameters params) {
        return true;
    }

    private static SharedPreferences prefs(Context context) {
        return context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    /** Returns true when there is nothing left to do. */
    private boolean addIcon() throws Exception {
        final SharedPreferences prefs = prefs(this);
        if (prefs.getBoolean(KEY_DONE, false)) return true;
        // The launcher fills a new user's desktop after setup and clears earlier entries.
        if (Settings.Secure.getInt(getContentResolver(),
                Settings.Secure.USER_SETUP_COMPLETE, 0) == 0) {
            return false;
        }
        try (ContentProviderClient launcher =
                getContentResolver().acquireUnstableContentProviderClient(FAVORITES)) {
            if (launcher == null) {
                Log.i(TAG, "No supported launcher, no icon added");
                return true;
            }
            final List<DesktopGrid.Item> desktop = new ArrayList<>();
            final int rows = readItems(launcher, desktop);
            if (rows < 0) return finish(prefs, "already on the desktop or in the taskbar");
            if (rows == 0) {
                final int tries = prefs.getInt(KEY_EMPTY_TRIES, 0) + 1;
                prefs.edit().putInt(KEY_EMPTY_TRIES, tries).commit();
                if (tries < EMPTY_DESKTOP_TRIES) return false;
            }
            final int inserts = prefs.getInt(KEY_INSERTS, 0);
            if (inserts >= MAX_INSERTS) return finish(prefs, "gave up, the launcher dropped it");

            final int[] cell = DesktopGrid.findFreeCell(desktop);
            if (cell == null) return finish(prefs, "no free place on the desktop");
            prefs.edit().putInt(KEY_INSERTS, inserts + 1).commit();
            insert(launcher, cell);
            Thread.sleep(3_000);
            // The launcher drops an entry it cannot show. Then try again.
            return readItems(launcher, new ArrayList<>()) < 0
                    && finish(prefs, "added at " + cell[1] + "," + cell[2]);
        }
    }

    private static boolean finish(SharedPreferences prefs, String result) {
        Log.i(TAG, result);
        prefs.edit().putBoolean(KEY_DONE, true).commit();
        return true;
    }

    /** Collects the desktop items. Returns the number of entries, or -1 if the icon exists. */
    private int readItems(ContentProviderClient launcher, List<DesktopGrid.Item> desktop)
            throws Exception {
        try (Cursor c = launcher.query(FAVORITES, new String[] {"intent", "container", "screen",
                "cellX", "cellY", "spanX", "spanY"}, null, null, null)) {
            if (c == null) throw new IllegalStateException("no answer from the launcher");
            while (c.moveToNext()) {
                final String intent = c.getString(0);
                if (intent != null && intent.contains(getPackageName() + "/")) return -1;
                if (c.getInt(1) == CONTAINER_DESKTOP) {
                    desktop.add(new DesktopGrid.Item(c.getInt(2), c.getInt(3), c.getInt(4),
                            c.getInt(5), c.getInt(6)));
                }
            }
            return c.getCount();
        }
    }

    private void insert(ContentProviderClient launcher, int[] cell) throws Exception {
        final Intent intent = new Intent(Intent.ACTION_MAIN)
                .addCategory(Intent.CATEGORY_LAUNCHER)
                .setComponent(new ComponentName(this, RebootToOrbisActivity.class))
                .setFlags(Intent.FLAG_ACTIVITY_NEW_TASK
                        | Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
        final ContentValues values = new ContentValues();
        values.put("_id", 0); // The launcher replaces it with a new id.
        values.put("title", getString(R.string.app_name));
        values.put("intent", intent.toUri(0));
        values.put("itemType", ITEM_TYPE_APPLICATION);
        values.put("container", CONTAINER_DESKTOP);
        values.put("screen", cell[0]);
        values.put("cellX", cell[1]);
        values.put("cellY", cell[2]);
        values.put("spanX", 1);
        values.put("spanY", 1);
        values.put("profileId", getSystemService(UserManager.class)
                .getSerialNumberForUser(Process.myUserHandle()));
        final Uri row = launcher.insert(FAVORITES, values);
        if (row == null) throw new IllegalStateException("insert refused");
        // An insert alone does not refresh the desktop, an update does.
        final ContentValues title = new ContentValues();
        title.put("title", getString(R.string.app_name));
        launcher.update(row, title, null, null);
    }
}

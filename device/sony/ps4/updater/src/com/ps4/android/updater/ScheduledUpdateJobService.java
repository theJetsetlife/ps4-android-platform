// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import android.app.job.JobParameters;
import android.app.job.JobService;
import android.os.Handler;
import android.os.Looper;

/** Runs the lightweight manifest check under JobScheduler's network policy. */
public final class ScheduledUpdateJobService extends JobService
        implements OtaUpdateManager.Listener {
    private final Handler mMainHandler = new Handler(Looper.getMainLooper());
    private OtaUpdateManager mManager;
    private JobParameters mParams;

    @Override
    public boolean onStartJob(JobParameters params) {
        OtaUpdateManager manager = OtaUpdateManager.get(this);
        if (!manager.isScheduledInstallEnabled()) {
            return false;
        }
        if (!manager.checkForUpdates()
                && manager.getState() != OtaUpdateManager.State.CHECKING) {
            return false;
        }
        mManager = manager;
        mParams = params;
        manager.addListener(this);
        return true;
    }

    @Override
    public boolean onStopJob(JobParameters params) {
        if (mParams == null || params.getJobId() != mParams.getJobId()) {
            return false;
        }
        OtaUpdateManager manager = mManager;
        mManager = null;
        mParams = null;
        if (manager != null) {
            manager.removeListener(this);
            return manager.isScheduledInstallEnabled();
        }
        return false;
    }

    @Override
    public void onDestroy() {
        mMainHandler.removeCallbacksAndMessages(null);
        if (mManager != null) {
            mManager.removeListener(this);
        }
        mManager = null;
        mParams = null;
        super.onDestroy();
    }

    @Override
    public void onStateChanged(OtaUpdateManager manager) {
        if (manager.getState() == OtaUpdateManager.State.CHECKING) {
            return;
        }
        mMainHandler.post(() -> finishIfComplete(manager));
    }

    private void finishIfComplete(OtaUpdateManager manager) {
        if (manager != mManager || mParams == null
                || manager.getState() == OtaUpdateManager.State.CHECKING) {
            return;
        }
        JobParameters params = mParams;
        boolean retry = manager.getState() == OtaUpdateManager.State.ERROR;
        mParams = null;
        mManager = null;
        manager.removeListener(this);
        jobFinished(params, retry);
    }
}

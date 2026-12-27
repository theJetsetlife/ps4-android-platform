// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Build;
import android.os.PowerManager;
import android.os.SystemProperties;
import android.os.UpdateEngine;
import android.os.UpdateEngineCallback;
import android.util.Log;
import java.io.File;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicBoolean;
import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Central coordinator for OTA manifest checking, resumable downloads,
 * UpdateEngine A/B installation, update history persistence, and kexec reboot.
 */
public final class OtaUpdateManager {
    private static final String TAG = "Ps4SystemUpdater";
    private static final String PREFS_NAME = "ps4_ota_prefs";
    private static final String KEY_CHANNEL = "channel";
    private static final String KEY_ENDPOINT = "endpoint_template";
    private static final String KEY_SCHEDULED = "scheduled_install";
    private static final String KEY_MIN_SEQUENCE = "min_sequence";
    private static final String KEY_LAST_SUCCESS = "last_successful_update";
    private static final String KEY_LAST_FINGERPRINT = "last_booted_fingerprint";
    private static final String KEY_HISTORY = "update_history_json";

    public enum State {
        IDLE,
        CHECKING,
        AVAILABLE,
        DOWNLOADING,
        PAUSED,
        VERIFYING,
        INSTALLING,
        UPDATED_NEED_REBOOT,
        ERROR
    }

    public interface Listener {
        void onStateChanged(OtaUpdateManager mgr);
    }

    private static volatile OtaUpdateManager sInstance;

    public static OtaUpdateManager get(Context ctx) {
        if (sInstance == null) {
            synchronized (OtaUpdateManager.class) {
                if (sInstance == null) {
                    sInstance = new OtaUpdateManager(ctx.getApplicationContext());
                }
            }
        }
        return sInstance;
    }

    private final Context mAppContext;
    private final SharedPreferences mPrefs;
    private final ExecutorService mExecutor = Executors.newSingleThreadExecutor();
    private final CopyOnWriteArrayList<Listener> mListeners = new CopyOnWriteArrayList<>();
    private final AtomicBoolean mPauseRequested = new AtomicBoolean(false);
    private final AtomicBoolean mCancelRequested = new AtomicBoolean(false);

    private UpdateEngine mUpdateEngine;
    private volatile State mState = State.IDLE;
    private volatile int mProgressPercent = 0;
    private volatile String mStatusMessage = "Up to date";
    private volatile String mLastError = "";
    private volatile OtaManifest mAvailableManifest;
    private volatile OtaManifest.PackageSpec mSelectedPackage;
    private volatile File mActivePackageFile;
    private volatile boolean mEngineSuspended = false;

    private OtaUpdateManager(Context appContext) {
        mAppContext = appContext;
        Context deCtx = appContext.createDeviceProtectedStorageContext();
        mPrefs = deCtx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        bindUpdateEngine();
    }

    private void bindUpdateEngine() {
        try {
            mUpdateEngine = new UpdateEngine();
            mUpdateEngine.bind(new UpdateEngineCallback() {
                @Override
                public void onStatusUpdate(int status, float percent) {
                    mProgressPercent = Math.round(percent * 100f);
                    switch (status) {
                        case UpdateEngine.UpdateStatusConstants.DOWNLOADING:
                            mState = State.INSTALLING;
                            mStatusMessage = "Installing update (" + mProgressPercent + "%)";
                            break;
                        case UpdateEngine.UpdateStatusConstants.VERIFYING:
                            mState = State.VERIFYING;
                            mStatusMessage = "Verifying updated slot (" + mProgressPercent + "%)";
                            break;
                        case UpdateEngine.UpdateStatusConstants.FINALIZING:
                            mState = State.INSTALLING;
                            mStatusMessage = "Finalizing update (" + mProgressPercent + "%)";
                            break;
                        case UpdateEngine.UpdateStatusConstants.UPDATED_NEED_REBOOT:
                            mState = State.UPDATED_NEED_REBOOT;
                            mProgressPercent = 100;
                            mStatusMessage = "Update ready. Restart to boot the new slot via kexec.";
                            recordHistory("STAGED", Build.DISPLAY + " -> pending reboot");
                            break;
                        case UpdateEngine.UpdateStatusConstants.IDLE:
                            if (mState == State.INSTALLING || mState == State.VERIFYING) {
                                mState = State.IDLE;
                            }
                            break;
                        default:
                            break;
                    }
                    notifyListeners();
                }

                @Override
                public void onPayloadApplicationComplete(int errorCode) {
                    if (errorCode == UpdateEngine.ErrorCodeConstants.SUCCESS) {
                        mState = State.UPDATED_NEED_REBOOT;
                        mProgressPercent = 100;
                        mLastError = "";
                        mStatusMessage = "Update installed to inactive slot. Restart to complete.";
                    } else {
                        mState = State.ERROR;
                        mLastError = describeErrorCode(errorCode);
                        mStatusMessage = "Update failed: " + mLastError;
                        recordHistory("FAILED", mLastError);
                    }
                    notifyListeners();
                }
            });
        } catch (Throwable t) {
            Log.e(TAG, "Failed to bind UpdateEngine", t);
            mLastError = "UpdateEngine unavailable: " + t.getMessage();
        }
    }

    public void addListener(Listener l) {
        mListeners.addIfAbsent(l);
        l.onStateChanged(this);
    }

    public void removeListener(Listener l) {
        mListeners.remove(l);
    }

    private void notifyListeners() {
        for (Listener l : mListeners) {
            l.onStateChanged(this);
        }
    }

    public State getState() { return mState; }
    public int getProgressPercent() { return mProgressPercent; }
    public String getStatusMessage() { return mStatusMessage; }
    public String getLastError() { return mLastError; }
    public OtaManifest getAvailableManifest() { return mAvailableManifest; }
    public OtaManifest.PackageSpec getSelectedPackage() { return mSelectedPackage; }

    public String getChannel() {
        return mPrefs.getString(KEY_CHANNEL, "stable");
    }

    public void setChannel(String channel) {
        mPrefs.edit().putString(KEY_CHANNEL, channel).apply();
        notifyListeners();
    }

    public String getEndpointTemplate() {
        return mPrefs.getString(KEY_ENDPOINT, mAppContext.getString(R.string.default_ota_endpoint));
    }

    public void setEndpointTemplate(String template) {
        mPrefs.edit().putString(KEY_ENDPOINT, template.trim()).apply();
        notifyListeners();
    }

    public boolean isScheduledInstallEnabled() {
        return mPrefs.getBoolean(KEY_SCHEDULED, false);
    }

    public void setScheduledInstallEnabled(boolean enabled) {
        mPrefs.edit().putBoolean(KEY_SCHEDULED, enabled).apply();
        notifyListeners();
    }

    public String getLastSuccessfulUpdate() {
        return mPrefs.getString(KEY_LAST_SUCCESS, "None recorded");
    }

    public List<String> getUpdateHistory() {
        List<String> list = new ArrayList<>();
        try {
            JSONArray arr = new JSONArray(mPrefs.getString(KEY_HISTORY, "[]"));
            for (int i = 0; i < arr.length(); i++) {
                JSONObject o = arr.getJSONObject(i);
                list.add(o.optString("time") + " [" + o.optString("status") + "] "
                        + o.optString("detail"));
            }
        } catch (Exception ignored) {
        }
        return list;
    }

    public void recordBootCompleted() {
        String prev = mPrefs.getString(KEY_LAST_FINGERPRINT, "");
        String cur = Build.FINGERPRINT;
        if (!prev.isEmpty() && !prev.equals(cur)) {
            String summary = Build.DISPLAY + " (slot "
                    + SystemProperties.get("ro.boot.slot_suffix", "_a") + ") on "
                    + nowTimestamp();
            mPrefs.edit().putString(KEY_LAST_SUCCESS, summary).apply();
            recordHistory("SUCCEEDED", "Booted " + summary);
            // Clean up applied OTA ZIPs in /data/ota_package once booted into the new build.
            File otaDir = new File("/data/ota_package");
            File[] zips = otaDir.listFiles();
            if (zips != null) {
                for (File f : zips) {
                    if (f.isFile() && f.getName().endsWith(".zip")) {
                        f.delete();
                    }
                }
            }
        }
        mPrefs.edit().putString(KEY_LAST_FINGERPRINT, cur).apply();
        mExecutor.execute(() -> {
            if (mUpdateEngine != null) {
                try {
                    mUpdateEngine.cleanupAppliedPayload();
                } catch (Throwable t) {
                    Log.w(TAG, "cleanupAppliedPayload: " + t.getMessage());
                }
            }
        });
    }

    public void checkForUpdates() {
        mExecutor.execute(() -> {
            mState = State.CHECKING;
            mLastError = "";
            mStatusMessage = "Checking " + getChannel() + " channel for updates...";
            notifyListeners();
            try {
                String url = String.format(Locale.US, getEndpointTemplate(), getChannel());
                String raw = ResumableDownloader.fetchText(url);
                String pubkey = mAppContext.getString(R.string.ota_manifest_pubkey_pem);
                long minSeq = mPrefs.getLong(KEY_MIN_SEQUENCE, 0L);
                boolean allowUnsignedDev = "eng".equals(Build.TYPE)
                        && (pubkey == null || pubkey.trim().isEmpty());
                OtaManifest manifest = OtaManifest.parseAndVerify(
                        raw, pubkey, minSeq, allowUnsignedDev);
                mPrefs.edit().putLong(KEY_MIN_SEQUENCE, manifest.sequence).apply();
                if (manifest.isNewerThanInstalled()) {
                    mAvailableManifest = manifest;
                    mSelectedPackage = manifest.selectBestPackage();
                    mState = State.AVAILABLE;
                    mStatusMessage = "Update available: " + manifest.buildDisplay
                            + (mSelectedPackage.incremental ? " (Incremental)" : " (Full)");
                } else {
                    mAvailableManifest = null;
                    mSelectedPackage = null;
                    mState = State.IDLE;
                    mStatusMessage = "Your PS4 Android system is up to date.";
                }
            } catch (Exception e) {
                Log.e(TAG, "Update check failed", e);
                mState = State.ERROR;
                mLastError = e.getMessage() != null ? e.getMessage() : e.getClass().getSimpleName();
                mStatusMessage = "Update check failed: " + mLastError;
            }
            notifyListeners();
        });
    }

    public void downloadAndInstall() {
        final OtaManifest.PackageSpec pkg = mSelectedPackage;
        if (pkg == null) {
            return;
        }
        mPauseRequested.set(false);
        mCancelRequested.set(false);
        mExecutor.execute(() -> {
            mState = State.DOWNLOADING;
            mLastError = "";
            mStatusMessage = "Downloading " + pkg.filename + "...";
            notifyListeners();
            try {
                File otaDir = new File("/data/ota_package");
                if (!otaDir.exists() || !otaDir.canWrite()) {
                    otaDir = new File(mAppContext.getCacheDir(), "ota_package");
                    otaDir.mkdirs();
                }
                File dest = new File(otaDir, pkg.filename);
                mActivePackageFile = dest;
                ResumableDownloader.downloadWithFallback(
                        pkg.urls, dest, pkg.sizeBytes, pkg.sha256,
                        mPauseRequested, mCancelRequested, (done, total) -> {
                            mProgressPercent = total > 0
                                    ? (int) Math.min(100, (done * 100L) / total) : 0;
                            mStatusMessage = "Downloading (" + mProgressPercent + "%)";
                            notifyListeners();
                        });
                if (mCancelRequested.get()) {
                    dest.delete();
                    mState = State.IDLE;
                    mProgressPercent = 0;
                    mStatusMessage = "Download cancelled.";
                    notifyListeners();
                    return;
                }
                if (mPauseRequested.get()) {
                    mState = State.PAUSED;
                    mStatusMessage = "Download paused at " + mProgressPercent + "% (resumable).";
                    notifyListeners();
                    return;
                }
                // update_engine runs without CAP_DAC_READ_SEARCH/CAP_DAC_OVERRIDE, so the
                // downloaded OTA package must be world-readable (0644) for file:// ingestion.
                dest.setReadable(true, false);
                applyLocalOtaFileInternal(dest);
            } catch (Exception e) {
                Log.e(TAG, "Download/install failed", e);
                mState = State.ERROR;
                mLastError = e.getMessage() != null ? e.getMessage() : e.getClass().getSimpleName();
                mStatusMessage = "Failed: " + mLastError;
                recordHistory("FAILED", mLastError);
                notifyListeners();
            }
        });
    }

    public void applyLocalPackage(File zipFile) {
        mPauseRequested.set(false);
        mCancelRequested.set(false);
        mExecutor.execute(() -> {
            try {
                applyLocalOtaFileInternal(zipFile);
            } catch (Exception e) {
                Log.e(TAG, "Local OTA install failed", e);
                mState = State.ERROR;
                mLastError = e.getMessage() != null ? e.getMessage() : e.getClass().getSimpleName();
                mStatusMessage = "Local install failed: " + mLastError;
                recordHistory("FAILED", "Local: " + mLastError);
                notifyListeners();
            }
        });
    }

    private void applyLocalOtaFileInternal(File zipFile) throws Exception {
        if (mUpdateEngine == null) {
            throw new IllegalStateException("UpdateEngine service not bound");
        }
        // update_engine runs without CAP_DAC_READ_SEARCH/CAP_DAC_OVERRIDE, so the
        // OTA package must be world-readable (0644) for file:// ingestion.
        zipFile.setReadable(true, false);
        mState = State.VERIFYING;
        mStatusMessage = "Inspecting OTA package payload...";
        notifyListeners();
        ResumableDownloader.PayloadInfo info = ResumableDownloader.inspectOtaZip(zipFile);
        mState = State.INSTALLING;
        mProgressPercent = 0;
        mStatusMessage = "Applying OTA payload to inactive slot...";
        notifyListeners();
        mUpdateEngine.applyPayload(
                "file://" + zipFile.getAbsolutePath(),
                info.payloadOffset,
                info.payloadSize,
                info.headerKeyValuePairs);
    }

    public void pause() {
        if (mState == State.DOWNLOADING) {
            mPauseRequested.set(true);
        } else if (mState == State.INSTALLING && mUpdateEngine != null) {
            try {
                mUpdateEngine.suspend();
                mEngineSuspended = true;
                mState = State.PAUSED;
                mStatusMessage = "Installation paused at " + mProgressPercent + "%.";
                notifyListeners();
            } catch (Exception e) {
                Log.e(TAG, "suspend failed", e);
            }
        }
    }

    public void resume() {
        if (mState != State.PAUSED) {
            return;
        }
        if (mEngineSuspended && mUpdateEngine != null) {
            try {
                mUpdateEngine.resume();
                mEngineSuspended = false;
                mState = State.INSTALLING;
                mStatusMessage = "Resuming installation...";
                notifyListeners();
            } catch (Exception e) {
                Log.e(TAG, "resume failed", e);
            }
        } else {
            downloadAndInstall();
        }
    }

    public void cancel() {
        mCancelRequested.set(true);
        mPauseRequested.set(false);
        if (mUpdateEngine != null && (mState == State.INSTALLING || mState == State.PAUSED
                || mState == State.UPDATED_NEED_REBOOT)) {
            try {
                if (mState == State.UPDATED_NEED_REBOOT) {
                    mUpdateEngine.resetStatus();
                } else {
                    mUpdateEngine.cancel();
                }
            } catch (Exception e) {
                Log.w(TAG, "cancel/resetStatus: " + e.getMessage());
            }
        }
        mEngineSuspended = false;
        mState = State.IDLE;
        mProgressPercent = 0;
        mStatusMessage = "Update cancelled.";
        notifyListeners();
    }

    public void restartNow() {
        PowerManager pm = mAppContext.getSystemService(PowerManager.class);
        if (pm != null) {
            pm.reboot("ota");
        }
    }

    private void recordHistory(String status, String detail) {
        try {
            JSONArray arr = new JSONArray(mPrefs.getString(KEY_HISTORY, "[]"));
            JSONObject entry = new JSONObject();
            entry.put("time", nowTimestamp());
            entry.put("status", status);
            entry.put("detail", detail);
            JSONArray updated = new JSONArray();
            updated.put(entry);
            for (int i = 0; i < Math.min(arr.length(), 19); i++) {
                updated.put(arr.get(i));
            }
            mPrefs.edit().putString(KEY_HISTORY, updated.toString()).apply();
        } catch (Exception ignored) {
        }
    }

    private static String nowTimestamp() {
        return new SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US).format(new Date());
    }

    private static String describeErrorCode(int code) {
        switch (code) {
            case UpdateEngine.ErrorCodeConstants.DOWNLOAD_TRANSFER_ERROR:
                return "Network transfer error (code " + code + ")";
            case UpdateEngine.ErrorCodeConstants.PAYLOAD_HASH_MISMATCH_ERROR:
                return "Payload hash mismatch — corrupted package (code " + code + ")";
            case UpdateEngine.ErrorCodeConstants.PAYLOAD_SIZE_MISMATCH_ERROR:
                return "Payload size mismatch (code " + code + ")";
            case UpdateEngine.ErrorCodeConstants.DOWNLOAD_PAYLOAD_VERIFICATION_ERROR:
                return "Payload signature verification failed (code " + code + ")";
            case UpdateEngine.ErrorCodeConstants.PAYLOAD_TIMESTAMP_ERROR:
                return "Downgrade blocked by build timestamp policy (code " + code + ")";
            case UpdateEngine.ErrorCodeConstants.POST_INSTALL_RUNNER_ERROR:
                return "Post-install script failed (code " + code + ")";
            case UpdateEngine.ErrorCodeConstants.NOT_ENOUGH_SPACE:
                return "Insufficient storage space for update (code " + code + ")";
            case UpdateEngine.ErrorCodeConstants.DEVICE_CORRUPTED:
                return "Device partition integrity error (code " + code + ")";
            default:
                return "UpdateEngine error code " + code;
        }
    }
}

// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import android.content.Context;
import android.content.SharedPreferences;
import android.net.LocalServerSocket;
import android.os.Build;
import android.os.PowerManager;
import android.os.SystemClock;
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
    static final List<String> CHANNELS = List.of("stable", "beta", "dev");
    // ps4-abl reports the channel this console is pinned to.
    private static final String PROP_CHANNEL = "ro.boot.ps4.channel";
    // ps4-abl-kexec.rc hands it to ps4-abl at the restart. ps4-abl switches, and
    // erases the user data, only if the new slot carries that channel's key.
    private static final String PROP_REQUEST = "ps4.updater.channel";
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
        CANCELLING,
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
    private final Object mOperationLock = new Object();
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
    /** Channel to move to, or null while this console stays on its own. */
    private volatile String mSwitchTarget;
    private volatile boolean mEngineSuspended = false;
    private boolean mOperationActive;
    // Every Android user runs its own updater process, but all of them write to
    // /data/ota_package and share one update_engine. Only one process can bind
    // this abstract socket name, and the kernel frees it if that process dies.
    private static final String SESSION_LOCK_NAME = "com.ps4.android.updater.session";
    private LocalServerSocket mSessionLock;
    private volatile boolean mEngineApplyStarted;
    // Both the downloader and UpdateEngine can report progress more often than
    // the UI can draw. Cap progress notifications to four per second.
    private long mLastProgressNotifyMs;

    private OtaUpdateManager(Context appContext) {
        mAppContext = appContext;
        Context deCtx = appContext.createDeviceProtectedStorageContext();
        mPrefs = deCtx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        bindUpdateEngine();
    }

    private void bindUpdateEngine() {
        try {
            mUpdateEngine = new UpdateEngine();
            boolean bound = mUpdateEngine.bind(new UpdateEngineCallback() {
                @Override
                public void onStatusUpdate(int status, float percent) {
                    mProgressPercent = Math.round(percent * 100f);
                    boolean progressUpdate = false;
                    synchronized (mOperationLock) {
                        // UpdateEngine can deliver another progress callback after
                        // cancel() has changed the visible state. Keep the
                        // cancellation state until the completion callback decides
                        // whether cancellation or installation actually won.
                        boolean cancelling = mCancelRequested.get()
                                && mState == State.CANCELLING
                                && (status == UpdateEngine.UpdateStatusConstants.DOWNLOADING
                                || status == UpdateEngine.UpdateStatusConstants.VERIFYING
                                || status == UpdateEngine.UpdateStatusConstants.FINALIZING);
                        if (cancelling) {
                            progressUpdate = true;
                        } else switch (status) {
                            case UpdateEngine.UpdateStatusConstants.DOWNLOADING:
                                mOperationActive = true;
                                mState = State.INSTALLING;
                                mStatusMessage = "Installing update (" + mProgressPercent + "%)";
                                progressUpdate = true;
                                break;
                            case UpdateEngine.UpdateStatusConstants.VERIFYING:
                                mOperationActive = true;
                                mState = State.VERIFYING;
                                mStatusMessage = "Verifying updated slot (" + mProgressPercent + "%)";
                                progressUpdate = true;
                                break;
                            case UpdateEngine.UpdateStatusConstants.FINALIZING:
                                mOperationActive = true;
                                mState = State.INSTALLING;
                                mStatusMessage = "Finalizing update (" + mProgressPercent + "%)";
                                progressUpdate = true;
                                break;
                            case UpdateEngine.UpdateStatusConstants.UPDATED_NEED_REBOOT:
                                mState = State.UPDATED_NEED_REBOOT;
                                mProgressPercent = 100;
                                mStatusMessage = "Update ready. Restart to boot the new slot via kexec.";
                                recordHistory("STAGED", Build.DISPLAY + " -> pending reboot");
                                break;
                            case UpdateEngine.UpdateStatusConstants.IDLE:
                                if (!mOperationActive
                                        && (mState == State.INSTALLING || mState == State.VERIFYING)) {
                                    mState = State.IDLE;
                                }
                                break;
                            default:
                                break;
                        }
                    }
                    if (progressUpdate) {
                        notifyProgressListenersThrottled();
                    } else {
                        notifyListeners();
                    }
                }

                @Override
                public void onPayloadApplicationComplete(int errorCode) {
                    synchronized (mOperationLock) {
                        if (errorCode == UpdateEngine.ErrorCodeConstants.SUCCESS) {
                            mState = State.UPDATED_NEED_REBOOT;
                            mProgressPercent = 100;
                            mLastError = "";
                            mStatusMessage = "Update installed to inactive slot. Restart to complete.";
                        } else if (mCancelRequested.get()) {
                            mState = State.IDLE;
                            mProgressPercent = 0;
                            mLastError = "";
                            mStatusMessage = "Update cancelled.";
                        } else {
                            mState = State.ERROR;
                            mLastError = describeErrorCode(errorCode);
                            mStatusMessage = "Update failed: " + mLastError;
                            recordHistory("FAILED", mLastError);
                        }
                        mCancelRequested.set(false);
                        mPauseRequested.set(false);
                        mEngineSuspended = false;
                        mEngineApplyStarted = false;
                        mOperationActive = false;
                        releaseSessionLocked();
                    }
                    notifyListeners();
                }
            });
            if (!bound) {
                mUpdateEngine = null;
                throw new IllegalStateException("UpdateEngine refused callback binding");
            }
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

    private void notifyProgressListenersThrottled() {
        long now = SystemClock.elapsedRealtime();
        synchronized (this) {
            if (now - mLastProgressNotifyMs < 250) {
                return;
            }
            mLastProgressNotifyMs = now;
        }
        notifyListeners();
    }

    private boolean beginOperation(State initialState, String statusMessage,
            State... allowedStates) {
        boolean refused = false;
        synchronized (mOperationLock) {
            if (mOperationActive) {
                return false;
            }
            boolean allowed = false;
            for (State state : allowedStates) {
                if (mState == state) {
                    allowed = true;
                    break;
                }
            }
            if (!allowed) {
                return false;
            }
            if (initialState != State.CHECKING && !acquireSessionLocked()) {
                mLastError = "Another update session is already running on this device.";
                mStatusMessage = mLastError;
                refused = true;
            } else {
                mOperationActive = true;
                mEngineApplyStarted = false;
                mPauseRequested.set(false);
                mCancelRequested.set(false);
                mState = initialState;
                mLastError = "";
                mStatusMessage = statusMessage;
            }
        }
        notifyListeners();
        return !refused;
    }

    /** Takes the device-wide update session. Call with mOperationLock held. */
    private boolean acquireSessionLocked() {
        if (mSessionLock != null) {
            return true;
        }
        try {
            mSessionLock = new LocalServerSocket(SESSION_LOCK_NAME);
            return true;
        } catch (java.io.IOException e) {
            Log.w(TAG, "Update session is held by another process: " + e.getMessage());
            return false;
        }
    }

    /** Releases the device-wide update session. Call with mOperationLock held. */
    private void releaseSessionLocked() {
        if (mSessionLock == null) {
            return;
        }
        try {
            mSessionLock.close();
        } catch (java.io.IOException e) {
            Log.w(TAG, "Could not close the update session: " + e.getMessage());
        }
        mSessionLock = null;
    }

    private void finishOperation() {
        synchronized (mOperationLock) {
            mEngineApplyStarted = false;
            mEngineSuspended = false;
            mOperationActive = false;
            // A paused download still owns its partial file.
            if (mState != State.PAUSED) {
                releaseSessionLocked();
            }
        }
    }

    public State getState() { return mState; }
    public int getProgressPercent() { return mProgressPercent; }
    public String getStatusMessage() { return mStatusMessage; }
    public String getLastError() { return mLastError; }
    public OtaManifest getAvailableManifest() { return mAvailableManifest; }
    public OtaManifest.PackageSpec getSelectedPackage() { return mSelectedPackage; }

    public String getChannel() {
        String pinned = SystemProperties.get(PROP_CHANNEL, "");
        // A console that is not pinned yet keeps the channel chosen in older versions.
        return CHANNELS.contains(pinned) ? pinned : mPrefs.getString(KEY_CHANNEL, "stable");
    }

    public String getSwitchTarget() { return mSwitchTarget; }

    /**
     * Installs the newest build of another channel. The user has agreed to lose
     * all data: the restart into that build erases it.
     */
    public void switchChannel(String target) {
        if (!CHANNELS.contains(target) || target.equals(getChannel())) {
            return;
        }
        if (SystemProperties.get(PROP_CHANNEL, "").isEmpty()) {
            fail("This console's bootloader is too old to change channels. Update it first.");
            return;
        }
        check(target);
    }

    private void fail(String message) {
        synchronized (mOperationLock) {
            if (mOperationActive) {
                return;
            }
            mState = State.ERROR;
            mLastError = message;
            mStatusMessage = message;
        }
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
        if (!ScheduledUpdateReceiver.setScheduledCheckEnabled(mAppContext, enabled) && enabled) {
            mLastError = "Unable to schedule automatic update checks.";
        }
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

    public boolean checkForUpdates() {
        return check(null);
    }

    private boolean check(String switchTarget) {
        final String channel = switchTarget != null ? switchTarget : getChannel();
        if (!beginOperation(State.CHECKING,
                "Checking " + channel + " channel for updates...",
                State.IDLE, State.AVAILABLE, State.ERROR)) {
            return false;
        }
        mSwitchTarget = switchTarget;
        mExecutor.execute(() -> {
            boolean install = false;
            try {
                String url = String.format(Locale.US, getEndpointTemplate(), channel);
                String raw = ResumableDownloader.fetchText(url);
                String pubkey = mAppContext.getString(R.string.ota_manifest_pubkey_pem);
                long minSeq = mPrefs.getLong(KEY_MIN_SEQUENCE + "_" + channel,
                        switchTarget == null ? mPrefs.getLong(KEY_MIN_SEQUENCE, 0L) : 0L);
                boolean allowUnsignedDev = "eng".equals(Build.TYPE)
                        && (pubkey == null || pubkey.trim().isEmpty());
                OtaManifest manifest = OtaManifest.parseAndVerify(
                        raw, pubkey, minSeq, allowUnsignedDev);
                if (!channel.equals(manifest.channel)) {
                    throw new SecurityException("Expected the " + channel
                            + " channel, got " + manifest.channel);
                }
                mPrefs.edit().putLong(KEY_MIN_SEQUENCE + "_" + channel, manifest.sequence).apply();
                if (manifest.isNewerThanInstalled()) {
                    mAvailableManifest = manifest;
                    mSelectedPackage = switchTarget != null
                            ? manifest.fullPackage : manifest.selectBestPackage();
                    install = switchTarget != null;
                    mState = State.AVAILABLE;
                    mStatusMessage = "Update available: " + manifest.buildDisplay
                            + (mSelectedPackage.incremental ? " (Incremental)" : " (Full)");
                } else if (switchTarget != null) {
                    throw new IllegalStateException("The " + channel + " channel has no build newer"
                            + " than this one yet. Nothing was changed.");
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
                mSwitchTarget = null;
            } finally {
                finishOperation();
                notifyListeners();
            }
            if (install) {
                downloadAndInstall();
            }
        });
        return true;
    }

    public void downloadAndInstall() {
        final OtaManifest manifest = mAvailableManifest;
        final OtaManifest.PackageSpec pkg = mSelectedPackage;
        if (pkg == null || !requireUpdateEngineForInstall()
                || !beginOperation(State.DOWNLOADING,
                "Downloading " + pkg.filename + "...", State.AVAILABLE, State.PAUSED)) {
            return;
        }
        mExecutor.execute(() -> {
            boolean engineApplyAccepted = false;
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
                            notifyProgressListenersThrottled();
                        });
                if (mCancelRequested.get()) {
                    dest.delete();
                    mState = State.IDLE;
                    mProgressPercent = 0;
                    mStatusMessage = "Download cancelled.";
                    mCancelRequested.set(false);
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
                if (manifest != null && manifest.loaderPayload != null) {
                    stageLoaderPayloadInternal(otaDir, manifest.loaderPayload);
                }
                applyLocalOtaFileInternal(dest);
                engineApplyAccepted = true;
            } catch (Exception e) {
                if (mCancelRequested.get()) {
                    mState = State.IDLE;
                    mProgressPercent = 0;
                    mLastError = "";
                    mStatusMessage = "Update cancelled.";
                    mCancelRequested.set(false);
                } else {
                    Log.e(TAG, "Download/install failed", e);
                    mState = State.ERROR;
                    mLastError = e.getMessage() != null ? e.getMessage() : e.getClass().getSimpleName();
                    mStatusMessage = "Failed: " + mLastError;
                    recordHistory("FAILED", mLastError);
                }
                notifyListeners();
            } finally {
                if (!engineApplyAccepted) {
                    finishOperation();
                }
            }
        });
    }

    public void applyLocalPackage(File zipFile) {
        if (!requireUpdateEngineForInstall()
                || !beginOperation(State.VERIFYING, "Inspecting local OTA package...",
                State.IDLE, State.AVAILABLE, State.ERROR)) {
            return;
        }
        mSwitchTarget = null;
        mExecutor.execute(() -> {
            boolean engineApplyAccepted = false;
            try {
                applyLocalOtaFileInternal(zipFile);
                engineApplyAccepted = true;
            } catch (Exception e) {
                if (mCancelRequested.get()) {
                    mState = State.IDLE;
                    mProgressPercent = 0;
                    mLastError = "";
                    mStatusMessage = "Update cancelled.";
                    mCancelRequested.set(false);
                } else {
                    Log.e(TAG, "Local OTA install failed", e);
                    mState = State.ERROR;
                    mLastError = e.getMessage() != null ? e.getMessage() : e.getClass().getSimpleName();
                    mStatusMessage = "Local install failed: " + mLastError;
                    recordHistory("FAILED", "Local: " + mLastError);
                }
                notifyListeners();
            } finally {
                if (!engineApplyAccepted) {
                    finishOperation();
                }
            }
        });
    }

    private boolean requireUpdateEngineForInstall() {
        if (mUpdateEngine != null) {
            return true;
        }
        synchronized (mOperationLock) {
            if (mOperationActive) {
                return false;
            }
            mState = State.ERROR;
            mLastError = "UpdateEngine service is not bound.";
            mStatusMessage = "Cannot install update: " + mLastError;
        }
        notifyListeners();
        return false;
    }

    private void stageLoaderPayloadInternal(File otaDir, OtaManifest.LoaderPayloadSpec lp)
            throws Exception {
        mStatusMessage = "Downloading matching ELF loader (" + lp.filename + ")...";
        notifyListeners();
        File pending = new File(otaDir, "googlebook-loader.elf.pending");
        ResumableDownloader.downloadWithFallback(
                lp.urls, pending, lp.sizeBytes, lp.sha256,
                mPauseRequested, mCancelRequested, (done, total) -> {});
        if (mCancelRequested.get() || mPauseRequested.get()) {
            throw new java.io.IOException("Loader download interrupted");
        }
        byte[] magic = new byte[4];
        try (java.io.FileInputStream fis = new java.io.FileInputStream(pending)) {
            if (fis.read(magic) != 4 || magic[0] != 0x7f || magic[1] != 'E'
                    || magic[2] != 'L' || magic[3] != 'F') {
                pending.delete();
                throw new SecurityException("Downloaded loader payload is not a valid ELF binary");
            }
        }
        pending.setReadable(true, false);
        File shaFile = new File(otaDir, "googlebook-loader.elf.sha256");
        try (java.io.FileOutputStream fos = new java.io.FileOutputStream(shaFile)) {
            fos.write((lp.sha256 + "  " + lp.filename + "\n")
                    .getBytes(java.nio.charset.StandardCharsets.UTF_8));
        }
        shaFile.setReadable(true, false);
        File targetFile = new File(otaDir, "googlebook-loader.elf.target");
        try (java.io.FileOutputStream fos = new java.io.FileOutputStream(targetFile)) {
            fos.write((lp.internalPath + "\n")
                    .getBytes(java.nio.charset.StandardCharsets.UTF_8));
        }
        targetFile.setReadable(true, false);
        Log.i(TAG, "Staged verified ELF loader " + lp.filename + " for " + lp.internalPath);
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
        if (mCancelRequested.get()) {
            throw new java.io.IOException("Update cancelled");
        }
        ResumableDownloader.PayloadInfo info = ResumableDownloader.inspectOtaZip(zipFile);
        // update_verifier reads these blocks on the first start of the new slot.
        ResumableDownloader.stageCareMap(zipFile, new File("/data/ota_package"));
        if (mCancelRequested.get()) {
            throw new java.io.IOException("Update cancelled");
        }
        mState = State.INSTALLING;
        mProgressPercent = 0;
        mStatusMessage = "Applying OTA payload to inactive slot...";
        notifyListeners();
        synchronized (mOperationLock) {
            if (mCancelRequested.get()) {
                throw new java.io.IOException("Update cancelled");
            }
            mEngineApplyStarted = true;
        }
        // Empty for a normal update, so that an abandoned switch is forgotten.
        String target = mSwitchTarget;
        SystemProperties.set(PROP_REQUEST, target != null ? target : "");
        try {
            mUpdateEngine.applyPayload(
                    "file://" + zipFile.getAbsolutePath(),
                    info.payloadOffset,
                    info.payloadSize,
                    info.headerKeyValuePairs);
        } catch (RuntimeException e) {
            synchronized (mOperationLock) {
                mEngineApplyStarted = false;
            }
            throw e;
        }
        if (mCancelRequested.get()) {
            try {
                mUpdateEngine.cancel();
            } catch (RuntimeException e) {
                Log.w(TAG, "cancel after applyPayload: " + e.getMessage());
            }
        }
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
            // A paused downloader has returned from its worker but intentionally
            // kept the operation reservation so another update cannot start.
            // Release it here; downloadAndInstall immediately reacquires the
            // reservation while preserving the partial file for HTTP Range resume.
            finishOperation();
            downloadAndInstall();
        }
    }

    public void cancel() {
        State state = mState;
        if (state == State.DOWNLOADING) {
            mCancelRequested.set(true);
            mPauseRequested.set(false);
            mState = State.CANCELLING;
            mStatusMessage = "Cancelling download...";
            notifyListeners();
            return;
        }
        if (state == State.PAUSED && !mEngineSuspended) {
            mCancelRequested.set(false);
            mPauseRequested.set(false);
            File active = mActivePackageFile;
            if (active != null) {
                active.delete();
            }
            mState = State.IDLE;
            mProgressPercent = 0;
            mStatusMessage = "Update cancelled.";
            finishOperation();
            notifyListeners();
            return;
        }
        if (state == State.UPDATED_NEED_REBOOT && mUpdateEngine != null) {
            try {
                mUpdateEngine.resetStatus();
                mState = State.IDLE;
                mProgressPercent = 0;
                mStatusMessage = "Staged update cancelled.";
                mSwitchTarget = null;
                SystemProperties.set(PROP_REQUEST, "");
            } catch (Exception e) {
                mLastError = "Unable to cancel staged update: " + e.getMessage();
                mStatusMessage = mLastError;
            }
            notifyListeners();
            return;
        }
        if (state == State.INSTALLING || state == State.VERIFYING
                || (state == State.PAUSED && mEngineSuspended)) {
            mCancelRequested.set(true);
            mPauseRequested.set(false);
            mState = State.CANCELLING;
            mStatusMessage = "Cancelling update...";
            notifyListeners();
            if (mEngineApplyStarted && mUpdateEngine != null) {
                try {
                    mUpdateEngine.cancel();
                } catch (RuntimeException e) {
                    synchronized (mOperationLock) {
                        if (mState == State.CANCELLING) {
                            mCancelRequested.set(false);
                            mState = state;
                            mStatusMessage = "Cancel failed: " + e.getMessage();
                        }
                    }
                    notifyListeners();
                }
            }
            return;
        }
    }

    public void restartNow() {
        if (mState != State.UPDATED_NEED_REBOOT) {
            Log.w(TAG, "Ignoring reboot request without a staged update");
            return;
        }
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

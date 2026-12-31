// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.micmessage;

import android.app.Application;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.content.pm.PackageManager;
import android.media.AudioDeviceCallback;
import android.media.AudioDeviceInfo;
import android.media.AudioManager;
import android.media.AudioRecordingConfiguration;
import android.os.Handler;
import android.os.Looper;
import android.os.UserHandle;
import android.util.ArrayMap;
import android.util.Log;

import java.util.List;
import java.util.Map;

/**
 * Asks for a microphone while an app records without one.
 *
 * The console has no microphone. The audio HAL gives such an app silence, so it keeps running,
 * and moves the recording to a microphone when one connects. This process only tells the user.
 */
public final class MicrophoneMessage extends Application {
    private static final String TAG = "Ps4MicMessage";
    private static final String CHANNEL = "microphone";
    /** A recording that has just started, or is moving to another device, has no device yet. */
    private static final long SETTLE_MS = 1500;

    private final Handler mHandler = new Handler(Looper.getMainLooper());
    private final Runnable mCheck = this::check;
    /** Recordings the user has been told about: audio session to the user who sees the message. */
    private final Map<Integer, UserHandle> mShown = new ArrayMap<>();
    private AudioManager mAudio;
    private NotificationManager mNotifications;

    @Override
    public void onCreate() {
        super.onCreate();
        mAudio = getSystemService(AudioManager.class);
        mNotifications = getSystemService(NotificationManager.class);
        mAudio.registerAudioRecordingCallback(new AudioManager.AudioRecordingCallback() {
            @Override
            public void onRecordingConfigChanged(List<AudioRecordingConfiguration> configs) {
                checkSoon();
            }
        }, mHandler);
        mAudio.registerAudioDeviceCallback(new AudioDeviceCallback() {
            @Override
            public void onAudioDevicesAdded(AudioDeviceInfo[] devices) {
                checkSoon();
            }

            @Override
            public void onAudioDevicesRemoved(AudioDeviceInfo[] devices) {
                checkSoon();
            }
        }, mHandler);
    }

    private void checkSoon() {
        mHandler.removeCallbacks(mCheck);
        mHandler.postDelayed(mCheck, SETTLE_MS);
    }

    private void check() {
        final Map<Integer, AudioRecordingConfiguration> silent = new ArrayMap<>();
        for (AudioRecordingConfiguration config : mAudio.getActiveRecordingConfigurations()) {
            // Android already mutes apps in the background. The stand-in for the missing
            // microphone has no public device type, so the recording has no device.
            if (!config.isClientSilenced() && config.getAudioDevice() == null) {
                silent.put(config.getClientAudioSessionId(), config);
            }
        }
        mShown.entrySet().removeIf(shown -> {
            if (silent.containsKey(shown.getKey())) return false;
            mNotifications.cancelAsUser(TAG, shown.getKey(), shown.getValue());
            return true;
        });
        // One message for each recording. It does not return after the user removes it.
        silent.forEach((session, config) -> {
            if (!mShown.containsKey(session)) show(session, config);
        });
    }

    private void show(int session, AudioRecordingConfiguration config) {
        final UserHandle user = UserHandle.getUserHandleForUid(config.getClientUid());
        Log.i(TAG, config.getClientPackageName() + " records without a microphone");
        final String text = getString(R.string.text, label(config, user));
        final NotificationChannel channel = new NotificationChannel(
                CHANNEL, getString(R.string.app_name), NotificationManager.IMPORTANCE_HIGH);
        channel.setSound(null, null);
        mNotifications.createNotificationChannel(channel);
        mNotifications.notifyAsUser(TAG, session, new Notification.Builder(this, CHANNEL)
                .setSmallIcon(R.drawable.ic_mic_missing)
                .setContentTitle(getString(R.string.title))
                .setContentText(text)
                .setStyle(new Notification.BigTextStyle().bigText(text))
                .setCategory(Notification.CATEGORY_ERROR)
                .build(), user);
        mShown.put(session, user);
    }

    private CharSequence label(AudioRecordingConfiguration config, UserHandle user) {
        try {
            final PackageManager pm = getPackageManager();
            return pm.getApplicationInfoAsUser(config.getClientPackageName(), 0, user)
                    .loadLabel(pm);
        } catch (PackageManager.NameNotFoundException e) {
            return getString(R.string.some_app);
        }
    }
}

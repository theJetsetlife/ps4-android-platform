// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemProperties;
import android.text.InputType;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.View;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import java.io.File;
import java.util.List;
import java.util.Locale;

/**
 * Native Android Settings -> System -> System update screen for PS4 Android.
 */
public final class MainActivity extends Activity implements OtaUpdateManager.Listener {
    /** Taps on the build details that show the channel switch, as for developer options. */
    private static final int TAPS_TO_SHOW_CHANNELS = 7;

    private OtaUpdateManager mManager;
    private TextView mDeviceInfo;
    private TextView mStatusView;
    private TextView mAvailableView;
    private TextView mErrorView;
    private TextView mHistoryView;
    private ProgressBar mProgressBar;
    private LinearLayout mAvailableCard;
    private LinearLayout mErrorCard;
    private LinearLayout mInstallActionsRow;
    private LinearLayout mRestartActionsRow;
    private Button mBtnCheck;
    private Button mBtnDownloadInstall;
    private Button mBtnPauseResume;
    private Button mBtnCancel;
    private Button mBtnLocal;
    private Button mBtnRestartNow;
    private Button mBtnRestartLater;
    private String mRenderedHistory;
    private LinearLayout mChannelCard;
    private int mBuildTaps;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        mManager = OtaUpdateManager.get(this);

        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(24);
        root.setPadding(pad, pad, pad, pad);
        scroll.addView(root);

        TextView title = new TextView(this);
        title.setText("System update");
        title.setTextSize(28f);
        title.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        root.addView(title);

        TextView subtitle = new TextView(this);
        subtitle.setText("Check for updates, review the release, and manage installation.");
        subtitle.setTextSize(14f);
        subtitle.setTextColor(themeColor(android.R.attr.textColorSecondary, 0xFF777777));
        LinearLayout.LayoutParams subtitleParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        subtitleParams.topMargin = dp(4);
        subtitleParams.bottomMargin = dp(20);
        root.addView(subtitle, subtitleParams);

        LinearLayout deviceCard = addCard(root);
        addSectionLabel(deviceCard, "CURRENT BUILD");
        mDeviceInfo = new TextView(this);
        mDeviceInfo.setTextSize(14f);
        mDeviceInfo.setLineSpacing(dp(3), 1f);
        mDeviceInfo.setText(buildDeviceSummary());
        deviceCard.addView(mDeviceInfo);
        deviceCard.setOnClickListener(v -> {
            if (++mBuildTaps >= TAPS_TO_SHOW_CHANNELS) {
                mChannelCard.setVisibility(View.VISIBLE);
            }
        });

        LinearLayout statusCard = addCard(root);
        addSectionLabel(statusCard, "UPDATE STATUS");
        mStatusView = new TextView(this);
        mStatusView.setTextSize(19f);
        mStatusView.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        mStatusView.setPadding(0, dp(4), 0, dp(8));
        statusCard.addView(mStatusView);

        mProgressBar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        mProgressBar.setMax(100);
        mProgressBar.setVisibility(View.GONE);
        statusCard.addView(mProgressBar, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(8)));

        mAvailableCard = addCard(root);
        mAvailableCard.setVisibility(View.GONE);
        addSectionLabel(mAvailableCard, "AVAILABLE UPDATE");
        mAvailableView = new TextView(this);
        mAvailableView.setTextSize(14f);
        mAvailableView.setLineSpacing(dp(3), 1f);
        mAvailableCard.addView(mAvailableView);

        mErrorCard = addCard(root);
        mErrorCard.setVisibility(View.GONE);
        mErrorView = new TextView(this);
        mErrorView.setTextColor(themeColor(android.R.attr.colorError, 0xFFB3261E));
        mErrorView.setTextSize(14f);
        mErrorCard.addView(mErrorView);

        addSectionLabel(root, "ACTIONS");

        mBtnCheck = addFullWidthButton(root, "Check for updates", v -> {
            Intent svc = new Intent(this, OtaForegroundService.class);
            svc.setAction(OtaForegroundService.ACTION_CHECK);
            startForegroundService(svc);
        });
        mBtnDownloadInstall = addFullWidthButton(root, "Download and install", v -> {
            Intent svc = new Intent(this, OtaForegroundService.class);
            svc.setAction(OtaForegroundService.ACTION_DOWNLOAD_INSTALL);
            startForegroundService(svc);
        });

        mInstallActionsRow = addActionRow(root);
        mBtnPauseResume = addButton(mInstallActionsRow, "Pause", v -> {
            if (mManager.getState() == OtaUpdateManager.State.PAUSED) {
                mManager.resume();
            } else {
                mManager.pause();
            }
        });
        mBtnCancel = addButton(mInstallActionsRow, "Cancel", v -> mManager.cancel());

        mRestartActionsRow = addActionRow(root);

        mBtnRestartNow = addButton(mRestartActionsRow, "Restart now", v -> mManager.restartNow());
        mBtnRestartLater = addButton(mRestartActionsRow, "Restart later", v -> finish());
        mBtnLocal = addFullWidthButton(root, "Install local package", v -> promptLocalPackage());

        addSectionLabel(root, "UPDATE PREFERENCES");
        LinearLayout preferencesCard = addCard(root);
        Switch schedSwitch = new Switch(this);
        schedSwitch.setText("Automatically check for updates");
        schedSwitch.setChecked(mManager.isScheduledInstallEnabled());
        schedSwitch.setOnCheckedChangeListener((b, checked) ->
                mManager.setScheduledInstallEnabled(checked));
        addPreferenceSwitch(preferencesCard, schedSwitch);

        mChannelCard = addCard(root);
        mChannelCard.setVisibility(View.GONE);
        addSectionLabel(mChannelCard, "RELEASE CHANNEL (DEVELOPERS)");
        TextView channelInfo = new TextView(this);
        channelInfo.setText("This console is on the " + mManager.getChannel() + " channel. Each"
                + " channel is signed with its own key, so changing it erases all data.");
        mChannelCard.addView(channelInfo);
        for (String channel : OtaUpdateManager.CHANNELS) {
            if (!channel.equals(mManager.getChannel())) {
                addFullWidthButton(mChannelCard, "Switch to " + channel,
                        v -> confirmChannelSwitch(channel));
            }
        }

        LinearLayout historyCard = addCard(root);
        addSectionLabel(historyCard, "UPDATE HISTORY");
        mHistoryView = new TextView(this);
        mHistoryView.setTextSize(13f);
        mHistoryView.setLineSpacing(dp(3), 1f);
        historyCard.addView(mHistoryView);

        setContentView(scroll);
    }

    @Override
    protected void onStart() {
        super.onStart();
        mManager.addListener(this);
    }

    @Override
    protected void onStop() {
        mManager.removeListener(this);
        super.onStop();
    }

    @Override
    public void onStateChanged(OtaUpdateManager mgr) {
        runOnUiThread(() -> render(mgr));
    }

    private void render(OtaUpdateManager mgr) {
        OtaUpdateManager.State st = mgr.getState();
        mStatusView.setText(mgr.getStatusMessage());

        boolean showProgress = st == OtaUpdateManager.State.DOWNLOADING
                || st == OtaUpdateManager.State.INSTALLING
                || st == OtaUpdateManager.State.VERIFYING
                || st == OtaUpdateManager.State.PAUSED
                || st == OtaUpdateManager.State.CANCELLING;
        mProgressBar.setVisibility(showProgress ? View.VISIBLE : View.GONE);
        mProgressBar.setProgress(mgr.getProgressPercent());

        OtaManifest mf = mgr.getAvailableManifest();
        OtaManifest.PackageSpec pkg = mgr.getSelectedPackage();
        if (mf != null && pkg != null) {
            mAvailableCard.setVisibility(View.VISIBLE);
            mAvailableView.setText(String.format(Locale.US,
                    "Available version: %s (%s)\n"
                            + "Security patch: %s\n"
                            + "Package: %s (%.1f MiB)\n\n"
                            + "Release notes:\n%s",
                    mf.releaseVersion, mf.buildDisplay, mf.securityPatch,
                    pkg.incremental ? "Incremental OTA" : "Full OTA",
                    pkg.sizeBytes / (1024.0 * 1024.0),
                    mf.releaseNotes.isEmpty() ? "(no release notes)" : mf.releaseNotes));
        } else {
            mAvailableCard.setVisibility(View.GONE);
        }

        String err = mgr.getLastError();
        mErrorCard.setVisibility(err != null && !err.isEmpty() ? View.VISIBLE : View.GONE);
        mErrorView.setText(err);

        mBtnCheck.setEnabled(st == OtaUpdateManager.State.IDLE
                || st == OtaUpdateManager.State.AVAILABLE
                || st == OtaUpdateManager.State.ERROR);
        mBtnDownloadInstall.setVisibility(st == OtaUpdateManager.State.AVAILABLE
                ? View.VISIBLE : View.GONE);
        boolean isInFlight = st == OtaUpdateManager.State.DOWNLOADING
                || st == OtaUpdateManager.State.INSTALLING
                || st == OtaUpdateManager.State.VERIFYING
                || st == OtaUpdateManager.State.PAUSED
                || st == OtaUpdateManager.State.CANCELLING;
        boolean canPauseResume = st == OtaUpdateManager.State.DOWNLOADING
                || st == OtaUpdateManager.State.INSTALLING
                || st == OtaUpdateManager.State.PAUSED;
        mInstallActionsRow.setVisibility((canPauseResume || st == OtaUpdateManager.State.VERIFYING)
                ? View.VISIBLE : View.GONE);
        mBtnPauseResume.setVisibility(canPauseResume ? View.VISIBLE : View.GONE);
        mBtnPauseResume.setText(st == OtaUpdateManager.State.PAUSED ? "Resume" : "Pause");
        mBtnCancel.setVisibility(isInFlight && st != OtaUpdateManager.State.CANCELLING
                ? View.VISIBLE : View.GONE);
        boolean needsRestart = st == OtaUpdateManager.State.UPDATED_NEED_REBOOT;
        mRestartActionsRow.setVisibility(needsRestart ? View.VISIBLE : View.GONE);
        mBtnRestartNow.setVisibility(needsRestart ? View.VISIBLE : View.GONE);
        mBtnRestartNow.setText(mgr.getSwitchTarget() != null ? "Erase and restart" : "Restart now");
        mBtnRestartLater.setVisibility(needsRestart ? View.VISIBLE : View.GONE);
        mBtnLocal.setEnabled(st == OtaUpdateManager.State.IDLE
                || st == OtaUpdateManager.State.AVAILABLE
                || st == OtaUpdateManager.State.ERROR);

        StringBuilder hist = new StringBuilder();
        hist.append("Last successful update: ").append(mgr.getLastSuccessfulUpdate()).append("\n");
        hist.append("Endpoint: ").append(mgr.getEndpointTemplate()).append("\n\n");
        hist.append("Update history:\n");
        List<String> rows = mgr.getUpdateHistory();
        if (rows.isEmpty()) {
            hist.append("  (no updates recorded yet)");
        } else {
            for (String row : rows) {
                hist.append("  • ").append(row).append("\n");
            }
        }
        String history = hist.toString();
        if (!history.equals(mRenderedHistory)) {
            mRenderedHistory = history;
            mHistoryView.setText(history);
        }
    }

    private String buildDeviceSummary() {
        String slot = SystemProperties.get("ro.boot.slot_suffix", "_a");
        String vb = SystemProperties.get("ro.boot.verifiedbootstate", "unknown");
        String bl = SystemProperties.get("ro.boot.ps4.bootloader_version",
                SystemProperties.get("ro.boot.bootloader", "ps4-abl"));
        return String.format(Locale.US,
                "Android version: %s (API %d)\n"
                        + "Build number: %s\n"
                        + "Security patch level: %s\n"
                        + "Active A/B slot: %s   Bootloader: %s   Verified Boot: %s",
                Build.VERSION.RELEASE, Build.VERSION.SDK_INT,
                Build.DISPLAY, Build.VERSION.SECURITY_PATCH,
                slot, bl, vb);
    }

    private void confirmChannelSwitch(String channel) {
        new AlertDialog.Builder(this)
                .setTitle("Erase everything and switch to " + channel + "?")
                .setMessage("The newest " + channel + " build is downloaded and installed. When the"
                        + " console restarts, all apps, accounts, files and settings on it are"
                        + " erased. This cannot be undone. Going back erases everything again.")
                .setPositiveButton("Erase and switch", (d, w) -> {
                    Intent svc = new Intent(this, OtaForegroundService.class);
                    svc.setAction(OtaForegroundService.ACTION_SWITCH_CHANNEL);
                    svc.putExtra(OtaForegroundService.EXTRA_CHANNEL, channel);
                    startForegroundService(svc);
                })
                .setNegativeButton("Cancel", null)
                .show();
    }

    private void promptLocalPackage() {
        EditText input = new EditText(this);
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        input.setText("/data/ota_package/update.zip");
        new AlertDialog.Builder(this)
                .setTitle("Install local OTA package")
                .setMessage("Enter path to a signed A/B OTA ZIP package:")
                .setView(input)
                .setPositiveButton("Install", (d, w) -> {
                    String path = input.getText().toString().trim();
                    Intent svc = new Intent(this, OtaForegroundService.class);
                    svc.setAction(OtaForegroundService.ACTION_INSTALL_LOCAL);
                    svc.putExtra(OtaForegroundService.EXTRA_LOCAL_PATH, path);
                    startForegroundService(svc);
                })
                .setNegativeButton("Cancel", null)
                .show();
    }

    private LinearLayout addCard(LinearLayout parent) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(18), dp(16), dp(18), dp(16));
        GradientDrawable background = new GradientDrawable();
        background.setColor(themeColor(android.R.attr.colorBackgroundFloating, 0xFFF4F4F4));
        background.setCornerRadius(dp(16));
        card.setBackground(background);
        card.setElevation(dp(1));
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        params.bottomMargin = dp(16);
        parent.addView(card, params);
        return card;
    }

    private void addSectionLabel(LinearLayout parent, String label) {
        TextView heading = new TextView(this);
        heading.setText(label);
        heading.setTextSize(12f);
        heading.setLetterSpacing(0.08f);
        heading.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        heading.setTextColor(themeColor(android.R.attr.textColorSecondary, 0xFF777777));
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        params.bottomMargin = dp(10);
        parent.addView(heading, params);
    }

    private LinearLayout addActionRow(LinearLayout parent) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        params.bottomMargin = dp(8);
        parent.addView(row, params);
        return row;
    }

    private Button addFullWidthButton(LinearLayout parent, String label,
            View.OnClickListener click) {
        Button button = new Button(this);
        button.setText(label);
        button.setOnClickListener(click);
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        params.bottomMargin = dp(8);
        parent.addView(button, params);
        return button;
    }

    private Button addButton(LinearLayout row, String label, View.OnClickListener click) {
        Button b = new Button(this);
        b.setText(label);
        b.setOnClickListener(click);
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        params.setMargins(dp(4), 0, dp(4), 0);
        row.addView(b, params);
        return b;
    }

    private void addPreferenceSwitch(LinearLayout parent, Switch preferenceSwitch) {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        params.topMargin = dp(8);
        parent.addView(preferenceSwitch, params);
    }

    private int themeColor(int attribute, int fallback) {
        TypedValue value = new TypedValue();
        if (!getTheme().resolveAttribute(attribute, value, true)) {
            return fallback;
        }
        if (value.resourceId != 0) {
            try {
                return getColor(value.resourceId);
            } catch (RuntimeException ignored) {
                return fallback;
            }
        }
        return value.data;
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}

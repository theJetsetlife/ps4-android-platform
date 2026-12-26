// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemProperties;
import android.text.InputType;
import android.view.View;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.Switch;
import android.widget.TextView;
import java.io.File;
import java.util.List;
import java.util.Locale;

/**
 * Native Android Settings -> System -> System update screen for PS4 Android.
 */
public final class MainActivity extends Activity implements OtaUpdateManager.Listener {
    private static final String[] CHANNELS = {"stable", "beta", "dev"};

    private OtaUpdateManager mManager;
    private TextView mDeviceInfo;
    private TextView mStatusView;
    private TextView mAvailableView;
    private TextView mErrorView;
    private TextView mHistoryView;
    private ProgressBar mProgressBar;
    private Button mBtnCheck;
    private Button mBtnDownloadInstall;
    private Button mBtnPauseResume;
    private Button mBtnCancel;
    private Button mBtnLocal;
    private Button mBtnRestartNow;
    private Button mBtnRestartLater;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        mManager = OtaUpdateManager.get(this);

        ScrollView scroll = new ScrollView(this);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(24);
        root.setPadding(pad, pad, pad, pad);
        scroll.addView(root);

        TextView title = new TextView(this);
        title.setText("System update");
        title.setTextSize(26f);
        root.addView(title);

        mDeviceInfo = new TextView(this);
        mDeviceInfo.setPadding(0, dp(12), 0, dp(12));
        mDeviceInfo.setText(buildDeviceSummary());
        root.addView(mDeviceInfo);

        mStatusView = new TextView(this);
        mStatusView.setTextSize(17f);
        mStatusView.setPadding(0, dp(8), 0, dp(8));
        root.addView(mStatusView);

        mProgressBar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        mProgressBar.setMax(100);
        mProgressBar.setVisibility(View.GONE);
        root.addView(mProgressBar);

        mAvailableView = new TextView(this);
        mAvailableView.setPadding(0, dp(8), 0, dp(8));
        mAvailableView.setVisibility(View.GONE);
        root.addView(mAvailableView);

        mErrorView = new TextView(this);
        mErrorView.setTextColor(0xFFEF4444);
        mErrorView.setPadding(0, dp(4), 0, dp(8));
        mErrorView.setVisibility(View.GONE);
        root.addView(mErrorView);

        LinearLayout actions = new LinearLayout(this);
        actions.setOrientation(LinearLayout.HORIZONTAL);
        root.addView(actions);

        mBtnCheck = addButton(actions, "Check for updates", v -> {
            Intent svc = new Intent(this, OtaForegroundService.class);
            svc.setAction(OtaForegroundService.ACTION_CHECK);
            startForegroundService(svc);
        });
        mBtnDownloadInstall = addButton(actions, "Download and install", v -> {
            Intent svc = new Intent(this, OtaForegroundService.class);
            svc.setAction(OtaForegroundService.ACTION_DOWNLOAD_INSTALL);
            startForegroundService(svc);
        });
        mBtnPauseResume = addButton(actions, "Pause", v -> {
            if (mManager.getState() == OtaUpdateManager.State.PAUSED) {
                mManager.resume();
            } else {
                mManager.pause();
            }
        });
        mBtnCancel = addButton(actions, "Cancel", v -> mManager.cancel());

        LinearLayout restartRow = new LinearLayout(this);
        restartRow.setOrientation(LinearLayout.HORIZONTAL);
        root.addView(restartRow);

        mBtnRestartNow = addButton(restartRow, "Restart now", v -> mManager.restartNow());
        mBtnRestartLater = addButton(restartRow, "Restart later", v -> finish());
        mBtnLocal = addButton(restartRow, "Install local package", v -> promptLocalPackage());

        // Channel + Endpoint + Scheduled install controls
        TextView cfgHeader = new TextView(this);
        cfgHeader.setText("\nUpdate preferences");
        cfgHeader.setTextSize(18f);
        root.addView(cfgHeader);

        Spinner channelSpinner = new Spinner(this);
        channelSpinner.setAdapter(new ArrayAdapter<>(
                this, android.R.layout.simple_spinner_dropdown_item, CHANNELS));
        String curChannel = mManager.getChannel();
        for (int i = 0; i < CHANNELS.length; i++) {
            if (CHANNELS[i].equals(curChannel)) {
                channelSpinner.setSelection(i);
            }
        }
        channelSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int pos, long id) {
                mManager.setChannel(CHANNELS[pos]);
            }
            @Override
            public void onNothingSelected(AdapterView<?> parent) {}
        });
        root.addView(channelSpinner);

        Switch schedSwitch = new Switch(this);
        schedSwitch.setText("Automatically check and schedule updates");
        schedSwitch.setChecked(mManager.isScheduledInstallEnabled());
        schedSwitch.setOnCheckedChangeListener((b, checked) ->
                mManager.setScheduledInstallEnabled(checked));
        root.addView(schedSwitch);

        Button btnEndpoint = new Button(this);
        btnEndpoint.setText("Configure OTA endpoint");
        btnEndpoint.setOnClickListener(v -> promptEndpoint());
        root.addView(btnEndpoint);

        mHistoryView = new TextView(this);
        mHistoryView.setPadding(0, dp(16), 0, dp(16));
        root.addView(mHistoryView);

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
                || st == OtaUpdateManager.State.PAUSED;
        mProgressBar.setVisibility(showProgress ? View.VISIBLE : View.GONE);
        mProgressBar.setProgress(mgr.getProgressPercent());

        OtaManifest mf = mgr.getAvailableManifest();
        OtaManifest.PackageSpec pkg = mgr.getSelectedPackage();
        if (mf != null && pkg != null) {
            mAvailableView.setVisibility(View.VISIBLE);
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
            mAvailableView.setVisibility(View.GONE);
        }

        String err = mgr.getLastError();
        mErrorView.setVisibility(err != null && !err.isEmpty() ? View.VISIBLE : View.GONE);
        mErrorView.setText(err);

        mBtnCheck.setEnabled(st == OtaUpdateManager.State.IDLE
                || st == OtaUpdateManager.State.AVAILABLE
                || st == OtaUpdateManager.State.ERROR);
        mBtnDownloadInstall.setVisibility(st == OtaUpdateManager.State.AVAILABLE
                ? View.VISIBLE : View.GONE);
        mBtnPauseResume.setVisibility((st == OtaUpdateManager.State.DOWNLOADING
                || st == OtaUpdateManager.State.INSTALLING
                || st == OtaUpdateManager.State.PAUSED) ? View.VISIBLE : View.GONE);
        mBtnPauseResume.setText(st == OtaUpdateManager.State.PAUSED ? "Resume" : "Pause");
        mBtnCancel.setVisibility((st == OtaUpdateManager.State.DOWNLOADING
                || st == OtaUpdateManager.State.INSTALLING
                || st == OtaUpdateManager.State.PAUSED) ? View.VISIBLE : View.GONE);
        mBtnRestartNow.setVisibility(st == OtaUpdateManager.State.UPDATED_NEED_REBOOT
                ? View.VISIBLE : View.GONE);
        mBtnRestartLater.setVisibility(st == OtaUpdateManager.State.UPDATED_NEED_REBOOT
                ? View.VISIBLE : View.GONE);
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
        mHistoryView.setText(hist.toString());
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

    private void promptEndpoint() {
        EditText input = new EditText(this);
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        input.setText(mManager.getEndpointTemplate());
        new AlertDialog.Builder(this)
                .setTitle("OTA Manifest Endpoint URL")
                .setMessage("Use %s as the channel placeholder (stable/beta/dev).")
                .setView(input)
                .setPositiveButton("Save", (d, w) ->
                        mManager.setEndpointTemplate(input.getText().toString()))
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
                    File f = new File(input.getText().toString().trim());
                    mManager.applyLocalPackage(f);
                })
                .setNegativeButton("Cancel", null)
                .show();
    }

    private Button addButton(LinearLayout row, String label, View.OnClickListener click) {
        Button b = new Button(this);
        b.setText(label);
        b.setOnClickListener(click);
        row.addView(b);
        return b;
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}

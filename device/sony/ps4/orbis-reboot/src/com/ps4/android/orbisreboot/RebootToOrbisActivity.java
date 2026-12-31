// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.orbisreboot;

import android.app.Activity;
import android.app.AlertDialog;
import android.os.Bundle;
import android.os.PowerManager;
import android.util.Log;
import android.widget.Toast;

/**
 * Prompts for confirmation and performs a clean Android shutdown followed by a
 * PS4 hardware reset into Orbis OS (reboot reason "orbis").
 */
public final class RebootToOrbisActivity extends Activity {
    private static final String TAG = "Ps4RebootToOrbis";
    private static final String REBOOT_REASON_ORBIS = "orbis";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        DesktopIconJob.schedule(this);

        new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle(R.string.dialog_title)
                .setMessage(R.string.dialog_message)
                .setIcon(R.drawable.ic_orbis_reboot)
                .setPositiveButton(R.string.btn_reboot, (dialog, which) -> triggerOrbisReboot())
                .setNegativeButton(R.string.btn_cancel, (dialog, which) -> finish())
                .setOnCancelListener(dialog -> finish())
                .show();
    }

    private void triggerOrbisReboot() {
        Toast.makeText(this, R.string.rebooting_toast, Toast.LENGTH_SHORT).show();
        final PowerManager pm = getSystemService(PowerManager.class);
        if (pm == null) {
            Toast.makeText(this, getString(R.string.reboot_failed, "PowerManager unavailable"),
                    Toast.LENGTH_LONG).show();
            finish();
            return;
        }
        new Thread(() -> {
            try {
                pm.reboot(REBOOT_REASON_ORBIS);
            } catch (Throwable t) {
                Log.e(TAG, "Failed to reboot to Orbis OS", t);
                runOnUiThread(() -> {
                    Toast.makeText(this,
                            getString(R.string.reboot_failed, String.valueOf(t.getMessage())),
                            Toast.LENGTH_LONG).show();
                    finish();
                });
            }
        }, "orbis-reboot").start();
    }
}

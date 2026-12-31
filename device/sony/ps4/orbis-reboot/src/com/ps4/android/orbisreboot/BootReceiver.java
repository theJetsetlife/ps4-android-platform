// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.orbisreboot;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

/** Runs for every user after the first unlock and offers the desktop icon once. */
public class BootReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context context, Intent intent) {
        if (Intent.ACTION_BOOT_COMPLETED.equals(intent.getAction())) {
            DesktopIconJob.schedule(context);
        }
    }
}

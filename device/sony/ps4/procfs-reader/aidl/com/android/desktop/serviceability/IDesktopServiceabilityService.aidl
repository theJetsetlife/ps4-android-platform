// SPDX-License-Identifier: Apache-2.0
package com.android.desktop.serviceability;

import com.android.desktop.serviceability.ProcessMemoryUsageInfo;

// On a Googlebook this is part of system_server. The order of the methods is fixed.
interface IDesktopServiceabilityService {
    // One entry for every pid, in the same order. The caller relies on that.
    ProcessMemoryUsageInfo[] getProcessMemoryUsage(in int[] pids);
    // Not supported.
    void registerKeyboardEventListener(IBinder listener);
    void unregisterKeyboardEventListener(IBinder listener);
}

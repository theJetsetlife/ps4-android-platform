// SPDX-License-Identifier: Apache-2.0
package com.google.android.desktop.procfs_reader;

import com.google.android.desktop.procfs_reader.ProcessCpuUsage;

// What Ruby's serviceability app asks for when Task Manager lists the processes.
interface IProcfsReader {
    // Processes that are gone or not readable are left out.
    List<ProcessCpuUsage> getCpuUsageInfo(in int[] pids);
}

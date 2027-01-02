// SPDX-License-Identifier: Apache-2.0
package com.google.android.desktop.procfs_reader;

// CPU time of one process since its start. The order of the fields is fixed by Task Manager.
parcelable ProcessCpuUsage {
    int pid;
    long userModeTimeJiffies;
    long kernelModeTimeJiffies;
}

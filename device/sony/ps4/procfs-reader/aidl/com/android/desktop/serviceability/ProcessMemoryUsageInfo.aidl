// SPDX-License-Identifier: Apache-2.0
package com.android.desktop.serviceability;

// Memory of one process. The order of the fields is fixed by Ruby's library.
parcelable ProcessMemoryUsageInfo {
    int pid;
    long pssKb;
}

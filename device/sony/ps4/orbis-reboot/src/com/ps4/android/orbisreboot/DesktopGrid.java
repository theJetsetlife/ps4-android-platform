// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.orbisreboot;

import java.util.List;

/** Finds a free cell on the launcher's desktop. */
final class DesktopGrid {
    /** Every desktop grid of the launcher has at least this size (9x7 and 10x5 are the smallest).
     * The items already there show the rest. A cell outside the grid would be dropped. */
    static final int MIN_COLUMNS = 9;
    static final int MIN_ROWS = 5;

    record Item(int screen, int x, int y, int spanX, int spanY) {}

    private DesktopGrid() {}

    /**
     * Continues the column of default icons at the right edge, then goes left.
     *
     * @return {screen, x, y}, or null if the first page is full
     */
    static int[] findFreeCell(List<Item> items) {
        int screen = Integer.MAX_VALUE;
        for (Item i : items) screen = Math.min(screen, i.screen());
        if (items.isEmpty()) screen = 0;

        int columns = MIN_COLUMNS;
        int rows = MIN_ROWS;
        for (Item i : items) {
            columns = Math.max(columns, i.x() + i.spanX());
            rows = Math.max(rows, i.y() + i.spanY());
        }
        final boolean[][] used = new boolean[columns][rows];
        for (Item i : items) {
            if (i.screen() != screen) continue;
            for (int x = Math.max(0, i.x()); x < i.x() + i.spanX(); x++) {
                for (int y = Math.max(0, i.y()); y < i.y() + i.spanY(); y++) used[x][y] = true;
            }
        }
        for (int x = columns - 1; x >= 0; x--) {
            for (int y = 0; y < rows; y++) {
                if (!used[x][y]) return new int[] {screen, x, y};
            }
        }
        return null;
    }
}

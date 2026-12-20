package org.ps4android.search;

import android.app.search.Query;
import android.app.search.SearchContext;
import android.app.search.SearchSessionId;
import android.app.search.SearchTarget;
import android.app.search.SearchTargetEvent;
import android.content.pm.LauncherActivityInfo;
import android.content.pm.LauncherApps;
import android.os.Bundle;
import android.os.Process;
import android.service.search.SearchUiService;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.function.Consumer;

/** Local launcher activities only. Never retain queries or enumerate other profiles. */
public final class LocalSearchService extends SearchUiService {
    private final Set<SearchSessionId> appSessions = new HashSet<>();
    private final ExecutorService worker = Executors.newSingleThreadExecutor();

    @Override
    public void onSearchSessionCreated(SearchContext context, SearchSessionId id) {
        super.onSearchSessionCreated(context, id);
        if ((context.getResultTypes() & SearchTarget.RESULT_TYPE_APPLICATION) != 0) {
            appSessions.add(id);
        }
    }

    @Override
    public void onQuery(SearchSessionId id, Query query, Consumer<List<SearchTarget>> callback) {
        String text = query.getInput().trim().toLowerCase(Locale.ROOT);
        if (!appSessions.contains(id) || text.isEmpty()) {
            callback.accept(List.of());
            return;
        }
        worker.execute(() -> {
            List<SearchTarget> results = new ArrayList<>();
            LauncherApps apps = getSystemService(LauncherApps.class);
            for (LauncherActivityInfo app : apps.getActivityList(null, Process.myUserHandle())) {
                if (!app.getLabel().toString().toLowerCase(Locale.ROOT).contains(text)) continue;
                Bundle extras = new Bundle();
                extras.putString("class", app.getComponentName().getClassName());
                results.add(new SearchTarget.Builder(SearchTarget.RESULT_TYPE_APPLICATION,
                        SearchTarget.LAYOUT_TYPE_ICON, app.getComponentName().flattenToString())
                        .setPackageName(app.getComponentName().getPackageName())
                        .setUserHandle(app.getUser()).setExtras(extras).build());
            }
            callback.accept(results);
        });
    }

    @Override
    public void onNotifyEvent(SearchSessionId id, Query query, SearchTargetEvent event) {}

    @Override
    public void onDestroy(SearchSessionId id) {
        appSessions.remove(id);
    }

    @Override
    public void onDestroy() {
        worker.shutdownNow();
        super.onDestroy();
    }
}

package org.ps4.binderprobe;

import android.app.Activity;
import android.os.IBinder;
import android.os.Bundle;
import android.util.Log;
import android.widget.TextView;

public final class Probe extends Activity {
    private TextView output;
    private static native int ping(IBinder token);

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        output = new TextView(this);
        output.setText("Waiting for a window token");
        setContentView(output);
    }

    @Override public void onAttachedToWindow() {
        super.onAttachedToWindow();
        String result;
        try {
            System.loadLibrary("binderprobe");
            int status = ping(getWindow().getAttributes().token);
            result = status == 0 ? "PASS ARM64 JNI remote Binder ping" : "FAIL ping " + status;
        } catch (LinkageError error) {
            result = "FAIL linking " + error;
        }
        Log.i("Ps4BinderProbe", result);
        output.setText(result);
    }
}

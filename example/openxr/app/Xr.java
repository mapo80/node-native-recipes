package org.example.xr;
import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import android.view.WindowManager;
import java.io.File;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

// One session per process. The runtime owns what is seen: this window stays empty.
public final class Xr extends Activity {
    private static native int run(Activity activity, String home, String library, String plan);
    private static boolean started;
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (started) return;
        started = true;
        String plan = getIntent().getStringExtra("plan");
        new Thread(null, () -> {
            int code = 1;
            try {
                File root = getFilesDir();
                Files.deleteIfExists(new File(root, "frames.csv").toPath());
                for (String file : new String[]{"main.mjs", "scene.mjs", "shared.mjs"}) {
                    try (InputStream input = getAssets().open(file)) {
                        Files.copy(input, new File(root, file).toPath(), StandardCopyOption.REPLACE_EXISTING);
                    }
                }
                System.loadLibrary("xr");
                code = run(this, root.getAbsolutePath(), getApplicationInfo().nativeLibraryDir, plan == null ? "" : plan);
            } catch (Exception problem) {
                Log.e("openxr-example", "Failed", problem);
            }
            Log.i("openxr-example", "Node.js ended with " + code);
            finishAndRemoveTask();
        }, "node", 8 * 1024 * 1024).start();
    }
    @Override public void onDestroy() {
        super.onDestroy();
        // Neither Node.js nor a session starts twice in one process
        if (isFinishing()) System.exit(0);
    }
}

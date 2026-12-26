package org.example.runtime;
import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import android.widget.TextView;
import java.io.File;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.concurrent.FutureTask;

// One one-shot job per app process. Reopening the Activity shows the finished result.
public final class Host extends Activity {
    private static native int run(String home, String library);
    private static FutureTask<String> job;
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        TextView label = new TextView(this);
        label.setGravity(android.view.Gravity.CENTER);
        label.setPadding(42,42,42,42);
        label.setText("Starting worker…");
        setContentView(label);
        if (job == null) {
            final android.content.Context context = getApplicationContext();
            job = new FutureTask<>(() -> {
                File root = context.getFilesDir(), result = new File(root,"result.json");
                Files.deleteIfExists(result.toPath());
                for (String file : new String[]{"main.mjs", "worker.mjs", "measure.mjs", "benchmark.mjs"}) {
                    try (InputStream input = context.getAssets().open(file)) {
                        Files.copy(input,new File(root,file).toPath(),StandardCopyOption.REPLACE_EXISTING);
                    }
                }
                System.loadLibrary("host");
                int code = run(root.getAbsolutePath(),context.getApplicationInfo().nativeLibraryDir);
                if (code != 0) throw new IllegalStateException("Node exit code " + code);
                return new String(Files.readAllBytes(result.toPath()),java.nio.charset.StandardCharsets.UTF_8);
            });
            new Thread(null, job, "node-example", 8 * 1024 * 1024).start();
        }
        new Thread(() -> {
            try {
                String text = job.get();
                Log.i("StandaloneWorker", text);
                runOnUiThread(() -> label.setText(text));
            } catch (Exception problem) {
                Log.e("StandaloneWorker","Failed",problem);
                runOnUiThread(() -> label.setText("Worker failed"));
            }
        }).start();
    }
}

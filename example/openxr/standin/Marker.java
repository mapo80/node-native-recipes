package org.example.xrstandin;
import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

// Never started. A broker finds the runtime by this service's name and data; the library then runs inside the app that asked for it.
public final class Marker extends Service {
    @Override public IBinder onBind(Intent intent) { return null; }
}

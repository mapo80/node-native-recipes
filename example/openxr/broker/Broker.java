package org.example.xrbroker;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.content.pm.ServiceInfo;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;

// The Khronos loader asks a content provider which OpenXR runtime is active. A headset has one built in; a phone has none.
// This one names the first installed package that offers the runtime service, and its library.
public final class Broker extends ContentProvider {
    private static final String SERVICE = "org.khronos.openxr.OpenXRRuntimeService";
    private static final String LIBRARY = "org.khronos.openxr.OpenXRRuntime.SoFilename";
    @Override public boolean onCreate() { return true; }
    @Override public Cursor query(Uri uri, String[] columns, String where, String[] values, String order) {
        MatrixCursor found = new MatrixCursor(new String[]{"package_name", "native_lib_dir", "so_filename", "has_functions"});
        if (!"active".equals(uri.getLastPathSegment())) return found;
        PackageManager packages = getContext().getPackageManager();
        for (ResolveInfo one : packages.queryIntentServices(new Intent(SERVICE), PackageManager.GET_META_DATA)) {
            ServiceInfo service = one.serviceInfo;
            String library = service.metaData == null ? null : service.metaData.getString(LIBRARY);
            if (library != null) found.addRow(new Object[]{service.packageName, service.applicationInfo.nativeLibraryDir, library, 0});
        }
        return found;
    }
    @Override public String getType(Uri uri) { return null; }
    @Override public Uri insert(Uri uri, ContentValues values) { return null; }
    @Override public int delete(Uri uri, String where, String[] values) { return 0; }
    @Override public int update(Uri uri, ContentValues values, String where, String[] args) { return 0; }
}

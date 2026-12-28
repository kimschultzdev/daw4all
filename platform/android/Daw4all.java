/* daw4all · Kim Schultz · @kimschultz.jpg · kimschultz.com.br
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Daw4all.java -- the Android side: unpacks the bundled sounds and tells the program where its
 * folders are (src/console.c reads them). Everything else is the same program as elsewhere. */
package br.com.kimschultz.daw4all;

import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.util.Log;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import org.libsdl.app.SDLActivity;

public final class Daw4all extends SDLActivity {
    private static final String TAG = "daw4all";
    private static final String AUDIO = Build.VERSION.SDK_INT >= 33
        ? "android.permission.READ_MEDIA_AUDIO" : "android.permission.READ_EXTERNAL_STORAGE";

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (checkSelfPermission(AUDIO) != PackageManager.PERMISSION_GRANTED)   /* the browser's MUSIC folder */
            requestPermissions(new String[] { AUDIO }, 301);
    }

    /* SDL calls this on the program's own thread, just before main() */
    @Override protected String[] getArguments() {
        File home = getExternalFilesDir(null);        /* reachable from a computer over USB */
        if (home == null) home = getFilesDir();
        nativeSetenv("D4A_HOME", home.getAbsolutePath());
        nativeSetenv("D4A_BUNDLE", bundle().getAbsolutePath());
        nativeSetenv("D4A_MUSIC", Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_MUSIC).getAbsolutePath());
        return new String[0];
    }

    /* The program opens ordinary files, and assets are not files: unpack them once per install. */
    private File bundle() {
        File dir = new File(getFilesDir(), "app");
        try {
            long installed = getPackageManager().getPackageInfo(getPackageName(), 0).lastUpdateTime;
            if (new File(dir, "installed-" + installed).exists()) return dir;
            File fresh = new File(getFilesDir(), "app.new");
            delete(fresh);
            unpack("app", fresh);
            if (!new File(fresh, "installed-" + installed).createNewFile()) throw new IOException("marker");
            delete(dir);
            if (!fresh.renameTo(dir)) throw new IOException("rename");
        } catch (IOException | PackageManager.NameNotFoundException e) {
            Log.e(TAG, "cannot unpack the bundled files", e);
        }
        return dir;
    }
    private void unpack(String from, File to) throws IOException {
        AssetManager assets = getAssets();
        String[] names = assets.list(from);
        if (names != null && names.length > 0) {
            if (!to.mkdirs() && !to.isDirectory()) throw new IOException("mkdir " + to);
            for (String n : names) unpack(from + "/" + n, new File(to, n));
            return;
        }
        try (InputStream in = assets.open(from); OutputStream out = new FileOutputStream(to)) {
            byte[] b = new byte[65536];
            for (int n; (n = in.read(b)) > 0; ) out.write(b, 0, n);
        }
    }
    private static void delete(File f) {
        File[] inside = f.listFiles();
        if (inside != null) for (File i : inside) delete(i);
        f.delete();
    }
}

package com.graaleara.game;

import android.app.Activity;
import android.content.Context;
import android.os.Bundle;
import android.util.Log;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

public class MainActivity extends SDLActivity {
    private static final String TAG = "GraalEra";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        // Extract StreamingAssets.zip from APK assets to internal storage
        // on first run, mirroring the ELF's 'Unzipped ... into ...' path.
        File base = getFilesDir();
        File assetsDir = new File(base, "StreamingAssets");
        if (!assetsDir.exists()) {
            assetsDir.mkdirs();
            extractZipAsset("StreamingAssets.zip", assetsDir);
        }

        // Hand the asset base to native code.
        nativeSetAssetBase(assetsDir.getAbsolutePath());
    }

    private void extractZipAsset(String zipName, File destDir) {
        try (InputStream in = getAssets().open(zipName);
             ZipInputStream zis = new ZipInputStream(in)) {
            
            ZipEntry entry;
            byte[] buf = new byte[8192];
            int count = 0;
            while ((entry = zis.getNextEntry()) != null) {
                String entryName = entry.getName();
                // The shipped StreamingAssets.zip nests everything under
                // "offline/"; strip that prefix so the extracted layout is
                // StreamingAssets/{fonts,levels,maps,sounds,...}.
                if (entryName.startsWith("offline/")) {
                    entryName = entryName.substring("offline/".length());
                }
                if (entryName.isEmpty()) {
                    zis.closeEntry();
                    continue;
                }
                File entryFile = new File(destDir, entryName);
                
                if (entry.isDirectory()) {
                    entryFile.mkdirs();
                    continue;
                }
                
                // Create parent directories if needed
                File parent = entryFile.getParentFile();
                if (parent != null && !parent.exists()) {
                    parent.mkdirs();
                }
                
                try (FileOutputStream out = new FileOutputStream(entryFile)) {
                    int n;
                    while ((n = zis.read(buf)) > 0) {
                        out.write(buf, 0, n);
                    }
                }
                count++;
                zis.closeEntry();
            }
            Log.i(TAG, "Extracted " + count + " entries from " + zipName + " to " + destDir);
        } catch (Exception e) {
            Log.e(TAG, "Failed to extract " + zipName, e);
        }
    }

    public static native void nativeSetAssetBase(String path);

    @Override
    protected String getMainFunction() {
        return "main";
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "SDL2_mixer", "graaleara" };
    }
}

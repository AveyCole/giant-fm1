// Giant FM-1: fetches for the Firmware Hub screen (src/hub.c): its catalog, and the firmware packages chosen on it.
package com.aveycole.giantfm1;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;

public final class HubNet {
    /** url to the file at path (via path.part): "" when it is there, else what went wrong. */
    public static String get(String url, String path) {
        File out = new File(path), part = new File(path + ".part");
        HttpURLConnection c = null;
        try {
            File dir = out.getParentFile();
            if (dir != null) dir.mkdirs();
            for (int hop = 0; hop < 5; hop++) {
                c = (HttpURLConnection) new URL(url).openConnection();
                c.setConnectTimeout(15000);
                c.setReadTimeout(30000);
                c.setInstanceFollowRedirects(true);
                c.setRequestProperty("User-Agent", "GiantFM1 (Quest)");
                int code = c.getResponseCode();
                if (code >= 300 && code < 400 && c.getHeaderField("Location") != null) {
                    url = new URL(new URL(url), c.getHeaderField("Location")).toString();
                    c.disconnect();
                    continue;
                }
                if (code != 200) return "HTTP " + code;
                try (InputStream in = c.getInputStream(); FileOutputStream o = new FileOutputStream(part)) {
                    byte[] b = new byte[1 << 16];
                    for (int n; (n = in.read(b)) > 0; ) o.write(b, 0, n);
                }
                if (out.exists()) out.delete();
                if (!part.renameTo(out)) return "could not save";
                return "";
            }
            return "too many redirects";
        } catch (Exception e) {
            return String.valueOf(e.getMessage() != null ? e.getMessage() : e.getClass().getSimpleName());
        } finally {
            if (c != null) c.disconnect();
        }
    }
}

package com.vcpe.app;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.Application;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.View;
import android.view.ViewGroup;
import android.webkit.CookieManager;
import android.webkit.WebSettings;
import android.webkit.WebStorage;
import android.webkit.WebView;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.HashSet;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

public class VcpeApp extends Application implements Application.ActivityLifecycleCallbacks {
    private static final String CRASH_LOG_FILE = "vcpe_last_crash.txt";
    private static final String DIAG_PREFS = "vcpe_diag";
    private static final String KEY_LAST_EXIT_TS = "last_exit_ts";
    private static VcpeApp instance;
    private final List<String> mcAssetPaths = new ArrayList<>();
    private final Map<AssetManager, Set<String>> injectedAssets = new IdentityHashMap<>();
    private int mcThemeResId = 0;
    private View.OnLayoutChangeListener decorLayoutListener;

    public static VcpeApp get() {
        return instance;
    }

    @Override
    public void onCreate() {
        super.onCreate();
        instance = this;
        decorLayoutListener = (v, left, top, right, bottom, ol, ot, or, ob) -> {
            int w = right - left;
            int h = bottom - top;
            if (w > 0 && h > 0) {
                VcpeBridge.safeSetDisplayMetrics(w, h);
            }
        };
        installCrashHandler();
        captureHistoricalExitIfNeeded(this);
        // Pre-inject Minecraft DEX & native paths BEFORE ActivityThread instantiates
        // any Activity (fixes cold restarts directly into MainActivity on Android 14-16 / Xiaomi).
        try {
            VcpeBridge.preinjectMinecraftClassLoader(this);
        } catch (Throwable t) {
            recordHandledError(this, "preinjectMinecraftClassLoader failed", t);
        }
        registerActivityLifecycleCallbacks(this);
    }

    private void installCrashHandler() {
        final Thread.UncaughtExceptionHandler prev = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, throwable) -> {
            try {
                writeCrashLog(this, "UNCAUGHT [" + (thread != null ? thread.getName() : "?") + "]", throwable);
            } catch (Throwable ignored) {
            }
            if (prev != null) {
                prev.uncaughtException(thread, throwable);
            }
        });
    }

    private static File getCrashFile(Context ctx) {
        if (ctx == null) return null;
        File dir = ctx.getFilesDir();
        return dir != null ? new File(dir, CRASH_LOG_FILE) : null;
    }

    public static void recordHandledError(Context ctx, String tag, Throwable t) {
        if (ctx == null) return;
        try {
            writeCrashLog(ctx, tag != null ? tag : "ERROR", t);
        } catch (Throwable ignored) {
        }
    }

    private static synchronized void writeRawDiagnostic(Context ctx, String newContent) {
        File f = getCrashFile(ctx);
        if (f == null || newContent == null || newContent.isEmpty()) return;
        String existing = readLastCrash(ctx);
        String combined = newContent.trim();
        if (existing != null && !existing.isEmpty()) {
            combined = combined + "\n\n--- PREVIOUS LOG ---\n" + existing;
        }
        if (combined.length() > 24576) {
            combined = combined.substring(0, 24576);
        }
        try (FileOutputStream fos = new FileOutputStream(f, false)) {
            fos.write(combined.getBytes(StandardCharsets.UTF_8));
        } catch (Throwable ignored) {
        }
    }

    private static synchronized void writeCrashLog(Context ctx, String tag, Throwable t) {
        StringBuilder sb = new StringBuilder();
        String ts = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date());
        sb.append("=== VCPE DIAGNOSTIC ").append(ts).append(" ===\n");
        sb.append("Stage: ").append(tag).append('\n');
        if (t != null) {
            Throwable root = t;
            while (root.getCause() != null && root.getCause() != root) {
                root = root.getCause();
            }
            sb.append("RootCause: ").append(root.getClass().getName());
            if (root.getMessage() != null && !root.getMessage().isEmpty()) {
                sb.append(": ").append(root.getMessage());
            }
            sb.append('\n');
        }
        try {
            sb.append(VcpeBridge.buildDeviceReport(ctx));
        } catch (Throwable ignored) {
        }
        sb.append("\n");
        if (t != null) {
            StringWriter sw = new StringWriter();
            PrintWriter pw = new PrintWriter(sw);
            t.printStackTrace(pw);
            pw.flush();
            sb.append(sw.toString());
        }
        writeRawDiagnostic(ctx, sb.toString());
    }

    private static String exitReasonName(int reason) {
        if (Build.VERSION.SDK_INT < 30) return String.valueOf(reason);
        switch (reason) {
            case ApplicationExitInfo.REASON_EXIT_SELF: return "EXIT_SELF";
            case ApplicationExitInfo.REASON_SIGNALED: return "SIGNALED";
            case ApplicationExitInfo.REASON_LOW_MEMORY: return "LOW_MEMORY";
            case ApplicationExitInfo.REASON_CRASH: return "CRASH";
            case ApplicationExitInfo.REASON_CRASH_NATIVE: return "CRASH_NATIVE";
            case ApplicationExitInfo.REASON_ANR: return "ANR";
            case ApplicationExitInfo.REASON_INITIALIZATION_FAILURE: return "INIT_FAILURE";
            case ApplicationExitInfo.REASON_USER_REQUESTED: return "USER_REQUESTED";
            case ApplicationExitInfo.REASON_USER_STOPPED: return "USER_STOPPED";
            case ApplicationExitInfo.REASON_EXCESSIVE_RESOURCE_USAGE: return "EXCESSIVE_RESOURCE";
            case ApplicationExitInfo.REASON_OTHER: return "OTHER";
            default: return "REASON_" + reason;
        }
    }

    private static boolean isAbnormalExitReason(int reason) {
        if (Build.VERSION.SDK_INT < 30) return false;
        return reason == ApplicationExitInfo.REASON_CRASH_NATIVE
                || reason == ApplicationExitInfo.REASON_CRASH
                || reason == ApplicationExitInfo.REASON_ANR
                || reason == ApplicationExitInfo.REASON_SIGNALED
                || reason == ApplicationExitInfo.REASON_EXIT_SELF
                || reason == ApplicationExitInfo.REASON_LOW_MEMORY
                || reason == ApplicationExitInfo.REASON_INITIALIZATION_FAILURE;
    }

    private static void captureHistoricalExitIfNeeded(Context ctx) {
        if (ctx == null || Build.VERSION.SDK_INT < 30) return;
        try {
            ActivityManager am = (ActivityManager) ctx.getSystemService(Context.ACTIVITY_SERVICE);
            if (am == null) return;
            List<ApplicationExitInfo> exits = am.getHistoricalProcessExitReasons(ctx.getPackageName(), 0, 5);
            if (exits == null || exits.isEmpty()) return;
            SharedPreferences sp = ctx.getSharedPreferences(DIAG_PREFS, Context.MODE_PRIVATE);
            long lastSeen = sp.getLong(KEY_LAST_EXIT_TS, 0L);
            for (ApplicationExitInfo info : exits) {
                if (info == null) continue;
                long ts = info.getTimestamp();
                if (ts <= lastSeen) continue;
                int reason = info.getReason();
                if (!isAbnormalExitReason(reason)) continue;

                sp.edit().putLong(KEY_LAST_EXIT_TS, ts).apply();
                StringBuilder sb = new StringBuilder();
                String fmtTs = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date(ts));
                sb.append("=== VCPE PROCESS EXIT ").append(fmtTs).append(" ===\n");
                sb.append("Stage: ").append(exitReasonName(reason))
                  .append(" status=").append(info.getStatus())
                  .append(" pss=").append(info.getPss()).append("KB")
                  .append(" rss=").append(info.getRss()).append("KB\n");
                String desc = info.getDescription();
                if (desc != null && !desc.isEmpty()) {
                    sb.append("Description: ").append(desc).append('\n');
                }
                try {
                    sb.append(VcpeBridge.buildDeviceReport(ctx));
                } catch (Throwable ignored) {
                }
                if (reason != ApplicationExitInfo.REASON_CRASH_NATIVE) {
                    try (InputStream traceIn = info.getTraceInputStream()) {
                        if (traceIn != null) {
                            byte[] rawBuf = new byte[4096];
                            int total = 0;
                            int n;
                            while (total < rawBuf.length
                                    && (n = traceIn.read(rawBuf, total, rawBuf.length - total)) > 0) {
                                total += n;
                            }
                            if (total > 0) {
                                boolean hasNul = false;
                                int nonPrint = 0;
                                for (int i = 0; i < total; i++) {
                                    int b = rawBuf[i] & 0xFF;
                                    if (b == 0) {
                                        hasNul = true;
                                        break;
                                    }
                                    if (b < 0x09 || (b > 0x0D && b < 0x20)) {
                                        nonPrint++;
                                    }
                                }
                                if (!hasNul && nonPrint <= Math.max(4, total / 20)) {
                                    String tr = new String(rawBuf, 0, total, StandardCharsets.UTF_8);
                                    sb.append("\n--- TRACE ---\n").append(tr);
                                }
                            }
                        }
                    } catch (Throwable ignored) {
                    }
                }
                writeRawDiagnostic(ctx, sb.toString());
                break;
            }
        } catch (Throwable ignored) {
        }
    }

    private static String buildRecentExitsSummary(Context ctx) {
        if (ctx == null || Build.VERSION.SDK_INT < 30) return "";
        StringBuilder sb = new StringBuilder();
        try {
            ActivityManager am = (ActivityManager) ctx.getSystemService(Context.ACTIVITY_SERVICE);
            if (am == null) return "";
            List<ApplicationExitInfo> exits = am.getHistoricalProcessExitReasons(ctx.getPackageName(), 0, 5);
            if (exits == null || exits.isEmpty()) return "";
            sb.append("=== RECENT PROCESS EXITS ===\n");
            SimpleDateFormat sdf = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US);
            for (ApplicationExitInfo info : exits) {
                if (info == null) continue;
                sb.append(sdf.format(new Date(info.getTimestamp())))
                  .append(" | ").append(exitReasonName(info.getReason()))
                  .append(" status=").append(info.getStatus())
                  .append(" pss=").append(info.getPss()).append("KB")
                  .append(" desc=").append(info.getDescription() != null ? info.getDescription() : "")
                  .append('\n');
            }
            sb.append('\n');
        } catch (Throwable ignored) {
        }
        return sb.toString();
    }

    public static String readLastCrash(Context ctx) {
        File f = getCrashFile(ctx);
        if (f == null || !f.isFile() || f.length() == 0) return "";
        StringBuilder sb = new StringBuilder();
        try (BufferedReader br = new BufferedReader(
                new InputStreamReader(new FileInputStream(f), StandardCharsets.UTF_8))) {
            String line;
            while ((line = br.readLine()) != null) {
                sb.append(line).append('\n');
                if (sb.length() > 16384) break;
            }
        } catch (Throwable ignored) {
            return "";
        }
        return sb.toString().trim();
    }

    public static void clearLastCrash(Context ctx) {
        File f = getCrashFile(ctx);
        if (f != null && f.exists()) {
            f.delete();
        }
        if (ctx != null && ctx.getFilesDir() != null) {
            File trace = new File(ctx.getFilesDir(), "vcpe_auth_trace.log");
            if (trace.exists()) {
                trace.delete();
            }
        }
    }

    public static String collectDiagnosticLog(Context ctx) {
        StringBuilder sb = new StringBuilder();
        String crash = readLastCrash(ctx);
        if (crash != null && !crash.isEmpty()) {
            sb.append(crash).append("\n\n");
        } else if (ctx != null) {
            sb.append("=== VCPE DIAGNOSTIC ===\n");
            try {
                sb.append(VcpeBridge.buildDeviceReport(ctx));
            } catch (Throwable ignored) {
            }
            sb.append('\n');
        }
        sb.append(buildRecentExitsSummary(ctx));
        if (ctx != null) {
            sb.append("=== XAL CACHE STATUS ===\n");
            try {
                File filesDir = ctx.getApplicationContext().getFilesDir();
                sb.append("filesDir: ").append(filesDir != null ? filesDir.getAbsolutePath() : "null").append('\n');
                if (filesDir != null && filesDir.isDirectory()) {
                    File[] kids = filesDir.listFiles();
                    int found = 0;
                    if (kids != null) {
                        for (File f : kids) {
                            if (f == null) continue;
                            String lower = f.getName().toLowerCase(Locale.US);
                            if (lower.startsWith("xal")) {
                                sb.append("  ").append(f.getName()).append(" (").append(f.length()).append("B)\n");
                                found++;
                            }
                        }
                    }
                    if (found == 0) sb.append("  (no Xal* files in filesDir)\n");
                }
                SharedPreferences csp = ctx.getSharedPreferences("com.microsoft.xal.crypto", Context.MODE_PRIVATE);
                sb.append("cryptoPrefs: id=").append(csp.contains("id"))
                  .append(" pub=").append(csp.contains("public"))
                  .append(" priv=").append(csp.contains("private")).append('\n');
                String savedGt = VcpeXboxAuth.getSignedInGamertag(ctx);
                sb.append("vcpeAuthGamertag: ").append(!savedGt.isEmpty() ? savedGt : "(none)").append('\n');
            } catch (Throwable t) {
                sb.append("(xal status error: ").append(t.getMessage()).append(")\n");
            }
            sb.append('\n');

            sb.append("=== AUTH TRACE ===\n");
            try {
                File trace = new File(ctx.getApplicationContext().getFilesDir(), "vcpe_auth_trace.log");
                if (trace.isFile() && trace.length() > 0) {
                    long len = trace.length();
                    long maxTail = 8192L;
                    try (FileInputStream fis = new FileInputStream(trace)) {
                        if (len > maxTail) {
                            long toSkip = len - maxTail;
                            while (toSkip > 0) {
                                long s = fis.skip(toSkip);
                                if (s <= 0) break;
                                toSkip -= s;
                            }
                            sb.append("...(truncated)...\n");
                        }
                        byte[] buf = new byte[(int) Math.min(len, maxTail)];
                        int total = 0;
                        while (total < buf.length) {
                            int n = fis.read(buf, total, buf.length - total);
                            if (n <= 0) break;
                            total += n;
                        }
                        sb.append(new String(buf, 0, total, StandardCharsets.UTF_8).trim()).append('\n');
                    }
                } else {
                    sb.append("(no auth trace recorded yet)\n");
                }
            } catch (Throwable t) {
                sb.append("(auth trace error: ").append(t.getMessage()).append(")\n");
            }
            sb.append('\n');
        }
        sb.append("=== RECENT LOGCAT (OWN PID) ===\n");
        Process proc = null;
        try {
            proc = new ProcessBuilder(
                    "logcat", "-d", "-v", "time", "-t", "200",
                    "XALJAVA:V", "XAL:V", "Xal:V", "XSAPI:V", "XSAPI.Android:V",
                    "HttpClient:V", "LIBHTTPCLIENT:V",
                    "VCPE:V", "VCPE-XboxAuth:V", "VCPE-Tunnel:V", "VCPE-Directory:V",
                    "Minecraft:V", "MinecraftPE:V", "AndroidRuntime:E", "*:S")
                    .redirectErrorStream(true)
                    .start();
            try (BufferedReader br = new BufferedReader(
                    new InputStreamReader(proc.getInputStream(), StandardCharsets.UTF_8))) {
                String line;
                int count = 0;
                while ((line = br.readLine()) != null && count < 180) {
                    sb.append(line).append('\n');
                    count++;
                    if (sb.length() > 32768) break;
                }
            }
        } catch (Throwable t) {
            sb.append("(logcat unavailable: ").append(t.getMessage()).append(")\n");
        } finally {
            if (proc != null) {
                try { proc.destroy(); } catch (Throwable ignored) {}
            }
        }
        return sb.toString().trim();
    }

    public synchronized void attachMinecraftAssets(Context context, List<String> apkPaths, int themeResId) {
        mcAssetPaths.clear();
        if (apkPaths != null) {
            for (String p : apkPaths) {
                if (p != null && !p.isEmpty() && !mcAssetPaths.contains(p)) {
                    mcAssetPaths.add(p);
                }
            }
        }
        mcThemeResId = themeResId;
        addAssetPaths(getAssets(), mcAssetPaths);
        try {
            if (getResources() != null) {
                addAssetPaths(getResources().getAssets(), mcAssetPaths);
            }
        } catch (Throwable ignored) {
        }
        if (context != null) {
            addAssetPaths(context.getAssets(), mcAssetPaths);
            if (context instanceof Activity) {
                Context base = ((Activity) context).getBaseContext();
                if (base != null) {
                    addAssetPaths(base.getAssets(), mcAssetPaths);
                }
            }
        }
    }

    @Override
    public void onActivityPreCreated(Activity activity, Bundle savedInstanceState) {
        applyMinecraftAssetsIfNeeded(activity);
    }

    @Override
    public void onActivityCreated(Activity activity, Bundle savedInstanceState) {
        applyMinecraftAssetsIfNeeded(activity);
        if ("com.microsoft.xal.browser.WebKitWebViewController".equals(activity.getClass().getName())) {
            configureXalWebView(activity);
        }
    }

    public static String resetXboxLoginCache(Context ctx) {
        int deleted = 0;
        if (ctx != null) {
            try {
                File filesDir = ctx.getFilesDir();
                if (filesDir != null && filesDir.isDirectory()) {
                    String[] subDirs = {"xal", "xal_data"};
                    for (String name : subDirs) {
                        File d = new File(filesDir, name);
                        if (d.exists()) {
                            deleted += deleteTreeCount(d);
                        }
                    }
                    File[] top = filesDir.listFiles();
                    if (top != null) {
                        for (File f : top) {
                            if (f == null || !f.isFile()) continue;
                            String lower = f.getName().toLowerCase(Locale.US);
                            if (lower.startsWith("xal") || lower.endsWith(".xal")) {
                                if (f.delete()) deleted++;
                            }
                        }
                    }
                }
            } catch (Throwable t) {
                Log.w("VCPE", "resetXboxLoginCache files error", t);
            }
            try {
                String[] prefs = {"com.microsoft.xal.crypto", "com.microsoft.xal.storage"};
                for (String p : prefs) {
                    SharedPreferences sp = ctx.getSharedPreferences(p, Context.MODE_PRIVATE);
                    if (sp != null && sp.edit().clear().commit()) {
                        deleted++;
                    }
                }
            } catch (Throwable t) {
                Log.w("VCPE", "resetXboxLoginCache prefs error", t);
            }
        }
        try {
            CookieManager cm = CookieManager.getInstance();
            if (cm != null) {
                cm.removeAllCookies(null);
                cm.flush();
                deleted++;
            }
        } catch (Throwable t) {
            Log.w("VCPE", "resetXboxLoginCache cookies error", t);
        }
        try {
            WebStorage.getInstance().deleteAllData();
            deleted++;
        } catch (Throwable t) {
            Log.w("VCPE", "resetXboxLoginCache WebStorage error", t);
        }
        return "Xbox login cache cleared (" + deleted + " items). Tap PLAY and sign in.";
    }

    private static int deleteTreeCount(File f) {
        if (f == null || !f.exists()) return 0;
        int cnt = 0;
        if (f.isDirectory()) {
            File[] kids = f.listFiles();
            if (kids != null) {
                for (File k : kids) {
                    cnt += deleteTreeCount(k);
                }
            }
        }
        if (f.delete()) cnt++;
        return cnt;
    }

    private static void configureXalWebView(Activity activity) {
        try {
            View root = activity.findViewById(android.R.id.content);
            WebView wv = findFirstWebView(root);
            if (wv == null) return;
            WebSettings ws = wv.getSettings();
            if (ws != null) {
                ws.setDomStorageEnabled(true);
                ws.setDatabaseEnabled(true);
                ws.setJavaScriptEnabled(true);
                ws.setJavaScriptCanOpenWindowsAutomatically(true);
                ws.setSupportMultipleWindows(false);
                if (Build.VERSION.SDK_INT >= 21) {
                    ws.setMixedContentMode(WebSettings.MIXED_CONTENT_COMPATIBILITY_MODE);
                }
                String ua = ws.getUserAgentString();
                if (ua != null && ua.contains("; wv")) {
                    ws.setUserAgentString(ua.replace("; wv", ""));
                }
            }
            CookieManager cm = CookieManager.getInstance();
            if (cm != null) {
                cm.setAcceptCookie(true);
                cm.setAcceptThirdPartyCookies(wv, true);
            }
            // Do NOT stopLoading()/loadUrl()/reload() here: Microsoft SISU auth URLs are single-use!
            Log.i("VCPE", "Configured XAL WebView settings without double-loading URL");
        } catch (Throwable ignored) {
        }
    }

    private static WebView findFirstWebView(View v) {
        if (v == null) return null;
        if (v instanceof WebView) return (WebView) v;
        if (v instanceof ViewGroup) {
            ViewGroup vg = (ViewGroup) v;
            for (int i = 0; i < vg.getChildCount(); i++) {
                WebView found = findFirstWebView(vg.getChildAt(i));
                if (found != null) return found;
            }
        }
        return null;
    }

    @Override
    public void onActivityStarted(Activity activity) {}

    @Override
    public void onActivityResumed(Activity activity) {
        if (!VcpeBridge.MINECRAFT_ACTIVITY.equals(activity.getClass().getName())) {
            return;
        }
        try {
            View decor = activity.getWindow() != null ? activity.getWindow().getDecorView() : null;
            if (decor != null && decorLayoutListener != null) {
                reportDecorSize(decor);
                decor.removeOnLayoutChangeListener(decorLayoutListener);
                decor.addOnLayoutChangeListener(decorLayoutListener);
            }
        } catch (Throwable ignored) {
        }
    }

    @Override
    public void onActivityPaused(Activity activity) {}

    @Override
    public void onActivityStopped(Activity activity) {}

    @Override
    public void onActivitySaveInstanceState(Activity activity, Bundle outState) {}

    @Override
    public void onActivityDestroyed(Activity activity) {}

    private static void reportDecorSize(View v) {
        int w = v.getWidth();
        int h = v.getHeight();
        if (w > 0 && h > 0) {
            VcpeBridge.safeSetDisplayMetrics(w, h);
        }
    }

    private void applyMinecraftAssetsIfNeeded(Activity activity) {
        String clsName = activity.getClass().getName();
        if (clsName.startsWith("com.vcpe.app.")) {
            return;
        }
        if (mcAssetPaths.isEmpty() || !VcpeBridge.isMinecraftNativePreloaded()) {
            try {
                VcpeBridge.ensureMinecraftRuntimePrepared(activity);
            } catch (Throwable t) {
                Log.w("VCPE", "Cold-restart recovery failed for " + clsName, t);
                recordHandledError(this, "Cold-restart recovery failed (" + clsName + ")", t);
            }
        }
        addAssetPaths(getAssets(), mcAssetPaths);
        addAssetPaths(activity.getAssets(), mcAssetPaths);
        try {
            Context base = activity.getBaseContext();
            if (base != null) {
                addAssetPaths(base.getAssets(), mcAssetPaths);
            }
        } catch (Throwable ignored) {
        }
        if (VcpeBridge.MINECRAFT_ACTIVITY.equals(clsName) && mcThemeResId != 0) {
            activity.setTheme(mcThemeResId);
        }
    }

    private synchronized void addAssetPaths(AssetManager am, List<String> paths) {
        if (am == null || paths == null || paths.isEmpty()) return;
        Set<String> seen = injectedAssets.get(am);
        if (seen == null) {
            seen = new HashSet<>();
            injectedAssets.put(am, seen);
        }
        try {
            Method addAssetPath = AssetManager.class.getDeclaredMethod("addAssetPath", String.class);
            addAssetPath.setAccessible(true);
            for (String p : paths) {
                if (p == null || p.isEmpty() || seen.contains(p)) continue;
                Object rc = addAssetPath.invoke(am, p);
                if (!(rc instanceof Integer) || ((Integer) rc).intValue() != 0) {
                    seen.add(p);
                }
            }
        } catch (Throwable ignored) {
        }
    }
}

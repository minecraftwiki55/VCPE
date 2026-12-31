package com.vcpe.app;

import android.app.Activity;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import dalvik.system.BaseDexClassLoader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.lang.reflect.Array;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.NetworkInterface;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collection;
import java.util.Collections;
import java.util.Enumeration;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

public class VcpeBridge {
    public static final String MINECRAFT_PACKAGE = "com.mojang.minecraftpe";
    public static final String MINECRAFT_ACTIVITY = "com.mojang.minecraftpe.MainActivity";
    private static final String RUNTIME_ABI = detectRuntimeAbi();
    private static final boolean IS_X86_64 = "x86_64".equals(RUNTIME_ABI);
    private static final String TARGET_LIB_PREFIX = "lib/" + RUNTIME_ABI + "/";
    private static final String TARGET_MC_LIB_ENTRY = TARGET_LIB_PREFIX + "libminecraftpe.so";
    private static final String ARM32_LIB_ENTRY = "lib/armeabi-v7a/libminecraftpe.so";
    private static final String X86_32_LIB_ENTRY = "lib/x86/libminecraftpe.so";

    private static String detectRuntimeAbi() {
        String arch = System.getProperty("os.arch", "");
        if (arch != null) {
            String lower = arch.toLowerCase(Locale.US);
            if (lower.contains("x86_64") || lower.contains("amd64")) {
                return "x86_64";
            }
            if (lower.contains("aarch64") || lower.contains("arm64")) {
                return "arm64-v8a";
            }
        }
        if (Build.SUPPORTED_64_BIT_ABIS != null && Build.SUPPORTED_64_BIT_ABIS.length > 0) {
            String first = Build.SUPPORTED_64_BIT_ABIS[0];
            if ("x86_64".equals(first)) {
                return "x86_64";
            }
        }
        return "arm64-v8a";
    }

    private static volatile boolean nativeLoaded = false;
    private static volatile boolean nativeInitialized = false;
    private static volatile boolean mcNativePreloaded = false;
    private static volatile boolean mcAppClinitDone = false;
    private static volatile String mcAppClinitReport = "not-run";
    private static volatile String mcFirebaseReport = "not-run";
    private static volatile boolean mcRuntimeHelpersInit = false;
    private static volatile Typeface cachedDisplayFont = null;
    private static volatile Typeface cachedBodyFont = null;
    private static volatile boolean loadedRealDisplayFont = false;
    private static volatile boolean loadedRealBodyFont = false;

    public static final class GameInfo {
        public final String packageName;
        public final String versionName;
        public final String sourceDir;
        public final String[] splitSourceDirs;
        public final String nativeLibraryDir;
        public final int mainThemeResId;
        public final boolean hasArm64Libs;
        public final String apkNativeZipPath;
        public final boolean apkNativeStored;
        public final boolean is32BitOnly;
        public final long lastUpdateTime;
        public final String diagnosticSummary;
        public final String applicationClassName;

        public GameInfo(String packageName, String versionName, String sourceDir,
                        String[] splitSourceDirs, String nativeLibraryDir,
                        int mainThemeResId, boolean hasArm64Libs) {
            this(packageName, versionName, sourceDir, splitSourceDirs, nativeLibraryDir,
                    mainThemeResId, hasArm64Libs, "", false, false, 0L, "", "");
        }

        public GameInfo(String packageName, String versionName, String sourceDir,
                        String[] splitSourceDirs, String nativeLibraryDir,
                        int mainThemeResId, boolean hasArm64Libs,
                        String apkNativeZipPath, boolean apkNativeStored,
                        boolean is32BitOnly, long lastUpdateTime,
                        String diagnosticSummary) {
            this(packageName, versionName, sourceDir, splitSourceDirs, nativeLibraryDir,
                    mainThemeResId, hasArm64Libs, apkNativeZipPath, apkNativeStored,
                    is32BitOnly, lastUpdateTime, diagnosticSummary, "");
        }

        public GameInfo(String packageName, String versionName, String sourceDir,
                        String[] splitSourceDirs, String nativeLibraryDir,
                        int mainThemeResId, boolean hasArm64Libs,
                        String apkNativeZipPath, boolean apkNativeStored,
                        boolean is32BitOnly, long lastUpdateTime,
                        String diagnosticSummary, String applicationClassName) {
            this.packageName = packageName;
            this.versionName = versionName;
            this.sourceDir = sourceDir;
            this.splitSourceDirs = splitSourceDirs;
            this.nativeLibraryDir = nativeLibraryDir;
            this.mainThemeResId = mainThemeResId;
            this.hasArm64Libs = hasArm64Libs;
            this.apkNativeZipPath = apkNativeZipPath != null ? apkNativeZipPath : "";
            this.apkNativeStored = apkNativeStored;
            this.is32BitOnly = is32BitOnly;
            this.lastUpdateTime = lastUpdateTime;
            this.diagnosticSummary = diagnosticSummary != null ? diagnosticSummary : "";
            this.applicationClassName = applicationClassName != null ? applicationClassName : "";
        }
    }

    public static native int nativeInitVcpe(String configDir, String extFilesDir);
    public static native void nativeAttachGameHooks();
    public static native void nativeSetDisplayMetrics(int viewW, int viewH);
    public static native int nativeStartLanServer(String roomName, int port);
    public static native void nativeStopLanServer();
    public static native boolean nativeIsLanServerRunning();
    public static native int nativeGetLanPlayerCount();
    public static native int nativeStartTunnelBridge(String roomName, int udpPort, boolean isPrivate, String code6);
    public static native void nativeStopTunnelBridge();
    public static native void nativeSetTunnelState(
            boolean hostLive, boolean hostStarting, String hostUrl, boolean hostPrivate, String hostCode,
            boolean guestLive, String guestLabel, int guestLocalPort, String guestStatus);
    public static native void nativeSetPublicTunnels(
            String[] names, String[] slugs, int[] players, int[] maxes);
    public static native void nativeConnectViaTunnel(int localPort);
    public static native void nativeOnHostTunnelReady(int udpPort);
    public static native void nativeSetGameProfileName(String gamertag);

    // Called from native in-game TUNNEL / LAN HOST tabs via JNI
    public static void onNativeJoinTunnel(String addr, String code) {
        VcpeTunnelManager.joinFromGame(addr, code);
    }

    public static void onNativeLeaveTunnel() {
        VcpeTunnelManager.leaveFromGame();
    }

    public static void onNativeScanPublicTunnels() {
        VcpeTunnelManager.scanPublicTunnelsFromGame();
    }

    public static void onNativeStartHostTunnel(String roomName, int port, boolean isPrivate, String code6) {
        VcpeTunnelManager.startHostTunnelFromGame(roomName, port, isPrivate, code6);
    }

    public static void onNativeStopHostTunnel() {
        VcpeTunnelManager.stopHostTunnelFromGame();
    }

    public static void safeSetGameProfileName(String gamertag) {
        if (!nativeLoaded || gamertag == null || gamertag.isEmpty()) return;
        try {
            nativeSetGameProfileName(gamertag);
        } catch (Throwable ignored) {
        }
    }

    // Called from native XalUserGetGamerPictureResult hook to decode PNG/JPG/WEBP safely
    public static byte[] decodeImageToRgba32(byte[] rawBytes) {
        if (rawBytes == null || rawBytes.length < 16) return null;
        try {
            Bitmap bm = BitmapFactory.decodeByteArray(rawBytes, 0, rawBytes.length);
            if (bm == null) return null;
            Bitmap scaled = Bitmap.createScaledBitmap(bm, 32, 32, true);
            byte[] out = new byte[32 * 32 * 4];
            int idx = 0;
            for (int y = 0; y < 32; y++) {
                for (int x = 0; x < 32; x++) {
                    int c = scaled.getPixel(x, y);
                    out[idx++] = (byte) ((c >> 16) & 0xFF);
                    out[idx++] = (byte) ((c >> 8) & 0xFF);
                    out[idx++] = (byte) (c & 0xFF);
                    out[idx++] = (byte) ((c >> 24) & 0xFF);
                }
            }
            if (scaled != bm) scaled.recycle();
            bm.recycle();
            return out;
        } catch (Throwable ignored) {
            return null;
        }
    }

    public static boolean hasRealMinecraftFont() {
        return loadedRealDisplayFont && loadedRealBodyFont;
    }

    private static boolean matchesFontRule(String fname, int rule, boolean display) {
        if (!fname.endsWith(".ttf") && !fname.endsWith(".otf")) return false;
        if (display) {
            switch (rule) {
                case 0: return fname.equals("minecraft-ten.ttf");
                case 1: return fname.startsWith("minecraft-ten");
                case 2: return fname.equals("mojangles.ttf");
                case 3: return fname.startsWith("minecraft-seven-v4");
                case 4: return fname.startsWith("minecraft-seven");
                default: return false;
            }
        }
        switch (rule) {
            case 0: return fname.startsWith("minecraft-seven-v4");
            case 1: return fname.equals("mojangles.ttf");
            case 2: return fname.startsWith("minecraft-seven");
            default: return false;
        }
    }

    private static Typeface writeFontAndLoad(InputStream in, File cacheDir, String baseName, String ext) {
        File target = new File(cacheDir, baseName + ext);
        File tmp = new File(cacheDir, target.getName() + ".tmp");
        try (FileOutputStream out = new FileOutputStream(tmp)) {
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
            }
        } catch (Throwable ignored) {
            if (tmp.exists()) tmp.delete();
            return null;
        }
        if (tmp.length() > 1024 && (tmp.renameTo(target) || (target.delete() && tmp.renameTo(target)))) {
            try {
                return Typeface.createFromFile(target);
            } catch (Throwable ignored) {
            }
        }
        if (tmp.exists()) tmp.delete();
        return null;
    }

    public static Typeface loadMinecraftFont(Context ctx, boolean display) {
        if (display && loadedRealDisplayFont && cachedDisplayFont != null) return cachedDisplayFont;
        if (!display && loadedRealBodyFont && cachedBodyFont != null) return cachedBodyFont;

        final String baseName = display ? "vcpe_mc_display_v2" : "vcpe_mc_body_v2";
        File cacheDir = ctx.getCacheDir();
        if (cacheDir != null) {
            for (File existing : new File[] {
                    new File(cacheDir, baseName + ".ttf"),
                    new File(cacheDir, baseName + ".otf")}) {
                if (existing.isFile() && existing.length() > 1024) {
                    try {
                        Typeface tf = Typeface.createFromFile(existing);
                        if (tf != null) {
                            if (display) { cachedDisplayFont = tf; loadedRealDisplayFont = true; }
                            else { cachedBodyFont = tf; loadedRealBodyFont = true; }
                            return tf;
                        }
                    } catch (Throwable ignored) {
                    }
                }
            }

            GameInfo info = findMinecraft(ctx);
            if (info != null) {
                final int ruleCount = display ? 5 : 3;
                List<String> apkPaths = collectApkPaths(info);

                // Pass 1: Read directly from installed Minecraft APK / split APKs by filename
                // (handles both assets/assets/... and assets/... paths)
                for (int rule = 0; rule < ruleCount; rule++) {
                    for (String apkPath : apkPaths) {
                        File apkFile = new File(apkPath);
                        if (!apkFile.isFile()) continue;
                        try (ZipFile zf = new ZipFile(apkFile)) {
                            ZipEntry matched = null;
                            Enumeration<? extends ZipEntry> entries = zf.entries();
                            while (entries.hasMoreElements()) {
                                ZipEntry ze = entries.nextElement();
                                if (ze.isDirectory()) continue;
                                String lower = ze.getName().toLowerCase(Locale.US);
                                if (!lower.startsWith("assets/")) continue;
                                int slash = lower.lastIndexOf('/');
                                String fname = slash >= 0 ? lower.substring(slash + 1) : lower;
                                if (matchesFontRule(fname, rule, display)) {
                                    matched = ze;
                                    break;
                                }
                            }
                            if (matched == null) continue;
                            String ext = matched.getName().toLowerCase(Locale.US).endsWith(".otf") ? ".otf" : ".ttf";
                            try (InputStream in = zf.getInputStream(matched)) {
                                Typeface tf = writeFontAndLoad(in, cacheDir, baseName, ext);
                                if (tf != null) {
                                    if (display) { cachedDisplayFont = tf; loadedRealDisplayFont = true; }
                                    else { cachedBodyFont = tf; loadedRealBodyFont = true; }
                                    return tf;
                                }
                            }
                        } catch (Throwable ignored) {
                        }
                    }
                }

                // Pass 2: Fallback via Minecraft package AssetManager
                try {
                    Context mcCtx = ctx.createPackageContext(info.packageName, 0);
                    AssetManager am = mcCtx.getAssets();
                    String[] dirs = {
                        "assets/gui/dist/hbui/fonts",
                        "assets/fonts",
                        "assets/resource_packs/vanilla/font",
                        "gui/dist/hbui/fonts",
                        "fonts",
                    };
                    for (int rule = 0; rule < ruleCount; rule++) {
                        for (String dir : dirs) {
                            String[] files;
                            try {
                                files = am.list(dir);
                            } catch (Throwable ignored) {
                                continue;
                            }
                            if (files == null) continue;
                            for (String file : files) {
                                String lower = file.toLowerCase(Locale.US);
                                if (!matchesFontRule(lower, rule, display)) continue;
                                String ext = lower.endsWith(".otf") ? ".otf" : ".ttf";
                                try (InputStream in = am.open(dir + "/" + file)) {
                                    Typeface tf = writeFontAndLoad(in, cacheDir, baseName, ext);
                                    if (tf != null) {
                                        if (display) { cachedDisplayFont = tf; loadedRealDisplayFont = true; }
                                        else { cachedBodyFont = tf; loadedRealBodyFont = true; }
                                        return tf;
                                    }
                                } catch (Throwable ignored) {
                                }
                            }
                        }
                    }
                } catch (Throwable ignored) {
                }
            }
        }
        return Typeface.create(Typeface.MONOSPACE, display ? Typeface.BOLD : Typeface.NORMAL);
    }

    public static synchronized void ensureNativeInitialized(Context ctx) {
        if (!nativeLoaded) {
            System.loadLibrary("vcpe_voice");
            nativeLoaded = true;
        }
        if (!nativeInitialized) {
            File cfgDir = ctx.getFilesDir();
            File extDir = ctx.getExternalFilesDir(null);
            nativeInitVcpe(
                    cfgDir != null ? cfgDir.getAbsolutePath() : "",
                    extDir != null ? extDir.getAbsolutePath() : "");
            nativeInitialized = true;
        }
    }

    public static void safeSetDisplayMetrics(int w, int h) {
        if (!nativeLoaded || w <= 0 || h <= 0) return;
        try {
            nativeSetDisplayMetrics(w, h);
        } catch (Throwable ignored) {
        }
    }

    public static String getLocalWifiIp() {
        try {
            Enumeration<NetworkInterface> nifs = NetworkInterface.getNetworkInterfaces();
            while (nifs != null && nifs.hasMoreElements()) {
                NetworkInterface nif = nifs.nextElement();
                if (!nif.isUp() || nif.isLoopback()) continue;
                Enumeration<InetAddress> addrs = nif.getInetAddresses();
                while (addrs.hasMoreElements()) {
                    InetAddress addr = addrs.nextElement();
                    if (addr instanceof Inet4Address && !addr.isLoopbackAddress()) {
                        return addr.getHostAddress();
                    }
                }
            }
        } catch (Throwable ignored) {
        }
        return "127.0.0.1";
    }

    private static int inspectElfArch(InputStream in) {
        if (in == null) return 0;
        byte[] hdr = new byte[20];
        int off = 0;
        try {
            while (off < hdr.length) {
                int n = in.read(hdr, off, hdr.length - off);
                if (n < 0) break;
                off += n;
            }
        } catch (Throwable ignored) {
            return 0;
        }
        if (off < 20) return 0;
        if (hdr[0] != 0x7F || hdr[1] != 'E' || hdr[2] != 'L' || hdr[3] != 'F') return 0;
        int eiClass = hdr[4] & 0xFF;
        int eMachine = (hdr[18] & 0xFF) | ((hdr[19] & 0xFF) << 8);
        int expectedMachine = IS_X86_64 ? 62 : 183; // EM_X86_64 (62) or EM_AARCH64 (183)
        if (eiClass == 2 && eMachine == expectedMachine) return 64;
        if (eiClass == 1 || eMachine == 40 || eMachine == 3) return 32; // ELFCLASS32, EM_ARM, EM_386
        return 0;
    }

    private static boolean hasMainActivity(PackageInfo pkg) {
        if (pkg == null || pkg.activities == null) return false;
        for (ActivityInfo ai : pkg.activities) {
            if (ai != null && MINECRAFT_ACTIVITY.equals(ai.name)) {
                return true;
            }
        }
        return false;
    }

    private static boolean isCandidatePackage(PackageInfo pkg, String selfPkg) {
        if (pkg == null || pkg.packageName == null || pkg.packageName.equals(selfPkg)) {
            return false;
        }
        ApplicationInfo app = pkg.applicationInfo;
        if (app != null && app.nativeLibraryDir != null &&
                new File(app.nativeLibraryDir, "libminecraftpe.so").exists()) {
            return true;
        }
        if (hasMainActivity(pkg)) {
            return true;
        }
        String lower = pkg.packageName.toLowerCase(Locale.US);
        return lower.contains("minecraft");
    }

    public static GameInfo findMinecraft(Context ctx) {
        PackageManager pm = ctx.getPackageManager();
        String selfPkg = ctx.getPackageName();
        Map<String, PackageInfo> candidates = new LinkedHashMap<>();

        // Source 1: Installed packages scan
        try {
            List<PackageInfo> all = pm.getInstalledPackages(PackageManager.GET_ACTIVITIES);
            for (PackageInfo pkg : all) {
                if (isCandidatePackage(pkg, selfPkg)) {
                    candidates.put(pkg.packageName, pkg);
                }
            }
        } catch (Throwable ignored) {
        }

        // Source 2: Explicit known package names
        String[] known = {
            "com.mojang.minecraftpe",
            "com.mojang.minecraftbeta",
            "com.mojang.minecraftedu",
            "sdevtech.original"
        };
        for (String name : known) {
            if (!candidates.containsKey(name)) {
                try {
                    PackageInfo pi = pm.getPackageInfo(name, PackageManager.GET_ACTIVITIES);
                    if (pi != null) candidates.put(name, pi);
                } catch (Throwable ignored) {
                }
            }
        }

        // Source 3: Launcher intent query fallback (works on strict OEM ROMs)
        try {
            Intent launchQuery = new Intent(Intent.ACTION_MAIN);
            launchQuery.addCategory(Intent.CATEGORY_LAUNCHER);
            List<ResolveInfo> ris = pm.queryIntentActivities(launchQuery, 0);
            if (ris != null) {
                for (ResolveInfo ri : ris) {
                    if (ri == null || ri.activityInfo == null) continue;
                    String pkgName = ri.activityInfo.packageName;
                    String actName = ri.activityInfo.name;
                    if (pkgName == null || pkgName.equals(selfPkg) || candidates.containsKey(pkgName)) {
                        continue;
                    }
                    if (MINECRAFT_ACTIVITY.equals(actName) ||
                            pkgName.toLowerCase(Locale.US).contains("minecraft")) {
                        try {
                            PackageInfo pi = pm.getPackageInfo(pkgName, PackageManager.GET_ACTIVITIES);
                            if (pi != null) candidates.put(pkgName, pi);
                        } catch (Throwable ignored) {
                        }
                    }
                }
            }
        } catch (Throwable ignored) {
        }

        List<GameInfo> found = new ArrayList<>();
        for (PackageInfo pkg : candidates.values()) {
            ApplicationInfo app = pkg.applicationInfo;
            if (app == null) continue;
            int theme = app.theme;
            if (pkg.activities != null) {
                for (ActivityInfo ai : pkg.activities) {
                    if (ai != null && MINECRAFT_ACTIVITY.equals(ai.name) && ai.theme != 0) {
                        theme = ai.theme;
                        break;
                    }
                }
            }
            String libDir = app.nativeLibraryDir != null ? app.nativeLibraryDir : "";
            String sourceDir = app.sourceDir != null ? app.sourceDir : "";
            String[] splitDirs = app.splitSourceDirs;
            boolean hasArm64 = false;
            boolean is32Only = false;
            String apkNativeZip = "";
            boolean apkNativeStored = false;
            String diag = "";

            // 1. Check extracted nativeLibraryDir
            if (!libDir.isEmpty()) {
                File mcSo = new File(libDir, "libminecraftpe.so");
                if (mcSo.isFile()) {
                    try (FileInputStream fis = new FileInputStream(mcSo)) {
                        int arch = inspectElfArch(fis);
                        if (arch == 64) {
                            hasArm64 = true;
                            diag = "extracted " + RUNTIME_ABI;
                        } else if (arch == 32) {
                            is32Only = true;
                            diag = "extracted 32-bit libminecraftpe.so in " + libDir;
                        } else {
                            diag = "unrecognized/incompatible ELF header in " + mcSo.getAbsolutePath();
                        }
                    } catch (Throwable t) {
                        diag = "cannot read " + mcSo.getAbsolutePath() + ": " + t.getMessage();
                    }
                }
            }

            // 2. If not extracted, scan base + split APKs for uncompressed/compressed native libs
            if (!hasArm64) {
                List<String> apkPaths = new ArrayList<>();
                if (!sourceDir.isEmpty()) apkPaths.add(sourceDir);
                if (splitDirs != null) {
                    for (String s : splitDirs) {
                        if (s != null && !s.isEmpty()) apkPaths.add(s);
                    }
                }
                boolean foundArm32Zip = false;
                for (String apkPath : apkPaths) {
                    File apkFile = new File(apkPath);
                    if (!apkFile.isFile()) continue;
                    try (ZipFile zf = new ZipFile(apkFile)) {
                        ZipEntry arm64Entry = zf.getEntry(TARGET_MC_LIB_ENTRY);
                        if (arm64Entry != null) {
                            try (InputStream in = zf.getInputStream(arm64Entry)) {
                                int arch = inspectElfArch(in);
                                if (arch == 64) {
                                    hasArm64 = true;
                                    is32Only = false;
                                    apkNativeZip = apkPath;
                                    apkNativeStored = (arm64Entry.getMethod() == ZipEntry.STORED);
                                    diag = "split/zip " + RUNTIME_ABI + " (" + (apkNativeStored ? "STORED" : "DEFLATED") + ") in " + apkFile.getName();
                                    break;
                                } else if (arch == 32) {
                                    foundArm32Zip = true;
                                }
                            }
                        }
                        if (zf.getEntry(ARM32_LIB_ENTRY) != null || zf.getEntry(X86_32_LIB_ENTRY) != null) {
                            foundArm32Zip = true;
                        }
                    } catch (Throwable ignored) {
                    }
                }
                if (!hasArm64) {
                    if (foundArm32Zip || is32Only) {
                        is32Only = true;
                        if (diag.isEmpty()) {
                            diag = "32-bit Minecraft detected; 64-bit (" + RUNTIME_ABI + ") required";
                        }
                    } else if (diag.isEmpty()) {
                        diag = "libminecraftpe.so (" + RUNTIME_ABI + ") not found in " + libDir + " or " + apkPaths.size() + " APK(s)";
                    }
                }
            }

            found.add(new GameInfo(
                    pkg.packageName,
                    pkg.versionName != null ? pkg.versionName : "Unknown",
                    sourceDir,
                    splitDirs,
                    libDir,
                    theme,
                    hasArm64,
                    apkNativeZip,
                    apkNativeStored,
                    is32Only,
                    pkg.lastUpdateTime,
                    diag,
                    app.className != null ? app.className : ""));
        }

        Collections.sort(found, (a, b) -> {
            if (a.hasArm64Libs != b.hasArm64Libs) return a.hasArm64Libs ? -1 : 1;
            if (a.is32BitOnly != b.is32BitOnly) return a.is32BitOnly ? 1 : -1;
            if (MINECRAFT_PACKAGE.equals(a.packageName)) return -1;
            if (MINECRAFT_PACKAGE.equals(b.packageName)) return 1;
            return a.packageName.compareTo(b.packageName);
        });
        return found.isEmpty() ? null : found.get(0);
    }

    public static List<String> collectApkPaths(GameInfo info) {
        List<String> out = new ArrayList<>();
        if (info == null) return out;
        if (info.sourceDir != null && !info.sourceDir.isEmpty()) out.add(info.sourceDir);
        if (info.splitSourceDirs != null) {
            for (String s : info.splitSourceDirs) {
                if (s != null && !s.isEmpty() && !out.contains(s)) out.add(s);
            }
        }
        return out;
    }

    public static List<String> collectDexApkPaths(GameInfo info) {
        List<String> all = collectApkPaths(info);
        List<String> out = new ArrayList<>();
        for (String path : all) {
            File f = new File(path);
            if (!f.isFile()) continue;
            try (ZipFile zf = new ZipFile(f)) {
                if (zf.getEntry("classes.dex") != null || zf.getEntry("classes2.dex") != null) {
                    out.add(path);
                }
            } catch (Throwable ignored) {
            }
        }
        if (out.isEmpty() && info != null && info.sourceDir != null && !info.sourceDir.isEmpty()) {
            out.add(info.sourceDir);
        }
        return out;
    }

    public static List<String> collectNativeSearchPaths(GameInfo info) {
        List<String> out = new ArrayList<>();
        if (info == null) return out;
        if (info.nativeLibraryDir != null && !info.nativeLibraryDir.isEmpty()) {
            out.add(info.nativeLibraryDir);
        }
        if (!info.apkNativeZipPath.isEmpty() && info.apkNativeStored) {
            String zipEntryPath = info.apkNativeZipPath + "!/lib/" + RUNTIME_ABI;
            if (!out.contains(zipEntryPath)) {
                out.add(zipEntryPath);
            }
        }
        return out;
    }

    public static String buildDeviceReport(Context ctx) {
        StringBuilder sb = new StringBuilder();
        sb.append("Android API ").append(Build.VERSION.SDK_INT)
          .append(" (").append(Build.VERSION.RELEASE != null ? Build.VERSION.RELEASE : "?").append(")\n");
        sb.append("Device: ").append(Build.MANUFACTURER).append(' ').append(Build.MODEL).append('\n');
        sb.append("ABIs: ").append(Arrays.toString(Build.SUPPORTED_ABIS)).append('\n');
        GameInfo info = findMinecraft(ctx);
        if (info == null) {
            sb.append("Minecraft: NOT FOUND\n");
        } else {
            sb.append("Minecraft: ").append(info.packageName)
              .append(" v").append(info.versionName)
              .append(" arm64=").append(info.hasArm64Libs)
              .append(" 32bitOnly=").append(info.is32BitOnly)
              .append(" splits=").append(info.splitSourceDirs != null ? info.splitSourceDirs.length : 0)
              .append('\n');
            if (!info.nativeLibraryDir.isEmpty()) {
                sb.append("NativeDir: ").append(info.nativeLibraryDir).append('\n');
            }
            if (!info.apkNativeZipPath.isEmpty()) {
                sb.append("NativeZip: ").append(info.apkNativeZipPath)
                  .append(" stored=").append(info.apkNativeStored).append('\n');
            }
            if (!info.diagnosticSummary.isEmpty()) {
                sb.append("Info: ").append(info.diagnosticSummary).append('\n');
            }
            if (!info.applicationClassName.isEmpty()) {
                sb.append("AppClass: ").append(info.applicationClassName).append('\n');
            }
        }
        sb.append("Clinit: ").append(mcAppClinitReport).append('\n');
        String fbReport = mcFirebaseReport;
        if ("not-run".equals(fbReport) && ctx != null) {
            try {
                android.content.SharedPreferences dsp = ctx.getSharedPreferences("vcpe_diag", Context.MODE_PRIVATE);
                String lastFb = dsp.getString("last_firebase_report", "");
                if (lastFb != null && !lastFb.isEmpty()) {
                    fbReport = "not-run (last: " + lastFb + ")";
                }
            } catch (Throwable ignored) {
            }
        }
        sb.append("Firebase: ").append(fbReport).append('\n');
        return sb.toString();
    }

    public static boolean isMinecraftNativePreloaded() {
        return mcNativePreloaded;
    }

    private static void addUniqueClassLoader(List<ClassLoader> out, ClassLoader cl) {
        if (cl == null) return;
        for (ClassLoader existing : out) {
            if (existing == cl) return;
        }
        out.add(cl);
    }

    private static List<ClassLoader> collectTargetClassLoaders(Context ctx) {
        List<ClassLoader> loaders = new ArrayList<>();
        if (ctx != null) {
            addUniqueClassLoader(loaders, ctx.getClassLoader());
        }
        VcpeApp app = VcpeApp.get();
        if (app != null) {
            addUniqueClassLoader(loaders, app.getClassLoader());
        }
        addUniqueClassLoader(loaders, VcpeBridge.class.getClassLoader());

        // Also inspect LoadedApk.mClassLoader via ContextImpl.mPackageInfo
        Context cur = ctx;
        for (int depth = 0; cur != null && depth < 6; depth++) {
            try {
                Field pkgInfoField = cur.getClass().getDeclaredField("mPackageInfo");
                pkgInfoField.setAccessible(true);
                Object loadedApk = pkgInfoField.get(cur);
                if (loadedApk != null) {
                    Field clField = loadedApk.getClass().getDeclaredField("mClassLoader");
                    clField.setAccessible(true);
                    Object clObj = clField.get(loadedApk);
                    if (clObj instanceof ClassLoader) {
                        addUniqueClassLoader(loaders, (ClassLoader) clObj);
                    }
                    break;
                }
            } catch (Throwable ignored) {
            }
            if (cur instanceof ContextWrapper) {
                Context next = ((ContextWrapper) cur).getBaseContext();
                if (next == cur) break;
                cur = next;
            } else {
                break;
            }
        }
        return loaders;
    }

    public static synchronized boolean preinjectMinecraftClassLoader(Context ctx) {
        if (ctx == null) return false;
        GameInfo info = findMinecraft(ctx);
        if (info == null || !info.hasArm64Libs) return false;
        List<String> dexApkPaths = collectDexApkPaths(info);
        List<String> nativeSearchPaths = collectNativeSearchPaths(info);
        List<ClassLoader> loaders = collectTargetClassLoaders(ctx);
        for (ClassLoader cl : loaders) {
            if (!(cl instanceof BaseDexClassLoader)) continue;
            try {
                injectNativePathsOnly(cl, nativeSearchPaths);
                if (!tryLoadClass(cl, MINECRAFT_ACTIVITY)) {
                    injectDexPathsOnly(cl, dexApkPaths);
                }
                Log.i("VCPE", "Pre-injected CL=" + cl.getClass().getName()
                        + " hasMainActivity=" + tryLoadClass(cl, MINECRAFT_ACTIVITY));
            } catch (Throwable t) {
                Log.w("VCPE", "Pre-inject failed for CL=" + cl.getClass().getName(), t);
            }
        }
        // Populate Minecraft's obfuscated string/method tables (<application>.<clinit>())
        // right away so classes instantiated before onActivityPreCreated (e.g.
        // kotlinx.coroutines.DebugKt.<clinit> reading wnZz.BTdy) never hit null fields.
        initMinecraftApplicationClinit(ctx, info, ctx.getClassLoader());
        return tryLoadClass(ctx.getClassLoader(), MINECRAFT_ACTIVITY);
    }

    public static synchronized void initMinecraftApplicationClinit(
            Context ctx, GameInfo info, ClassLoader cl) {
        if (mcAppClinitDone || cl == null) return;

        // Step A: Neutralize PairIP StartupLauncher BEFORE running Application.<clinit>
        try {
            Class<?> startupCls = Class.forName("com.pairip.StartupLauncher", true, cl);
            Field launchCalled = startupCls.getDeclaredField("launchCalled");
            launchCalled.setAccessible(true);
            launchCalled.setBoolean(null, true);
        } catch (ClassNotFoundException ignored) {
        } catch (Throwable t) {
            Log.w("VCPE", "StartupLauncher guard failed", t);
        }

        // Step B: Deduplicated candidate Application classes (actual manifest className first)
        List<String> candidates = new ArrayList<>();
        if (info != null && info.applicationClassName != null && !info.applicationClassName.isEmpty()) {
            String acn = info.applicationClassName.trim();
            if (!"android.app.Application".equals(acn) && !acn.startsWith("com.vcpe.app.")) {
                candidates.add(acn);
            }
        }
        if (!candidates.contains("com.pairip.application.Application")) {
            candidates.add("com.pairip.application.Application");
        }

        // Step C: Execute ONLY <clinit>() on each candidate (never instantiate or call attachBaseContext)
        StringBuilder report = new StringBuilder();
        boolean anyOk = false;
        for (String clsName : candidates) {
            if (report.length() > 0) report.append("; ");
            try {
                Class.forName(clsName, true, cl);
                report.append(clsName).append("=OK");
                anyOk = true;
                Log.i("VCPE", "Initialized Application.<clinit>: " + clsName);
            } catch (ClassNotFoundException ignored) {
                report.append(clsName).append("=CNF");
            } catch (Throwable t) {
                String msg = t.getClass().getSimpleName() + ":" + (t.getMessage() != null ? t.getMessage() : "");
                report.append(clsName).append("=ERR(").append(msg).append(")");
                Log.w("VCPE", "Application.<clinit> failed for " + clsName, t);
                VcpeApp.recordHandledError(ctx, "Application.<clinit> failed: " + clsName, t);
            }
        }

        // Step D: Verify kotlinx.coroutines.DebugKt.<clinit> (proves obfuscated String pool is live)
        boolean debugKtOk = false;
        try {
            Class.forName("kotlinx.coroutines.DebugKt", true, cl);
            report.append("; DebugKt=OK");
            debugKtOk = true;
        } catch (ClassNotFoundException ignored) {
            report.append("; DebugKt=CNF");
        } catch (Throwable t) {
            Throwable root = t;
            while (root.getCause() != null && root.getCause() != root) root = root.getCause();
            String rmsg = root.getClass().getSimpleName() + ":" + (root.getMessage() != null ? root.getMessage() : "");
            report.append("; DebugKt=ERR(").append(rmsg).append(")");
            Log.w("VCPE", "DebugKt.<clinit> verification failed", t);
            VcpeApp.recordHandledError(ctx, "DebugKt.<clinit> failed", t);
        }

        mcAppClinitReport = report.toString();
        if (anyOk || debugKtOk) {
            mcAppClinitDone = true;
        }
    }

    public static synchronized GameInfo ensureMinecraftRuntimePrepared(Context ctx) throws Exception {
        GameInfo info = findMinecraft(ctx);
        if (info == null) {
            throw new IOException("Minecraft Bedrock was not found on this device.");
        }
        if (info.is32BitOnly) {
            throw new IOException("Installed Minecraft is 32-bit. VCPE requires 64-bit (" + RUNTIME_ABI + ") Minecraft Bedrock.");
        }
        if (!info.hasArm64Libs) {
            String reason = !info.diagnosticSummary.isEmpty()
                    ? info.diagnosticSummary
                    : (RUNTIME_ABI + " libminecraftpe.so was not found in " + info.nativeLibraryDir);
            throw new IOException(reason);
        }

        List<String> allApkPaths = collectApkPaths(info);
        List<String> dexApkPaths = collectDexApkPaths(info);
        List<String> nativeSearchPaths = collectNativeSearchPaths(info);

        List<ClassLoader> loaders = collectTargetClassLoaders(ctx);
        for (ClassLoader cl : loaders) {
            if (cl instanceof BaseDexClassLoader) {
                injectDexAndNativeLibs(cl, dexApkPaths, nativeSearchPaths);
            }
        }

        ClassLoader primaryCl = ctx.getClassLoader();
        VcpeApp app = VcpeApp.get();
        if (app != null) {
            app.attachMinecraftAssets(ctx, allApkPaths, info.mainThemeResId);
        }

        if (!mcNativePreloaded) {
            preloadMinecraftLibraries(ctx, info, primaryCl);
            mcNativePreloaded = true;
        }
        initMinecraftRuntimeHelpers(ctx, primaryCl);

        ensureNativeInitialized(ctx);
        nativeAttachGameHooks();

        // Verify MainActivity is resolvable from both ctx and application ClassLoaders
        Class.forName(MINECRAFT_ACTIVITY, false, primaryCl);
        if (app != null && app.getClassLoader() != null && app.getClassLoader() != primaryCl) {
            Class.forName(MINECRAFT_ACTIVITY, false, app.getClassLoader());
        }
        return info;
    }

    public static Intent prepareMinecraftLaunch(Activity host) throws Exception {
        ensureMinecraftRuntimePrepared(host);
        Class<?> mainActClass = Class.forName(MINECRAFT_ACTIVITY, false, host.getClassLoader());
        return new Intent(host, mainActClass);
    }

    private static String readMinecraftStringRes(Context ctx, GameInfo info, String resName, String fallback) {
        if (ctx == null || resName == null || resName.isEmpty()) return fallback;
        List<String> pkgs = new ArrayList<>();
        if (info != null && info.packageName != null && !info.packageName.isEmpty()) {
            pkgs.add(info.packageName);
        }
        if (!pkgs.contains(MINECRAFT_PACKAGE)) {
            pkgs.add(MINECRAFT_PACKAGE);
        }
        for (String pkg : pkgs) {
            try {
                Context mcCtx = ctx.createPackageContext(pkg, 0);
                android.content.res.Resources res = mcCtx.getResources();
                if (res != null) {
                    int id = res.getIdentifier(resName, "string", pkg);
                    if (id != 0) {
                        String val = res.getString(id);
                        if (val != null && !val.trim().isEmpty()) {
                            return val.trim();
                        }
                    }
                }
            } catch (Throwable ignored) {
            }
        }
        return fallback;
    }

    private static void guardNotificationListenerToken(ClassLoader cl) {
        try {
            Class<?> nlsCls = Class.forName("com.mojang.minecraftpe.NotificationListenerService", true, cl);
            Field tokField = nlsCls.getDeclaredField("sDeviceRegistrationToken");
            tokField.setAccessible(true);
            Object cur = tokField.get(null);
            if (!(cur instanceof String) || ((String) cur).isEmpty()) {
                tokField.set(null, "vcpe-fallback-token");
            }
        } catch (Throwable ignored) {
        }
    }

    private static void initMinecraftFirebase(Context ctx, GameInfo info, ClassLoader cl) {
        if (ctx == null || cl == null) return;
        Context appCtx = ctx.getApplicationContext() != null ? ctx.getApplicationContext() : ctx;
        try {
            String appId = readMinecraftStringRes(
                    appCtx, info, "google_app_id", "1:486187589451:android:b2331110821fe2304bd2ce");
            String apiKey = readMinecraftStringRes(
                    appCtx, info, "google_api_key", "AIzaSyC-QelK5mHbkAkFa-4s_enjDuIGAtNXyB4");
            String projectId = readMinecraftStringRes(
                    appCtx, info, "project_id", "minecraft-bedrock-57580");
            String senderId = readMinecraftStringRes(
                    appCtx, info, "gcm_defaultSenderId", "486187589451");
            String dbUrl = readMinecraftStringRes(
                    appCtx, info, "firebase_database_url", "https://minecraft-bedrock-57580.firebaseio.com");

            Class<?> fbAppCls = Class.forName("com.google.firebase.FirebaseApp", true, cl);
            Method getApps = fbAppCls.getMethod("getApps", Context.class);
            Object appsObj = getApps.invoke(null, appCtx);
            boolean empty = !(appsObj instanceof List) || ((List<?>) appsObj).isEmpty();
            if (empty) {
                Class<?> optsCls = Class.forName("com.google.firebase.FirebaseOptions", true, cl);
                Class<?> builderCls = Class.forName("com.google.firebase.FirebaseOptions$Builder", true, cl);
                Object builder = builderCls.getConstructor().newInstance();
                builderCls.getMethod("setApplicationId", String.class).invoke(builder, appId);
                builderCls.getMethod("setApiKey", String.class).invoke(builder, apiKey);
                builderCls.getMethod("setProjectId", String.class).invoke(builder, projectId);
                builderCls.getMethod("setGcmSenderId", String.class).invoke(builder, senderId);
                if (dbUrl != null && !dbUrl.isEmpty()) {
                    try {
                        builderCls.getMethod("setDatabaseUrl", String.class).invoke(builder, dbUrl);
                    } catch (Throwable ignored) {
                    }
                }
                Object opts = builderCls.getMethod("build").invoke(builder);
                fbAppCls.getMethod("initializeApp", Context.class, optsCls).invoke(null, appCtx, opts);
            }
            fbAppCls.getMethod("getInstance").invoke(null);

            Class<?> fcmCls = Class.forName("com.google.firebase.messaging.FirebaseMessaging", true, cl);
            fcmCls.getMethod("getInstance").invoke(null);
            mcFirebaseReport = "OK (app+fcm)";
            try {
                appCtx.getSharedPreferences("vcpe_diag", Context.MODE_PRIVATE)
                      .edit().putString("last_firebase_report", mcFirebaseReport).apply();
            } catch (Throwable ignored) {
            }
            Log.i("VCPE", "Initialized FirebaseApp + FirebaseMessaging");
        } catch (Throwable t) {
            Throwable root = t;
            while (root.getCause() != null && root.getCause() != root) {
                root = root.getCause();
            }
            String msg = root.getClass().getSimpleName() + (root.getMessage() != null ? ": " + root.getMessage() : "");
            mcFirebaseReport = "FALLBACK (" + msg + ")";
            try {
                appCtx.getSharedPreferences("vcpe_diag", Context.MODE_PRIVATE)
                      .edit().putString("last_firebase_report", mcFirebaseReport).apply();
            } catch (Throwable ignored) {
            }
            Log.w("VCPE", "Firebase init failed, seeding NotificationListenerService fallback token: " + msg);
            guardNotificationListenerToken(cl);
        }
    }

    public static synchronized void initMinecraftRuntimeHelpers(Context ctx, ClassLoader cl) {
        if (mcRuntimeHelpersInit || cl == null) return;
        mcRuntimeHelpersInit = true;

        GameInfo mcInfo = findMinecraft(ctx);

        // 1. Ensure Minecraft's <application>.<clinit>() string/method tables are initialized
        initMinecraftApplicationClinit(ctx, mcInfo, cl);

        // 2. Force XAL to use its built-in WebKitWebViewController instead of Custom Tabs
        //    so ms-xal-0000000048183522://auth never gets hijacked by installed Minecraft.
        try {
            Class<?> selectorCls = Class.forName("com.microsoft.xal.browser.BrowserSelector", true, cl);
            Field mapField = selectorCls.getDeclaredField("customTabsAllowedBrowsers");
            mapField.setAccessible(true);
            Object mapObj = mapField.get(null);
            if (mapObj instanceof Map) {
                try {
                    ((Map<?, ?>) mapObj).clear();
                } catch (UnsupportedOperationException uoe) {
                    mapField.set(null, new HashMap<String, String>());
                }
            }
            Log.i("VCPE", "Cleared XAL customTabsAllowedBrowsers -> WebKitWebViewController enabled");
        } catch (ClassNotFoundException ignored) {
        } catch (Throwable t) {
            Log.w("VCPE", "BrowserSelector patch failed", t);
            VcpeApp.recordHandledError(ctx, "BrowserSelector patch failed", t);
        }

        // 3. Initialize LifecycleDispatcher + ProcessLifecycleOwner.Companion on main thread
        //    (needed by XAL PresenceManager$1.run() and PresenceWriterAndroid ctor!).
        if (ctx != null) {
            final Context appCtx = ctx.getApplicationContext() != null ? ctx.getApplicationContext() : ctx;
            final Runnable initLifecycle = () -> {
                try {
                    Class<?> dispCls = Class.forName("androidx.lifecycle.LifecycleDispatcher", true, cl);
                    Method dispInit = dispCls.getDeclaredMethod("init", Context.class);
                    dispInit.setAccessible(true);
                    dispInit.invoke(null, appCtx);
                    Log.i("VCPE", "Initialized LifecycleDispatcher");
                } catch (ClassNotFoundException ignored) {
                } catch (Throwable t) {
                    Log.w("VCPE", "LifecycleDispatcher init skipped/failed: " + t.getMessage());
                }
                try {
                    Class<?> ploCls = Class.forName("androidx.lifecycle.ProcessLifecycleOwner", true, cl);
                    boolean invoked = false;
                    try {
                        Field compField = ploCls.getDeclaredField("Companion");
                        compField.setAccessible(true);
                        Object comp = compField.get(null);
                        if (comp != null) {
                            Method m = comp.getClass().getDeclaredMethod("init$lifecycle_process_release", Context.class);
                            m.setAccessible(true);
                            m.invoke(comp, appCtx);
                            invoked = true;
                            Log.i("VCPE", "Initialized ProcessLifecycleOwner.Companion");
                        }
                    } catch (NoSuchFieldException | NoSuchMethodException ignored) {
                    }
                    if (!invoked) {
                        Method initMethod = null;
                        try {
                            initMethod = ploCls.getDeclaredMethod("init$lifecycle_process_release", Context.class);
                        } catch (NoSuchMethodException ignored) {
                            initMethod = ploCls.getDeclaredMethod("init", Context.class);
                        }
                        initMethod.setAccessible(true);
                        initMethod.invoke(null, appCtx);
                        Log.i("VCPE", "Initialized ProcessLifecycleOwner (static)");
                    }
                } catch (ClassNotFoundException ignored) {
                } catch (Throwable t) {
                    Log.w("VCPE", "ProcessLifecycleOwner init skipped/failed: " + t.getMessage());
                    VcpeApp.recordHandledError(appCtx, "ProcessLifecycleOwner init failed", t);
                }
            };
            if (Looper.myLooper() == Looper.getMainLooper()) {
                initLifecycle.run();
            } else {
                final CountDownLatch latch = new CountDownLatch(1);
                new Handler(Looper.getMainLooper()).post(() -> {
                    try {
                        initLifecycle.run();
                    } finally {
                        latch.countDown();
                    }
                });
                try {
                    latch.await(2, TimeUnit.SECONDS);
                } catch (InterruptedException ignored) {
                    Thread.currentThread().interrupt();
                }
            }
        }

        // 4. Pre-warm XAL Ecdsa (Conscrypt provider setup after libconscrypt_jni.so load).
        try {
            Class.forName("com.microsoft.xal.crypto.Ecdsa", true, cl);
            Log.i("VCPE", "Pre-warmed com.microsoft.xal.crypto.Ecdsa");
        } catch (ClassNotFoundException ignored) {
        } catch (Throwable t) {
            Log.w("VCPE", "Ecdsa pre-warm failed", t);
            VcpeApp.recordHandledError(ctx, "Ecdsa pre-warm failed", t);
        }

        // 5. Initialize FirebaseApp + guard NotificationListenerService so Xbox Sign-In threads
        //    never crash with IllegalStateException: Default FirebaseApp is not initialized.
        initMinecraftFirebase(ctx, mcInfo, cl);

        // 6. Initialize Play Games SDK safely (used by Social::XboxLiveServices::init)
        //    and confirm MainActivity UI callback methods exist on the target APK.
        if (ctx != null) {
            Context appCtx = ctx.getApplicationContext() != null ? ctx.getApplicationContext() : ctx;
            try {
                Class<?> pgsCls = Class.forName("com.google.android.gms.games.PlayGamesSdk", true, cl);
                Method initMethod = pgsCls.getMethod("initialize", Context.class);
                initMethod.invoke(null, appCtx);
                Log.i("VCPE", "Initialized PlayGamesSdk");
            } catch (ClassNotFoundException ignored) {
            } catch (Throwable t) {
                Log.w("VCPE", "PlayGamesSdk init failed: " + t.getMessage(), t);
            }
        }
        try {
            Class<?> maCls = Class.forName(MINECRAFT_ACTIVITY, false, cl);
            boolean hasRun = false;
            boolean hasNativeRun = false;
            try {
                maCls.getDeclaredMethod("runNativeCallbackOnUiThread", long.class);
                hasRun = true;
            } catch (NoSuchMethodException ignored) {
            }
            try {
                maCls.getDeclaredMethod("nativeRunNativeCallbackOnUiThread", long.class);
                hasNativeRun = true;
            } catch (NoSuchMethodException ignored) {
            }
            Log.i("VCPE", "MainActivity UI callbacks: runNativeCallbackOnUiThread=" + hasRun
                    + " nativeRunNativeCallbackOnUiThread=" + hasNativeRun);
        } catch (Throwable t) {
            Log.w("VCPE", "MainActivity callback inspection failed: " + t.getMessage());
        }
    }

    public static void injectAndLaunch(Activity host) throws Exception {
        Intent intent = prepareMinecraftLaunch(host);
        host.runOnUiThread(() -> {
            try {
                host.startActivity(intent);
            } catch (Throwable t) {
                VcpeApp.recordHandledError(host, "startActivity failed", t);
            }
        });
    }

    private static File ensureExtractedNativeLibs(Context ctx, GameInfo info) throws IOException {
        File cacheRoot = ctx.getCodeCacheDir() != null ? ctx.getCodeCacheDir() : ctx.getCacheDir();
        if (cacheRoot == null) {
            throw new IOException("No cache directory available for split-APK native extraction.");
        }
        String safePkg = info.packageName.replace('.', '_');
        File outDir = new File(cacheRoot, "mc_libs_" + safePkg + "_" + info.lastUpdateTime);
        File ready = new File(outDir, ".ready");
        if (ready.isFile() && new File(outDir, "libminecraftpe.so").isFile()) {
            return outDir;
        }
        if (!outDir.isDirectory() && !outDir.mkdirs()) {
            throw new IOException("Failed to create extraction directory: " + outDir.getAbsolutePath());
        }

        // Clean stale extracted dirs for the same package
        File[] siblings = cacheRoot.listFiles();
        if (siblings != null) {
            String prefix = "mc_libs_" + safePkg + "_";
            for (File sib : siblings) {
                if (sib.isDirectory() && sib.getName().startsWith(prefix) && !sib.equals(outDir)) {
                    deleteRecursively(sib);
                }
            }
        }

        int extractedCount = 0;
        List<String> apkPaths = collectApkPaths(info);
        // Put apkNativeZipPath first if present
        if (!info.apkNativeZipPath.isEmpty()) {
            apkPaths.remove(info.apkNativeZipPath);
            apkPaths.add(0, info.apkNativeZipPath);
        }
        byte[] buf = new byte[65536];
        for (String apkPath : apkPaths) {
            File apkFile = new File(apkPath);
            if (!apkFile.isFile()) continue;
            try (ZipFile zf = new ZipFile(apkFile)) {
                Enumeration<? extends ZipEntry> entries = zf.entries();
                while (entries.hasMoreElements()) {
                    ZipEntry ze = entries.nextElement();
                    if (ze.isDirectory()) continue;
                    String name = ze.getName();
                    if (!name.startsWith(TARGET_LIB_PREFIX) || !name.endsWith(".so")) continue;
                    String soName = name.substring(TARGET_LIB_PREFIX.length());
                    if (soName.contains("/") || soName.isEmpty()) continue;
                    File dst = new File(outDir, soName);
                    File tmp = new File(outDir, soName + ".tmp");
                    try (InputStream in = zf.getInputStream(ze);
                         FileOutputStream out = new FileOutputStream(tmp)) {
                        int n;
                        while ((n = in.read(buf)) > 0) {
                            out.write(buf, 0, n);
                        }
                    }
                    if (!tmp.renameTo(dst)) {
                        dst.delete();
                        if (!tmp.renameTo(dst)) {
                            tmp.delete();
                            throw new IOException("Failed to finalize extracted library: " + soName);
                        }
                    }
                    extractedCount++;
                }
            }
        }
        if (extractedCount == 0 || !new File(outDir, "libminecraftpe.so").isFile()) {
            throw new IOException("No " + RUNTIME_ABI + " native libraries could be extracted from Minecraft APK.");
        }
        try (FileOutputStream marker = new FileOutputStream(ready)) {
            marker.write("ok\n".getBytes("UTF-8"));
        }
        return outDir;
    }

    private static void deleteRecursively(File f) {
        if (f == null || !f.exists()) return;
        if (f.isDirectory()) {
            File[] kids = f.listFiles();
            if (kids != null) {
                for (File k : kids) deleteRecursively(k);
            }
        }
        f.delete();
    }

    private static List<String> listArm64SoNamesInApks(GameInfo info) {
        Set<String> names = new HashSet<>();
        for (String apkPath : collectApkPaths(info)) {
            File f = new File(apkPath);
            if (!f.isFile()) continue;
            try (ZipFile zf = new ZipFile(f)) {
                Enumeration<? extends ZipEntry> entries = zf.entries();
                while (entries.hasMoreElements()) {
                    ZipEntry ze = entries.nextElement();
                    if (ze.isDirectory()) continue;
                    String name = ze.getName();
                    if (name.startsWith(TARGET_LIB_PREFIX) && name.endsWith(".so")) {
                        String so = name.substring(TARGET_LIB_PREFIX.length());
                        if (!so.isEmpty() && !so.contains("/")) {
                            names.add(so);
                        }
                    }
                }
            } catch (Throwable ignored) {
            }
        }
        List<String> sorted = new ArrayList<>(names);
        Collections.sort(sorted);
        return sorted;
    }

    private static Map<String, String> buildSoPathMap(GameInfo info, boolean zipMode) {
        Map<String, String> map = new LinkedHashMap<>();
        for (String apkPath : collectApkPaths(info)) {
            File f = new File(apkPath);
            if (!f.isFile()) continue;
            try (ZipFile zf = new ZipFile(f)) {
                Enumeration<? extends ZipEntry> entries = zf.entries();
                while (entries.hasMoreElements()) {
                    ZipEntry ze = entries.nextElement();
                    if (ze.isDirectory()) continue;
                    String name = ze.getName();
                    if (!name.startsWith(TARGET_LIB_PREFIX) || !name.endsWith(".so")) continue;
                    String so = name.substring(TARGET_LIB_PREFIX.length());
                    if (so.isEmpty() || so.contains("/") || map.containsKey(so)) continue;
                    if (zipMode) {
                        if (ze.getMethod() == ZipEntry.STORED) {
                            map.put(so, apkPath + "!/" + name);
                        }
                    }
                }
            } catch (Throwable ignored) {
            }
        }
        return map;
    }

    private static final String[] PRIORITY_MC_LIBS = {
        "libc++_shared.so",
        "libconscrypt_jni.so",
        "libmaesdk.so",
        "libHttpClient.Android.so",
        "libPlayFabMultiplayer.so",
        "libfmod.so",
        "libMediaDecoders_Android.so",
        "libpairipcore.so",
    };

    private static void preloadFromDirectory(String nativeLibDir) {
        Set<String> loaded = new HashSet<>();
        for (String name : PRIORITY_MC_LIBS) {
            File f = new File(nativeLibDir, name);
            if (f.isFile()) {
                try {
                    System.load(f.getAbsolutePath());
                    loaded.add(f.getName());
                } catch (UnsatisfiedLinkError ignored) {
                }
            }
        }
        File dir = new File(nativeLibDir);
        File[] allSos = dir.listFiles((d, n) -> n.endsWith(".so") && !"libminecraftpe.so".equals(n));
        List<File> pending = new ArrayList<>();
        if (allSos != null) {
            Arrays.sort(allSos, (a, b) -> a.getName().compareTo(b.getName()));
            for (File f : allSos) {
                if (!loaded.contains(f.getName())) pending.add(f);
            }
        }
        for (int pass = 0; pass < 3 && !pending.isEmpty(); pass++) {
            List<File> next = new ArrayList<>();
            boolean progress = false;
            for (File f : pending) {
                try {
                    System.load(f.getAbsolutePath());
                    loaded.add(f.getName());
                    progress = true;
                } catch (UnsatisfiedLinkError e) {
                    next.add(f);
                }
            }
            pending = next;
            if (!progress) break;
        }
        System.load(new File(nativeLibDir, "libminecraftpe.so").getAbsolutePath());
        for (File f : pending) {
            try {
                System.load(f.getAbsolutePath());
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
    }

    private static void preloadFromZipPaths(Map<String, String> soMap) {
        Set<String> loaded = new HashSet<>();
        for (String name : PRIORITY_MC_LIBS) {
            String path = soMap.get(name);
            if (path != null) {
                try {
                    System.load(path);
                    loaded.add(name);
                } catch (UnsatisfiedLinkError ignored) {
                }
            }
        }
        List<String> pending = new ArrayList<>();
        for (String name : soMap.keySet()) {
            if (!"libminecraftpe.so".equals(name) && !loaded.contains(name)) {
                pending.add(name);
            }
        }
        Collections.sort(pending);
        for (int pass = 0; pass < 3 && !pending.isEmpty(); pass++) {
            List<String> next = new ArrayList<>();
            boolean progress = false;
            for (String name : pending) {
                try {
                    System.load(soMap.get(name));
                    loaded.add(name);
                    progress = true;
                } catch (UnsatisfiedLinkError e) {
                    next.add(name);
                }
            }
            pending = next;
            if (!progress) break;
        }
        String mcPath = soMap.get("libminecraftpe.so");
        if (mcPath == null) {
            throw new UnsatisfiedLinkError("libminecraftpe.so entry missing in split APK map");
        }
        System.load(mcPath);
        for (String name : pending) {
            try {
                System.load(soMap.get(name));
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
    }

    private static void preloadMinecraftLibraries(Context ctx, GameInfo info, ClassLoader cl) throws Exception {
        // Case A: Standard extracted nativeLibraryDir
        if (!info.nativeLibraryDir.isEmpty() &&
                new File(info.nativeLibraryDir, "libminecraftpe.so").isFile()) {
            preloadFromDirectory(info.nativeLibraryDir);
            return;
        }

        // Case B: Split APK with STORED native libraries (try direct zip dlopen)
        if (!info.apkNativeZipPath.isEmpty() && info.apkNativeStored) {
            boolean foundByCl = false;
            if (cl instanceof BaseDexClassLoader) {
                try {
                    foundByCl = ((BaseDexClassLoader) cl).findLibrary("minecraftpe") != null;
                } catch (Throwable ignored) {
                }
            }
            if (foundByCl) {
                Map<String, String> soMap = buildSoPathMap(info, true);
                if (soMap.containsKey("libminecraftpe.so")) {
                    try {
                        preloadFromZipPaths(soMap);
                        return;
                    } catch (Throwable ignored) {
                        // Fall through to Case C extraction fallback
                    }
                }
            }
        }

        // Case C: Extract ARM64 .so files from split APK(s) into private codeCacheDir
        File extractedDir = ensureExtractedNativeLibs(ctx, info);
        injectNativePathsOnly(cl, Collections.singletonList(extractedDir.getAbsolutePath()));
        preloadFromDirectory(extractedDir.getAbsolutePath());
    }

    // Backwards-compatible 3-arg overload
    public static void injectDexAndNativeLibs(
            ClassLoader classLoader, List<String> apkPaths, String nativeLibDir) throws Exception {
        List<String> nativePaths = new ArrayList<>();
        if (nativeLibDir != null && !nativeLibDir.isEmpty()) {
            nativePaths.add(nativeLibDir);
        }
        injectDexAndNativeLibs(classLoader, apkPaths, nativePaths);
    }

    public static void injectDexAndNativeLibs(
            ClassLoader classLoader, List<String> dexApkPaths, List<String> nativeSearchPaths) throws Exception {
        if (!(classLoader instanceof BaseDexClassLoader)) {
            throw new IllegalStateException("Expected BaseDexClassLoader");
        }
        if (nativeSearchPaths != null && !nativeSearchPaths.isEmpty()) {
            injectNativePathsOnly(classLoader, nativeSearchPaths);
        }
        if (dexApkPaths != null && !dexApkPaths.isEmpty()) {
            injectDexPathsOnly(classLoader, dexApkPaths);
        }
    }

    private static boolean tryLoadClass(ClassLoader cl, String name) {
        try {
            Class.forName(name, false, cl);
            return true;
        } catch (Throwable ignored) {
            return false;
        }
    }

    @SuppressWarnings("unchecked")
    private static void injectNativePathsOnly(ClassLoader classLoader, List<String> nativeSearchPaths) {
        if (nativeSearchPaths == null || nativeSearchPaths.isEmpty()) return;

        // Tier 1: BaseDexClassLoader.addNativePath(Collection<String>) (Android 9-16)
        try {
            Method addNativePath = BaseDexClassLoader.class.getDeclaredMethod("addNativePath", Collection.class);
            addNativePath.setAccessible(true);
            addNativePath.invoke(classLoader, nativeSearchPaths);
            return;
        } catch (Throwable ignored) {
        }

        // Tier 2: DexPathList reflection fallback
        try {
            Field pathListField = BaseDexClassLoader.class.getDeclaredField("pathList");
            pathListField.setAccessible(true);
            Object pathList = pathListField.get(classLoader);
            Class<?> pathListCls = pathList.getClass();

            List<File> plainDirs = new ArrayList<>();
            List<String> zipEntries = new ArrayList<>();
            for (String p : nativeSearchPaths) {
                if (p == null || p.isEmpty()) continue;
                int bang = p.indexOf("!/");
                if (bang > 0) {
                    zipEntries.add(p);
                } else {
                    plainDirs.add(new File(p));
                }
            }

            if (!plainDirs.isEmpty()) {
                try {
                    Field nativeDirsField = pathListCls.getDeclaredField("nativeLibraryDirectories");
                    nativeDirsField.setAccessible(true);
                    List<File> dirs = (List<File>) nativeDirsField.get(pathList);
                    if (dirs != null) {
                        List<File> updated = new ArrayList<>(dirs);
                        for (File d : plainDirs) {
                            if (!updated.contains(d)) updated.add(d);
                        }
                        nativeDirsField.set(pathList, updated);
                    }
                } catch (Throwable ignored) {
                }
            }

            try {
                Field nativeElemsField = pathListCls.getDeclaredField("nativeLibraryPathElements");
                nativeElemsField.setAccessible(true);
                Object curElems = nativeElemsField.get(pathList);
                Object added = null;

                if (!plainDirs.isEmpty()) {
                    try {
                        Method makePathElems = pathListCls.getDeclaredMethod("makePathElements", List.class);
                        makePathElems.setAccessible(true);
                        added = makePathElems.invoke(null, plainDirs);
                    } catch (Throwable ignored) {
                    }
                }

                if (!zipEntries.isEmpty() && curElems != null) {
                    Class<?> elemCls = Class.forName("dalvik.system.DexPathList$NativeLibraryElement");
                    Constructor<?> zipCtor = elemCls.getDeclaredConstructor(File.class, String.class);
                    zipCtor.setAccessible(true);
                    Object zipArr = Array.newInstance(elemCls, zipEntries.size());
                    for (int i = 0; i < zipEntries.size(); i++) {
                        String entry = zipEntries.get(i);
                        int bang = entry.indexOf("!/");
                        File zipFile = new File(entry.substring(0, bang));
                        String subDir = entry.substring(bang + 2);
                        Array.set(zipArr, i, zipCtor.newInstance(zipFile, subDir));
                    }
                    added = concatArrays(added, zipArr);
                }

                if (added != null) {
                    nativeElemsField.set(pathList, concatArrays(curElems, added));
                }
            } catch (Throwable ignored) {
            }
        } catch (Throwable ignored) {
        }
    }

    private static void injectDexPathsOnly(ClassLoader classLoader, List<String> dexApkPaths) throws Exception {
        if (tryLoadClass(classLoader, MINECRAFT_ACTIVITY)) {
            return;
        }

        // Tier 1: BaseDexClassLoader.addDexPath(String) (Android 9-16)
        boolean usedAddDexPath = false;
        try {
            Method addDexPath = BaseDexClassLoader.class.getDeclaredMethod("addDexPath", String.class);
            addDexPath.setAccessible(true);
            for (String p : dexApkPaths) {
                if (p != null && !p.isEmpty()) {
                    addDexPath.invoke(classLoader, p);
                    usedAddDexPath = true;
                }
            }
        } catch (Throwable ignored) {
        }
        if (usedAddDexPath && tryLoadClass(classLoader, MINECRAFT_ACTIVITY)) {
            return;
        }

        // Tier 2: DexPathList reflection fallback (5-arg, 4-arg, 3-arg overloads)
        Field pathListField = BaseDexClassLoader.class.getDeclaredField("pathList");
        pathListField.setAccessible(true);
        Object pathList = pathListField.get(classLoader);
        Class<?> pathListCls = pathList.getClass();

        List<File> dexFiles = new ArrayList<>();
        for (String p : dexApkPaths) {
            if (p != null && !p.isEmpty()) dexFiles.add(new File(p));
        }
        Field dexElemsField = pathListCls.getDeclaredField("dexElements");
        dexElemsField.setAccessible(true);
        Object current = dexElemsField.get(pathList);
        Object extra = makeDexElements(pathListCls, pathList, classLoader, dexFiles);
        dexElemsField.set(pathList, concatArrays(current, extra));
    }

    private static Object makeDexElements(
            Class<?> pathListCls, Object pathList, ClassLoader loader, List<File> files) throws Exception {
        ArrayList<IOException> suppressed = new ArrayList<>();
        try {
            Method m = pathListCls.getDeclaredMethod(
                    "makeDexElements", List.class, File.class, List.class, ClassLoader.class, boolean.class);
            m.setAccessible(true);
            return m.invoke(pathList, files, null, suppressed, loader, false);
        } catch (NoSuchMethodException ignored) {
        }
        try {
            Method m = pathListCls.getDeclaredMethod(
                    "makeDexElements", List.class, File.class, List.class, ClassLoader.class);
            m.setAccessible(true);
            return m.invoke(pathList, files, null, suppressed, loader);
        } catch (NoSuchMethodException ignored) {
        }
        Method m = pathListCls.getDeclaredMethod("makePathElements", List.class, File.class, List.class);
        m.setAccessible(true);
        return m.invoke(null, files, null, suppressed);
    }

    private static Object concatArrays(Object first, Object second) {
        if (first == null) return second;
        if (second == null) return first;
        Class<?> comp = first.getClass().getComponentType();
        int lenA = Array.getLength(first);
        int lenB = Array.getLength(second);
        Object out = Array.newInstance(comp, lenA + lenB);
        System.arraycopy(first, 0, out, 0, lenA);
        System.arraycopy(second, 0, out, lenA, lenB);
        return out;
    }
}

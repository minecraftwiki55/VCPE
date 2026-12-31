package com.vcpe.app;

import android.content.Context;
import android.net.ConnectivityManager;
import android.net.LinkProperties;
import android.net.Network;
import android.util.Log;
import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.SocketAddress;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.util.Base64;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import javax.net.ssl.HostnameVerifier;
import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.SNIHostName;
import javax.net.ssl.SSLParameters;
import javax.net.ssl.SSLSession;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;
import org.json.JSONArray;
import org.json.JSONObject;

public final class VcpeTunnelManager {
    private static final String TAG = "VCPE-Tunnel";
    private static final Pattern TRY_CF_PATTERN =
            Pattern.compile("https://[a-z0-9-]+\\.trycloudflare\\.com");
    private static final SecureRandom RNG = new SecureRandom();
    private static final Object LOCK = new Object();

    // Host state
    private static volatile Process hostProc = null;
    private static volatile Thread hostLogThread = null;
    private static volatile boolean hostStarting = false;
    private static volatile boolean hostLive = false;
    private static volatile boolean hostUserStopped = false;
    private static volatile boolean hostPrivate = false;
    private static volatile String hostUrl = "";
    private static volatile String hostCode = "";
    private static volatile String hostStatus = "OFFLINE";

    // Guest state
    private static volatile boolean guestConnecting = false;
    private static volatile boolean guestLive = false;
    private static volatile String guestHost = "";
    private static volatile String guestLabel = "";
    private static volatile int guestLocalPort = 0;
    private static volatile String guestStatus = "OFFLINE";
    private static volatile SSLSocket guestSslSocket = null;
    private static volatile DatagramSocket guestUdpSocket = null;
    private static volatile SocketAddress guestLastPeer = null;
    private static volatile boolean guestStopFlag = false;
    private static volatile Thread guestRxThread = null;
    private static volatile Thread guestTxThread = null;

    public static final class RoomProbe {
        public final String name;
        public final boolean isPrivate;
        public final int players;
        public final int max;

        public RoomProbe(String name, boolean isPrivate, int players, int max) {
            this.name = name;
            this.isPrivate = isPrivate;
            this.players = players;
            this.max = max;
        }
    }

    private VcpeTunnelManager() {}

    public static String generateCode6() {
        int val = 100000 + RNG.nextInt(900000);
        return String.valueOf(val);
    }

    public static boolean isValidCode6(String s) {
        if (s == null || s.length() != 6) return false;
        for (int i = 0; i < 6; i++) {
            char c = s.charAt(i);
            if (c < '0' || c > '9') return false;
        }
        return true;
    }

    public static String normalizeHost(String raw) {
        if (raw == null) return "";
        String s = raw.trim().toLowerCase(Locale.US);
        if (s.startsWith("https://")) s = s.substring(8);
        else if (s.startsWith("http://")) s = s.substring(7);
        else if (s.startsWith("wss://")) s = s.substring(6);
        int slash = s.indexOf('/');
        if (slash >= 0) s = s.substring(0, slash);
        int colon = s.indexOf(':');
        if (colon >= 0) s = s.substring(0, colon);
        s = s.trim();
        if (s.isEmpty()) return "";
        if (!s.contains(".")) {
            s = s + ".trycloudflare.com";
        }
        return s;
    }

    public static String slugFromUrl(String url) {
        String h = normalizeHost(url);
        String sfx = ".trycloudflare.com";
        if (h.endsWith(sfx)) {
            return h.substring(0, h.length() - sfx.length());
        }
        return h;
    }

    public static boolean isHostLive() { return hostLive; }
    public static boolean isHostStarting() { return hostStarting; }
    public static boolean isHostPrivate() { return hostPrivate; }
    public static String getHostUrl() { return hostUrl; }
    public static String getHostCode() { return hostCode; }
    public static String getHostStatus() { return hostStatus; }

    public static boolean isGuestLive() { return guestLive; }
    public static boolean isGuestConnecting() { return guestConnecting; }
    public static String getGuestLabel() { return guestLabel; }
    public static int getGuestLocalPort() { return guestLocalPort; }
    public static String getGuestStatus() { return guestStatus; }

    private static void pushNativeState() {
        try {
            VcpeBridge.nativeSetTunnelState(
                    hostLive, hostStarting, hostUrl, hostPrivate, hostCode,
                    guestLive, guestLabel, guestLocalPort, guestStatus);
        } catch (Throwable ignored) {
        }
    }

    public static void joinFromGame(String rawAddr, String code6) {
        Context ctx = VcpeApp.get();
        if (ctx == null) return;
        connectGuestTunnel(ctx, rawAddr, code6, null);
    }

    public static void leaveFromGame() {
        disconnectGuestTunnel();
    }

    public static void startHostTunnelFromGame(String roomName, int port, boolean isPriv, String code6) {
        Context ctx = VcpeApp.get();
        if (ctx == null) return;
        startHostTunnel(ctx, roomName, port, isPriv, code6);
    }

    public static void stopHostTunnelFromGame() {
        stopHostTunnel();
    }

    public static void scanPublicTunnelsFromGame() {
        VcpeTunnelDirectory.scanPublicTunnels(VcpeApp.get());
    }

    private static String detectDnsCsv(Context ctx) {
        StringBuilder sb = new StringBuilder();
        try {
            ConnectivityManager cm = (ConnectivityManager) ctx.getSystemService(Context.CONNECTIVITY_SERVICE);
            if (cm != null) {
                Network net = cm.getActiveNetwork();
                if (net != null) {
                    LinkProperties lp = cm.getLinkProperties(net);
                    if (lp != null) {
                        List<InetAddress> servers = lp.getDnsServers();
                        for (InetAddress a : servers) {
                            String ip = a.getHostAddress();
                            if (ip != null && !ip.isEmpty() && !ip.startsWith("127.")) {
                                if (sb.length() > 0) sb.append(',');
                                sb.append(ip);
                            }
                        }
                    }
                }
            }
        } catch (Throwable ignored) {
        }
        if (sb.length() > 0) sb.append(',');
        sb.append("1.1.1.1,8.8.8.8");
        return sb.toString();
    }

    public static void startHostTunnel(Context ctx, String roomName, int udpPort, boolean isPriv, String code6) {
        stopHostTunnel();
        if (isPriv && !isValidCode6(code6)) {
            hostStatus = "ERROR: Code must be 6 digits.";
            return;
        }
        File cfBin = new File(ctx.getApplicationInfo().nativeLibraryDir, "libcloudflared.so");
        if (!cfBin.isFile()) {
            hostStatus = "ERROR: Tunnel binary missing in APK.";
            return;
        }
        hostStarting = true;
        hostLive = false;
        hostUserStopped = false;
        hostPrivate = isPriv;
        hostCode = isPriv ? code6 : "";
        hostUrl = "";
        hostStatus = "STARTING TUNNEL (BETA)...";
        pushNativeState();

        new Thread(() -> {
            String lastErrLine = null;
            boolean threwErr = false;
            try {
                VcpeBridge.ensureNativeInitialized(ctx);
                int wsPort = VcpeBridge.nativeStartTunnelBridge(roomName, udpPort, isPriv, hostCode);
                if (wsPort <= 0) {
                    throw new IllegalStateException("Could not start local tunnel bridge.");
                }
                String dnsCsv = detectDnsCsv(ctx);
                Log.i(TAG, "Starting host tunnel: wsPort=" + wsPort + " priv=" + isPriv + " dns=" + dnsCsv);
                ProcessBuilder pb = new ProcessBuilder(
                        cfBin.getAbsolutePath(),
                        "tunnel",
                        "--url", "http://127.0.0.1:" + wsPort,
                        "--no-autoupdate",
                        "--protocol", "http2",
                        "--edge-ip-version", "4"
                );
                pb.redirectErrorStream(true);
                pb.environment().put("VCPE_DNS", dnsCsv);
                Process p = pb.start();
                synchronized (LOCK) {
                    if (!hostStarting || hostUserStopped) {
                        p.destroy();
                        return;
                    }
                    hostProc = p;
                }
                String foundUrl = null;
                boolean registered = false;
                try (BufferedReader br = new BufferedReader(
                        new InputStreamReader(p.getInputStream(), StandardCharsets.UTF_8))) {
                    String line;
                    while ((line = br.readLine()) != null) {
                        Log.i(TAG, line);
                        if (line.contains(" ERR ") || line.contains("FTL") ||
                                line.contains("failed") || line.contains("Could not lookup")) {
                            String trimmed = line.trim();
                            if (trimmed.length() > 140) trimmed = trimmed.substring(trimmed.length() - 140);
                            lastErrLine = trimmed;
                        }
                        if (foundUrl == null) {
                            Matcher m = TRY_CF_PATTERN.matcher(line);
                            if (m.find()) {
                                foundUrl = m.group(0);
                                hostUrl = foundUrl;
                                hostStatus = "REGISTERING " + slugFromUrl(foundUrl) + "...";
                            }
                        }
                        if (!registered && line.contains("Registered tunnel connection")) {
                            registered = true;
                            if (foundUrl != null) {
                                hostStarting = false;
                                hostLive = true;
                                hostStatus = "LIVE (BETA)  •  " + slugFromUrl(foundUrl);
                                pushNativeState();
                                try {
                                    VcpeBridge.nativeOnHostTunnelReady(udpPort);
                                } catch (Throwable ignored) {
                                }
                                if (!isPriv) {
                                    VcpeTunnelDirectory.startAdvertising(roomName, slugFromUrl(foundUrl));
                                }
                            }
                        }
                    }
                }
            } catch (Throwable t) {
                threwErr = true;
                Log.e(TAG, "Host tunnel failed", t);
                hostStatus = "ERROR: " + (t.getMessage() != null ? t.getMessage() : "failed");
            } finally {
                VcpeTunnelDirectory.stopAdvertising();
                synchronized (LOCK) {
                    boolean stoppedByUser = hostUserStopped;
                    hostStarting = false;
                    hostLive = false;
                    hostProc = null;
                    if (!stoppedByUser && !threwErr) {
                        hostStatus = "ERROR: " + (lastErrLine != null ? lastErrLine : "Tunnel exited");
                        Log.w(TAG, "Host tunnel exited unexpectedly: " + hostStatus);
                    }
                }
                try { VcpeBridge.nativeStopTunnelBridge(); } catch (Throwable ignored) {}
                pushNativeState();
            }
        }, "vcpe-cf-host").start();
    }

    public static void stopHostTunnel() {
        VcpeTunnelDirectory.stopAdvertising();
        Process p;
        synchronized (LOCK) {
            hostUserStopped = true;
            hostStarting = false;
            hostLive = false;
            hostUrl = "";
            hostStatus = "OFFLINE";
            p = hostProc;
            hostProc = null;
        }
        if (p != null) {
            try { p.destroy(); } catch (Throwable ignored) {}
        }
        try { VcpeBridge.nativeStopTunnelBridge(); } catch (Throwable ignored) {}
        pushNativeState();
    }

    // Resolve hostname via system DNS first, falling back to Cloudflare DoH (1.1.1.1)
    private static InetAddress resolveWithDohFallback(String host) throws Exception {
        try {
            return InetAddress.getByName(host);
        } catch (Throwable ignored) {
        }
        URL url = new URL("https://1.1.1.1/dns-query?name=" + host + "&type=A");
        HttpsURLConnection conn = (HttpsURLConnection) url.openConnection();
        conn.setConnectTimeout(5000);
        conn.setReadTimeout(5000);
        conn.setRequestProperty("Accept", "application/dns-json");
        conn.setRequestProperty("User-Agent", "VCPE/1.0");
        try (InputStream in = conn.getInputStream()) {
            String body = readAllUtf8(in);
            JSONObject obj = new JSONObject(body);
            JSONArray ans = obj.optJSONArray("Answer");
            if (ans != null) {
                for (int i = 0; i < ans.length(); i++) {
                    JSONObject rec = ans.getJSONObject(i);
                    if (rec.optInt("type") == 1) {
                        String ip = rec.optString("data");
                        if (!ip.isEmpty()) return InetAddress.getByName(ip);
                    }
                }
            }
        } finally {
            conn.disconnect();
        }
        throw new Exception("DNS pending for " + host);
    }

    private static SSLSocket openVerifiedTls(String host, int timeoutMs) throws Exception {
        InetAddress addr = resolveWithDohFallback(host);
        SSLSocketFactory sf = (SSLSocketFactory) SSLSocketFactory.getDefault();
        SSLSocket ssl = (SSLSocket) sf.createSocket();
        ssl.connect(new InetSocketAddress(addr, 443), timeoutMs);
        ssl.setTcpNoDelay(true);
        ssl.setKeepAlive(true);
        SSLParameters params = ssl.getSSLParameters();
        params.setServerNames(Collections.singletonList(new SNIHostName(host)));
        ssl.setSSLParameters(params);
        ssl.startHandshake();
        HostnameVerifier hv = HttpsURLConnection.getDefaultHostnameVerifier();
        SSLSession sess = ssl.getSession();
        if (!hv.verify(host, sess)) {
            ssl.close();
            throw new SecurityException("TLS hostname verification failed for " + host);
        }
        return ssl;
    }

    public static RoomProbe probeRoom(String host) throws Exception {
        String norm = normalizeHost(host);
        if (norm.isEmpty()) throw new IllegalArgumentException("Empty tunnel address");
        try (SSLSocket ssl = openVerifiedTls(norm, 7000)) {
            ssl.setSoTimeout(7000);
            String req = "GET /room HTTP/1.1\r\nHost: " + norm +
                    "\r\nUser-Agent: VCPE/1.0\r\nConnection: close\r\n\r\n";
            OutputStream out = ssl.getOutputStream();
            out.write(req.getBytes(StandardCharsets.US_ASCII));
            out.flush();
            String resp = readAllUtf8(ssl.getInputStream());
            int split = resp.indexOf("\r\n\r\n");
            if (split < 0) throw new Exception("Invalid tunnel response");
            String body = resp.substring(split + 4).trim();
            int brace = body.indexOf('{');
            int endBrace = body.lastIndexOf('}');
            if (brace < 0 || endBrace < brace) throw new Exception("Invalid room metadata");
            JSONObject obj = new JSONObject(body.substring(brace, endBrace + 1));
            return new RoomProbe(
                    obj.optString("name", "Tunnel Room"),
                    "private".equalsIgnoreCase(obj.optString("mode", "public")),
                    obj.optInt("players", 0),
                    obj.optInt("max", 6));
        }
    }

    public interface GuestCallback {
        void onStateChanged(boolean ok, boolean live, String message);
    }

    public static void connectGuestTunnel(Context ctx, String rawInput, String code6, GuestCallback cb) {
        disconnectGuestTunnel();
        String host = normalizeHost(rawInput);
        if (host.isEmpty()) {
            if (cb != null) cb.onStateChanged(false, false, "Enter a tunnel address or slug.");
            return;
        }
        final String cleanCode = code6 != null ? code6.trim() : "";
        guestConnecting = true;
        guestLive = false;
        guestStopFlag = false;
        guestHost = host;
        guestStatus = "CONNECTING TO " + slugFromUrl(host) + "...";
        pushNativeState();

        new Thread(() -> {
            SSLSocket ssl = null;
            DatagramSocket udp = null;
            try {
                VcpeBridge.ensureNativeInitialized(ctx);
                RoomProbe probe;
                try {
                    probe = probeRoom(host);
                } catch (Throwable firstErr) {
                    Thread.sleep(500L);
                    probe = probeRoom(host);
                }
                if (probe.isPrivate && !isValidCode6(cleanCode)) {
                    throw new IllegalArgumentException("Private room: enter 6-digit code.");
                }
                String path = probe.isPrivate ? ("/ws?code=" + cleanCode) : "/ws";
                ssl = openVerifiedTls(host, 8000);
                ssl.setSoTimeout(45000);

                byte[] keyBytes = new byte[16];
                RNG.nextBytes(keyBytes);
                String wsKey = Base64.getEncoder().encodeToString(keyBytes);
                String handshake =
                        "GET " + path + " HTTP/1.1\r\n" +
                        "Host: " + host + "\r\n" +
                        "User-Agent: VCPE/1.0\r\n" +
                        "Upgrade: websocket\r\n" +
                        "Connection: Upgrade\r\n" +
                        "Sec-WebSocket-Key: " + wsKey + "\r\n" +
                        "Sec-WebSocket-Version: 13\r\n\r\n";
                OutputStream out = ssl.getOutputStream();
                out.write(handshake.getBytes(StandardCharsets.US_ASCII));
                out.flush();

                InputStream in = ssl.getInputStream();
                String hdr = readHttpHeaders(in);
                String firstLine = hdr.contains("\r\n") ? hdr.substring(0, hdr.indexOf("\r\n")) : hdr;
                if (firstLine.contains(" 403 ")) {
                    throw new SecurityException("Wrong 6-digit room code.");
                }
                if (firstLine.contains(" 429 ")) {
                    throw new SecurityException("Too many wrong attempts. Wait 30s.");
                }
                if (!firstLine.contains(" 101 ")) {
                    throw new Exception("Tunnel rejected: " + firstLine);
                }
                String accept = computeWsAccept(wsKey);
                if (!hdr.contains(accept)) {
                    throw new Exception("Invalid WebSocket handshake.");
                }

                udp = new DatagramSocket(0, InetAddress.getByName("127.0.0.1"));
                int localPort = udp.getLocalPort();

                synchronized (LOCK) {
                    if (guestStopFlag) {
                        udp.close();
                        ssl.close();
                        return;
                    }
                    guestSslSocket = ssl;
                    guestUdpSocket = udp;
                    guestLocalPort = localPort;
                    guestLabel = probe.name;
                    guestConnecting = false;
                    guestLive = true;
                    guestStatus = "CONNECTED (BETA)  •  " + probe.name + "  (" + localPort + ")";
                }
                pushNativeState();
                if (cb != null) cb.onStateChanged(true, true, guestStatus);

                final SSLSocket fSsl = ssl;
                final DatagramSocket fUdp = udp;
                final OutputStream fOut = out;
                final Object writeLock = new Object();
                final byte[] frameScratch = new byte[2048 + 16];
                final byte[] maskScratch = new byte[4];
                final CountDownLatch txReady = new CountDownLatch(1);

                // Thread 1: local UDP -> masked WSS binary frame (MUST start BEFORE nativeConnectViaTunnel!)
                guestTxThread = new Thread(() -> {
                    byte[] buf = new byte[2048];
                    byte[] empty = new byte[0];
                    long lastPing = System.currentTimeMillis();
                    try {
                        fUdp.setSoTimeout(500);
                        txReady.countDown();
                        while (!guestStopFlag) {
                            try {
                                DatagramPacket pkt = new DatagramPacket(buf, buf.length);
                                fUdp.receive(pkt);
                                guestLastPeer = pkt.getSocketAddress();
                                synchronized (writeLock) {
                                    sendMaskedWsFrame(fOut, 0x02, buf, pkt.getLength(), frameScratch, maskScratch);
                                }
                            } catch (java.net.SocketTimeoutException ignored) {
                            }
                            long now = System.currentTimeMillis();
                            if (now - lastPing >= 10000) {
                                synchronized (writeLock) {
                                    sendMaskedWsFrame(fOut, 0x09, empty, 0, frameScratch, maskScratch);
                                }
                                lastPing = now;
                            }
                        }
                    } catch (Throwable ignored) {
                        txReady.countDown();
                    } finally {
                        disconnectGuestTunnel();
                    }
                }, "vcpe-ws-tx");
                guestTxThread.start();
                try { txReady.await(500, TimeUnit.MILLISECONDS); } catch (InterruptedException ignored) {}
                try {
                    VcpeBridge.nativeConnectViaTunnel(localPort);
                } catch (Throwable ignored) {
                }

                // Thread 2 (current): WSS frame -> local UDP datagram
                byte[] frameBuf = new byte[8192];
                while (!guestStopFlag) {
                    int b0 = in.read();
                    int b1 = in.read();
                    if (b0 < 0 || b1 < 0) break;
                    int op = b0 & 0x0F;
                    boolean masked = (b1 & 0x80) != 0;
                    int plen = b1 & 0x7F;
                    if (plen == 126) {
                        int hi = in.read(), lo = in.read();
                        if (hi < 0 || lo < 0) break;
                        plen = ((hi & 0xFF) << 8) | (lo & 0xFF);
                    } else if (plen == 127) {
                        break;
                    }
                    if (plen > frameBuf.length) break;
                    byte[] mask = null;
                    if (masked) {
                        mask = new byte[4];
                        if (!readExact(in, mask, 4)) break;
                    }
                    if (!readExact(in, frameBuf, plen)) break;
                    if (masked) {
                        for (int i = 0; i < plen; i++) frameBuf[i] ^= mask[i & 3];
                    }
                    if (op == 0x01 || op == 0x02) {
                        SocketAddress peer = guestLastPeer;
                        if (peer != null && plen > 0) {
                            fUdp.send(new DatagramPacket(frameBuf, plen, peer));
                        }
                    } else if (op == 0x09) {
                        synchronized (writeLock) {
                            sendMaskedWsFrame(fOut, 0x0A, frameBuf, plen, frameScratch, maskScratch);
                        }
                    } else if (op == 0x08) {
                        break;
                    }
                }
            } catch (Throwable t) {
                String msg = t.getMessage() != null ? t.getMessage() : "Connection failed";
                guestStatus = "ERROR: " + msg;
                pushNativeState();
                if (cb != null && !guestStopFlag) cb.onStateChanged(false, false, msg);
            } finally {
                try { if (udp != null) udp.close(); } catch (Throwable ignored) {}
                try { if (ssl != null) ssl.close(); } catch (Throwable ignored) {}
                synchronized (LOCK) {
                    if (guestSslSocket == ssl) guestSslSocket = null;
                    if (guestUdpSocket == udp) guestUdpSocket = null;
                    guestConnecting = false;
                    guestLive = false;
                    guestLocalPort = 0;
                    guestLabel = "";
                    guestLastPeer = null;
                }
                pushNativeState();
            }
        }, "vcpe-ws-rx").start();
    }

    public static void disconnectGuestTunnel() {
        SSLSocket ssl;
        DatagramSocket udp;
        synchronized (LOCK) {
            guestStopFlag = true;
            guestConnecting = false;
            guestLive = false;
            guestLocalPort = 0;
            guestLabel = "";
            guestLastPeer = null;
            guestStatus = "OFFLINE";
            ssl = guestSslSocket;
            udp = guestUdpSocket;
            guestSslSocket = null;
            guestUdpSocket = null;
        }
        try { if (udp != null) udp.close(); } catch (Throwable ignored) {}
        try { if (ssl != null) ssl.close(); } catch (Throwable ignored) {}
        pushNativeState();
    }

    private static void sendMaskedWsFrame(
            OutputStream out, int opcode, byte[] data, int len, byte[] scratch, byte[] mask) throws Exception {
        RNG.nextBytes(mask);
        int hdrLen;
        if (len <= 125) {
            hdrLen = 2;
        } else {
            hdrLen = 4;
        }
        int total = hdrLen + 4 + len;
        byte[] dst = total <= scratch.length ? scratch : new byte[total];
        dst[0] = (byte) (0x80 | (opcode & 0x0F));
        if (len <= 125) {
            dst[1] = (byte) (0x80 | len);
        } else {
            dst[1] = (byte) (0x80 | 126);
            dst[2] = (byte) ((len >> 8) & 0xFF);
            dst[3] = (byte) (len & 0xFF);
        }
        dst[hdrLen] = mask[0];
        dst[hdrLen + 1] = mask[1];
        dst[hdrLen + 2] = mask[2];
        dst[hdrLen + 3] = mask[3];
        int payOff = hdrLen + 4;
        for (int i = 0; i < len; i++) {
            dst[payOff + i] = (byte) (data[i] ^ mask[i & 3]);
        }
        out.write(dst, 0, total);
        out.flush();
    }

    private static String computeWsAccept(String key) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-1");
        byte[] digest = md.digest((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").getBytes(StandardCharsets.US_ASCII));
        return Base64.getEncoder().encodeToString(digest);
    }

    private static boolean readExact(InputStream in, byte[] dst, int len) throws Exception {
        int off = 0;
        while (off < len) {
            int n = in.read(dst, off, len - off);
            if (n < 0) return false;
            off += n;
        }
        return true;
    }

    private static String readHttpHeaders(InputStream in) throws Exception {
        ByteArrayOutputStream bos = new ByteArrayOutputStream(512);
        int state = 0;
        while (bos.size() < 8192) {
            int b = in.read();
            if (b < 0) break;
            bos.write(b);
            if ((state == 0 || state == 2) && b == '\r') state++;
            else if ((state == 1 || state == 3) && b == '\n') {
                state++;
                if (state == 4) break;
            } else {
                state = (b == '\r') ? 1 : 0;
            }
        }
        return bos.toString("ISO-8859-1");
    }

    private static String readAllUtf8(InputStream in) throws Exception {
        ByteArrayOutputStream bos = new ByteArrayOutputStream(512);
        byte[] buf = new byte[1024];
        int n;
        while ((n = in.read(buf)) > 0) {
            bos.write(buf, 0, n);
            if (bos.size() > 65536) break;
        }
        return bos.toString("UTF-8");
    }
}

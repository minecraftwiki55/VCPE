package com.vcpe.app;

import android.content.Context;
import android.util.Log;
import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.SocketTimeoutException;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.SecureRandom;
import java.util.ArrayList;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import javax.net.ssl.HostnameVerifier;
import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.SNIHostName;
import javax.net.ssl.SSLParameters;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;
import org.json.JSONObject;

/**
 * Zero-dependency HTTPS directory (ntfy.sh port 443) for automatic PUBLIC tunnel
 * discovery (Beta), with MQTT-8883 secondary fallback.
 * PRIVATE tunnels NEVER publish to this directory.
 */
public final class VcpeTunnelDirectory {
    private static final String TAG = "VCPE-Directory";
    private static final String NTFY_TOPIC_URL = "https://ntfy.sh/vcpe_bedrock_pub_rooms_v1";
    private static final String NTFY_POLL_URL = NTFY_TOPIC_URL + "/json?poll=1&since=2m";
    private static final long AUTO_SCAN_MIN_INTERVAL_MS = 8_000L;
    private static final String[] BROKERS = {"broker.hivemq.com"};
    private static final int BROKER_PORT = 8883;
    private static final String TOPIC_PREFIX = "vcpe/v1/public/";
    private static final long STALE_MS = 120_000L;
    private static final SecureRandom RNG = new SecureRandom();

    private static final Object LOCK = new Object();
    private static volatile boolean advertising = false;
    private static volatile String advSlug = "";
    private static volatile String advName = "";
    private static volatile Thread advThread = null;
    private static volatile boolean scanning = false;
    private static volatile long lastScanMs = 0L;

    private VcpeTunnelDirectory() {}

    public static void startAdvertising(String roomName, String slug) {
        stopAdvertising();
        final String cleanSlug = slug == null ? "" : slug.trim().toLowerCase();
        if (cleanSlug.isEmpty()) return;
        final String cleanName = (roomName == null || roomName.trim().isEmpty())
                ? "VCPE Public Room" : roomName.trim();
        synchronized (LOCK) {
            advertising = true;
            advSlug = cleanSlug;
            advName = cleanName;
            advThread = new Thread(() -> runAdvertiseLoop(cleanName, cleanSlug), "vcpe-dir-adv");
            advThread.start();
        }
    }

    public static void stopAdvertising() {
        String slugToClear;
        synchronized (LOCK) {
            advertising = false;
            slugToClear = advSlug;
            advSlug = "";
            advName = "";
        }
        if (slugToClear != null && !slugToClear.isEmpty()) {
            new Thread(() -> {
                try {
                    JSONObject off = new JSONObject();
                    off.put("slug", slugToClear);
                    off.put("offline", true);
                    if (!postNtfyJson(off.toString())) {
                        publishSingle(TOPIC_PREFIX + slugToClear, "", true);
                    }
                } catch (Throwable t) {
                    Log.w(TAG, "Stop advertise failed: " + t.getMessage());
                }
            }, "vcpe-dir-clr").start();
        }
    }

    private static boolean postNtfyJson(String jsonBody) {
        HttpsURLConnection conn = null;
        try {
            URL url = new URL(NTFY_TOPIC_URL);
            conn = (HttpsURLConnection) url.openConnection();
            conn.setRequestMethod("POST");
            conn.setConnectTimeout(5000);
            conn.setReadTimeout(5000);
            conn.setDoOutput(true);
            conn.setRequestProperty("Content-Type", "text/plain; charset=utf-8");
            conn.setRequestProperty("Title", "vcpe");
            conn.setRequestProperty("Cache", "yes");
            conn.setRequestProperty("User-Agent", "VCPE/1.0");
            byte[] data = jsonBody.getBytes(StandardCharsets.UTF_8);
            conn.setFixedLengthStreamingMode(data.length);
            try (OutputStream out = conn.getOutputStream()) {
                out.write(data);
                out.flush();
            }
            int rc = conn.getResponseCode();
            return rc >= 200 && rc < 300;
        } catch (Throwable t) {
            Log.w(TAG, "ntfy POST failed: " + t.getMessage());
            return false;
        } finally {
            if (conn != null) conn.disconnect();
        }
    }

    private static boolean pollNtfyRooms(Map<String, JSONObject> found) {
        HttpsURLConnection conn = null;
        try {
            URL url = new URL(NTFY_POLL_URL);
            conn = (HttpsURLConnection) url.openConnection();
            conn.setRequestMethod("GET");
            conn.setConnectTimeout(5000);
            conn.setReadTimeout(5000);
            conn.setRequestProperty("User-Agent", "VCPE/1.0");
            int rc = conn.getResponseCode();
            if (rc < 200 || rc >= 300) {
                Log.w(TAG, "ntfy GET HTTP " + rc);
                return false;
            }
            long maxServerTime = 0L;
            try (BufferedReader br = new BufferedReader(
                    new InputStreamReader(conn.getInputStream(), StandardCharsets.UTF_8))) {
                String line;
                while ((line = br.readLine()) != null) {
                    line = line.trim();
                    if (line.isEmpty()) continue;
                    try {
                        JSONObject outer = new JSONObject(line);
                        if (!"message".equals(outer.optString("event"))) continue;
                        long msgTime = outer.optLong("time", 0L);
                        if (msgTime > maxServerTime) maxServerTime = msgTime;
                        String msg = outer.optString("message", "").trim();
                        if (msg.isEmpty() || !msg.startsWith("{")) continue;
                        JSONObject obj = new JSONObject(msg);
                        String slug = obj.optString("slug", "").trim().toLowerCase(Locale.US);
                        if (slug.isEmpty()) continue;
                        if (obj.optBoolean("offline", false)) {
                            found.remove(slug);
                        } else {
                            obj.put("_ntfyTime", msgTime);
                            // Re-insert so LinkedHashMap order reflects MOST RECENT heartbeat last
                            found.remove(slug);
                            found.put(slug, obj);
                        }
                    } catch (Throwable ignored) {
                    }
                }
            }
            // Drop stale rooms older than 65s relative to ntfy.sh server clock (host heartbeats every 25s)
            if (maxServerTime > 0L) {
                List<String> stale = new ArrayList<>();
                for (Map.Entry<String, JSONObject> e : found.entrySet()) {
                    long t = e.getValue().optLong("_ntfyTime", 0L);
                    if (t > 0L && (maxServerTime - t) > 65L) {
                        stale.add(e.getKey());
                    }
                }
                for (String s : stale) found.remove(s);
            }
            return true;
        } catch (Throwable t) {
            Log.w(TAG, "ntfy GET failed: " + t.getMessage());
            return false;
        } finally {
            if (conn != null) conn.disconnect();
        }
    }

    private static void runAdvertiseLoop(String roomName, String slug) {
        final String topic = TOPIC_PREFIX + slug;
        while (advertising && slug.equals(advSlug)) {
            int players = 0;
            try {
                players = VcpeBridge.nativeGetLanPlayerCount();
            } catch (Throwable ignored) {
            }
            try {
                JSONObject obj = new JSONObject();
                obj.put("name", roomName);
                obj.put("slug", slug);
                obj.put("players", players);
                obj.put("max", 6);
                obj.put("ts", System.currentTimeMillis());
                String payload = obj.toString();
                if (!postNtfyJson(payload)) {
                    publishSingle(topic, payload, true);
                }
            } catch (Throwable t) {
                Log.w(TAG, "Advertise failed: " + t.getMessage());
            }
            for (int i = 0; i < 250 && advertising && slug.equals(advSlug); i++) {
                try {
                    Thread.sleep(100);
                } catch (InterruptedException ignored) {
                    return;
                }
            }
        }
    }

    private static SSLSocket connectBroker(String host, int timeoutMs) throws Exception {
        SSLSocketFactory sf = (SSLSocketFactory) SSLSocketFactory.getDefault();
        SSLSocket ssl = (SSLSocket) sf.createSocket();
        ssl.connect(new InetSocketAddress(host, BROKER_PORT), timeoutMs);
        SSLParameters params = ssl.getSSLParameters();
        params.setServerNames(Collections.singletonList(new SNIHostName(host)));
        ssl.setSSLParameters(params);
        ssl.startHandshake();
        HostnameVerifier hv = HttpsURLConnection.getDefaultHostnameVerifier();
        if (!hv.verify(host, ssl.getSession())) {
            ssl.close();
            throw new SecurityException("TLS verify failed for " + host);
        }
        ssl.setSoTimeout(timeoutMs);
        return ssl;
    }

    private static void publishSingle(String topic, String payload, boolean retain) {
        String cid = "vcpe_p_" + Integer.toHexString(RNG.nextInt(0xFFFFFF));
        byte[] topicBytes = topic.getBytes(StandardCharsets.UTF_8);
        byte[] payBytes = payload.getBytes(StandardCharsets.UTF_8);
        for (String host : BROKERS) {
            try (SSLSocket ssl = connectBroker(host, 5000)) {
                OutputStream out = ssl.getOutputStream();
                InputStream in = ssl.getInputStream();
                sendConnect(out, cid);
                if (!readConnack(in)) continue;
                sendPublish(out, topicBytes, payBytes, retain);
                sendDisconnect(out);
                return;
            } catch (Throwable t) {
                Log.w(TAG, "Broker " + host + " publish error: " + t.getMessage());
            }
        }
    }

    public static void scanPublicTunnelsAuto(Context ctx) {
        if (System.currentTimeMillis() - lastScanMs < AUTO_SCAN_MIN_INTERVAL_MS) return;
        scanPublicTunnels(ctx);
    }

    public static void scanPublicTunnels(Context ctx) {
        if (scanning) return;
        scanning = true;
        lastScanMs = System.currentTimeMillis();
        new Thread(() -> {
            Map<String, JSONObject> found = new LinkedHashMap<>();
            long now = System.currentTimeMillis();
            try {
                if (ctx != null) {
                    try { VcpeBridge.ensureNativeInitialized(ctx); } catch (Throwable ignored) {}
                }
                boolean ntfyOk = pollNtfyRooms(found);
                if (!ntfyOk) {
                    String cid = "vcpe_s_" + Integer.toHexString(RNG.nextInt(0xFFFFFF));
                    for (String host : BROKERS) {
                        try (SSLSocket ssl = connectBroker(host, 10000)) {
                            OutputStream out = ssl.getOutputStream();
                            InputStream in = ssl.getInputStream();
                            sendConnect(out, cid);
                            if (!readConnack(in)) continue;
                            sendSubscribe(out, 1, TOPIC_PREFIX + "+");
                            long deadline = System.currentTimeMillis() + 3000L;
                            while (System.currentTimeMillis() < deadline) {
                                long rem = deadline - System.currentTimeMillis();
                                if (rem <= 0) break;
                                ssl.setSoTimeout((int) Math.min(rem, 400L));
                                int hdr;
                                try {
                                    hdr = in.read();
                                } catch (SocketTimeoutException ste) {
                                    continue;
                                }
                                if (hdr < 0) break;
                                int remLen = readVarInt(in);
                                if (remLen < 0 || remLen > 8192) break;
                                byte[] body = new byte[remLen];
                                if (!readExact(in, body, remLen)) break;
                                int ptype = (hdr >> 4) & 0x0F;
                                if (ptype == 3 && remLen >= 2) {
                                    int tlen = ((body[0] & 0xFF) << 8) | (body[1] & 0xFF);
                                    int off = 2 + tlen;
                                    int qos = (hdr >> 1) & 0x03;
                                    if (qos > 0) off += 2;
                                    if (off <= remLen) {
                                        String json = new String(body, off, remLen - off, StandardCharsets.UTF_8).trim();
                                        if (json.isEmpty()) continue;
                                        try {
                                            JSONObject obj = new JSONObject(json);
                                            String slug = obj.optString("slug", "").trim().toLowerCase(Locale.US);
                                            long ts = obj.optLong("ts", 0);
                                            if (!slug.isEmpty() && (ts == 0 || (now - ts) <= STALE_MS)) {
                                                found.put(slug, obj);
                                            }
                                        } catch (Throwable ignored) {
                                        }
                                    }
                                }
                            }
                            try { sendDisconnect(out); } catch (Throwable ignored) {}
                            if (!found.isEmpty()) break;
                        } catch (Throwable t) {
                            Log.w(TAG, "Scan broker " + host + " error: " + t.getMessage());
                        }
                    }
                }
                List<JSONObject> list = new ArrayList<>(found.values());
                // Newest active heartbeat FIRST so index 0 is always the live room!
                Collections.reverse(list);
                String[] names = new String[list.size()];
                String[] slugs = new String[list.size()];
                int[] players = new int[list.size()];
                int[] maxes = new int[list.size()];
                for (int i = 0; i < list.size(); i++) {
                    JSONObject o = list.get(i);
                    names[i] = o.optString("name", "Public Room");
                    slugs[i] = o.optString("slug", "");
                    players[i] = o.optInt("players", 0);
                    maxes[i] = o.optInt("max", 6);
                }
                VcpeBridge.nativeSetPublicTunnels(names, slugs, players, maxes);
                Log.i(TAG, "Public tunnel scan (" + (ntfyOk ? "ntfy" : "mqtt-fallback") + ") found " + list.size() + " rooms.");
            } catch (Throwable t) {
                Log.w(TAG, "Scan failed: " + t.getMessage());
            } finally {
                scanning = false;
            }
        }, "vcpe-dir-scan").start();
    }

    private static void sendConnect(OutputStream out, String clientId) throws Exception {
        byte[] cid = clientId.getBytes(StandardCharsets.UTF_8);
        ByteArrayOutputStream vh = new ByteArrayOutputStream();
        vh.write(new byte[] {0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04, 0x02, 0x00, 0x1E});
        vh.write((cid.length >> 8) & 0xFF);
        vh.write(cid.length & 0xFF);
        vh.write(cid);
        byte[] pay = vh.toByteArray();
        out.write(0x10);
        writeVarInt(out, pay.length);
        out.write(pay);
        out.flush();
    }

    private static boolean readConnack(InputStream in) throws Exception {
        int b0 = in.read();
        if (b0 != 0x20) return false;
        int len = readVarInt(in);
        if (len < 2) return false;
        byte[] body = new byte[len];
        if (!readExact(in, body, len)) return false;
        return body[1] == 0;
    }

    private static void sendPublish(OutputStream out, byte[] topic, byte[] payload, boolean retain) throws Exception {
        ByteArrayOutputStream body = new ByteArrayOutputStream(2 + topic.length + payload.length);
        body.write((topic.length >> 8) & 0xFF);
        body.write(topic.length & 0xFF);
        body.write(topic);
        body.write(payload);
        byte[] b = body.toByteArray();
        out.write(retain ? 0x31 : 0x30);
        writeVarInt(out, b.length);
        out.write(b);
        out.flush();
    }

    private static void sendSubscribe(OutputStream out, int pktId, String filter) throws Exception {
        byte[] fb = filter.getBytes(StandardCharsets.UTF_8);
        ByteArrayOutputStream body = new ByteArrayOutputStream(5 + fb.length);
        body.write((pktId >> 8) & 0xFF);
        body.write(pktId & 0xFF);
        body.write((fb.length >> 8) & 0xFF);
        body.write(fb.length & 0xFF);
        body.write(fb);
        body.write(0x00); // QoS 0
        byte[] b = body.toByteArray();
        out.write(0x82);
        writeVarInt(out, b.length);
        out.write(b);
        out.flush();
    }

    private static void sendDisconnect(OutputStream out) throws Exception {
        out.write(new byte[] {(byte) 0xE0, 0x00});
        out.flush();
    }

    private static void writeVarInt(OutputStream out, int v) throws Exception {
        do {
            int digit = v % 128;
            v /= 128;
            if (v > 0) digit |= 0x80;
            out.write(digit);
        } while (v > 0);
    }

    private static int readVarInt(InputStream in) throws Exception {
        int mult = 1, val = 0;
        for (int i = 0; i < 4; i++) {
            int b = in.read();
            if (b < 0) return -1;
            val += (b & 0x7F) * mult;
            if ((b & 0x80) == 0) return val;
            mult *= 128;
        }
        return -1;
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
}

package com.vcpe.app;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Build;
import android.util.AtomicFile;
import android.util.Base64;
import android.util.Log;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.math.BigInteger;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.security.KeyPair;
import java.security.KeyPairGenerator;
import java.security.Signature;
import java.security.interfaces.ECPublicKey;
import java.security.spec.ECGenParameterSpec;
import java.security.spec.ECPoint;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.TimeZone;
import java.util.UUID;
import javax.net.ssl.HttpsURLConnection;
import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Self-contained Microsoft/Xbox Live SISU + XSTS + XAL cache exporter.
 * Matches vanilla Minecraft 1.26.51 exactly:
 *   1. Uses POST https://sisu.xboxlive.com/authorize to obtain UserToken + TitleToken + AuthorizationToken.
 *   2. Passes DeviceToken + TitleToken + UserTokens to XSTS for XboxLive, PlayFab, and Realms.
 *   3. Exports Xal.*.json DIRECTLY into ctx.getApplicationContext().getFilesDir()
 *      (verified from classes3.dex Storage.getStoragePath() and libminecraftpe.so MakeStoragePath()).
 *   4. Persists refresh_token and auto-refreshes before launch.
 */
public final class VcpeXboxAuth {
    private static final String TAG = "VCPE-XboxAuth";
    public static final String CLIENT_ID = "0000000048183522";
    public static final String TITLE_ID = "1739947436";
    public static final String SCOPE = "service::user.auth.xboxlive.com::MBI_SSL";
    public static final String REDIRECT_URI = "https://login.live.com/oauth20_desktop.srf";
    public static final String AUTHORIZE_URL =
            "https://login.live.com/oauth20_authorize.srf"
                    + "?client_id=" + CLIENT_ID
                    + "&response_type=code"
                    + "&scope=service%3A%3Auser.auth.xboxlive.com%3A%3AMBI_SSL"
                    + "&redirect_uri=https%3A%2F%2Flogin.live.com%2Foauth20_desktop.srf"
                    + "&display=touch"
                    + "&prompt=select_account";

    private static final String PREFS_NAME = "vcpe_xbox_auth";
    private static final String XAL_CRYPTO_PREFS = "com.microsoft.xal.crypto";
    private static final long REFRESH_MARGIN_MS = 10L * 60L * 1000L;
    private static final int CACHE_SCHEMA_VERSION = 2;

    private VcpeXboxAuth() {}

    public static String getSignedInGamertag(Context ctx) {
        if (ctx == null) return "";
        try {
            SharedPreferences sp = ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
            return sp.getString("gamertag", "");
        } catch (Throwable ignored) {
            return "";
        }
    }

    public static void signOut(Context ctx) {
        if (ctx == null) return;
        try {
            ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).edit().clear().commit();
        } catch (Throwable ignored) {
        }
        clearXalFiles(ctx);
        VcpeApp.resetXboxLoginCache(ctx);
    }

    public static String completeSignInWithCode(Context ctx, String authCode) throws Exception {
        if (ctx == null) throw new IllegalArgumentException("Context is null");
        if (authCode == null || authCode.trim().isEmpty()) {
            throw new IllegalArgumentException("Empty Microsoft authorization code.");
        }

        String form = "grant_type=authorization_code"
                + "&client_id=" + enc(CLIENT_ID)
                + "&code=" + enc(authCode.trim())
                + "&redirect_uri=" + enc(REDIRECT_URI)
                + "&scope=" + enc(SCOPE);
        JSONObject msaResp = httpPost(
                "https://login.live.com/oauth20_token.srf",
                "application/x-www-form-urlencoded",
                form.getBytes(StandardCharsets.UTF_8),
                null,
                null);
        String accessToken = msaResp.optString("access_token", "");
        String refreshToken = msaResp.optString("refresh_token", "");
        String msaUserId = msaResp.optString("user_id", "");
        long expiresInSec = msaResp.optLong("expires_in", 86400L);
        return completeSignInWithTokens(ctx, accessToken, refreshToken, msaUserId, expiresInSec);
    }

    public static void refreshIfNeeded(Context ctx) {
        if (ctx == null) return;
        try {
            SharedPreferences sp = ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
            String refreshToken = sp.getString("refreshToken", "");
            String msaUserId = sp.getString("msaUserId", "");
            long msaExpireMs = sp.getLong("msaExpireMs", 0L);
            if (refreshToken == null || refreshToken.isEmpty() || msaUserId == null || msaUserId.isEmpty()) {
                return;
            }
            boolean filesMissing = areXalFilesMissing(ctx, msaUserId);
            boolean expiringSoon = (msaExpireMs - System.currentTimeMillis()) < REFRESH_MARGIN_MS;
            int schemaVer = sp.getInt("schemaVersion", 0);
            boolean schemaOld = schemaVer < CACHE_SCHEMA_VERSION;
            if (!filesMissing && !expiringSoon && !schemaOld) {
                return;
            }
            Log.i(TAG, "Refreshing Xbox tokens (missing=" + filesMissing
                    + " expiring=" + expiringSoon + " schemaOld=" + schemaOld + ")");
            String form = "grant_type=refresh_token"
                    + "&client_id=" + enc(CLIENT_ID)
                    + "&refresh_token=" + enc(refreshToken)
                    + "&redirect_uri=" + enc(REDIRECT_URI)
                    + "&scope=" + enc(SCOPE);
            JSONObject msaResp = httpPost(
                    "https://login.live.com/oauth20_token.srf",
                    "application/x-www-form-urlencoded",
                    form.getBytes(StandardCharsets.UTF_8),
                    null,
                    null);
            String newAccess = msaResp.optString("access_token", "");
            String newRefresh = msaResp.optString("refresh_token", refreshToken);
            String newUserId = msaResp.optString("user_id", msaUserId);
            long expiresInSec = msaResp.optLong("expires_in", 86400L);
            completeSignInWithTokens(ctx, newAccess, newRefresh, newUserId, expiresInSec);
        } catch (Throwable t) {
            Log.w(TAG, "refreshIfNeeded skipped/failed: " + t.getMessage());
        }
    }

    private static boolean areXalFilesMissing(Context ctx, String msaUserId) {
        File filesDir = ctx.getApplicationContext().getFilesDir();
        if (filesDir == null || !filesDir.isDirectory()) return true;
        String b64User = encodeUserId(msaUserId);
        String[] required = {
            "Xal.Production.RETAIL.DeviceIdentity.json",
            "Xal.Production.RETAIL.D.json",
            "Xal." + TITLE_ID + ".Production.RETAIL.T.json",
            "Xal." + TITLE_ID + ".Production.Default.json",
            "Xal." + TITLE_ID + ".Production.Msa." + b64User + ".json",
            "Xal." + TITLE_ID + ".Production.RETAIL.User." + b64User + ".json",
        };
        for (String name : required) {
            File f = new File(filesDir, name);
            if (!f.isFile() || f.length() < 8) return true;
        }
        return false;
    }

    private static String completeSignInWithTokens(Context ctx, String accessToken, String refreshToken,
                                                   String msaUserId, long expiresInSec) throws Exception {
        if (accessToken == null || accessToken.isEmpty() || msaUserId == null || msaUserId.isEmpty()) {
            throw new IllegalStateException("Microsoft token response missing access_token or user_id.");
        }
        long msaExpireMs = System.currentTimeMillis() + expiresInSec * 1000L;

        // 1. Generate EC P-256 device keypair + UUID
        KeyPairGenerator kpg = KeyPairGenerator.getInstance("EC");
        kpg.initialize(new ECGenParameterSpec("secp256r1"));
        KeyPair kp = kpg.generateKeyPair();
        ECPublicKey pubKey = (ECPublicKey) kp.getPublic();
        String deviceUuid = UUID.randomUUID().toString();
        JSONObject proofKey = buildJwkProofKey(pubKey);

        // 2. Authenticate device with Xbox Live
        String androidVer = (Build.VERSION.RELEASE != null && !Build.VERSION.RELEASE.isEmpty())
                ? Build.VERSION.RELEASE : "10";
        JSONObject devProps = new JSONObject();
        devProps.put("AuthMethod", "ProofOfPossession");
        devProps.put("Id", "{" + deviceUuid + "}");
        devProps.put("DeviceType", "Android");
        devProps.put("Version", androidVer);
        devProps.put("ProofKey", proofKey);

        JSONObject devReq = new JSONObject();
        devReq.put("Properties", devProps);
        devReq.put("RelyingParty", "http://auth.xboxlive.com");
        devReq.put("TokenType", "JWT");
        byte[] devBody = devReq.toString().getBytes(StandardCharsets.UTF_8);
        String devSig = signXboxRequest(kp, "POST", "/device/authenticate", "", devBody);
        JSONObject devResp = httpPost(
                "https://device.auth.xboxlive.com/device/authenticate",
                "application/json",
                devBody,
                "1",
                devSig);
        String deviceToken = devResp.optString("Token", "");
        if (deviceToken.isEmpty()) {
            throw new IllegalStateException("Xbox device authenticate failed (no token).");
        }

        // 3. Official SISU authorize -> returns UserToken + TitleToken + AuthorizationToken (Bedrock)
        JSONObject sisuReq = new JSONObject();
        sisuReq.put("Sandbox", "RETAIL");
        sisuReq.put("UseModernGamertag", true);
        sisuReq.put("AppId", CLIENT_ID);
        sisuReq.put("AccessToken", "t=" + accessToken);
        sisuReq.put("DeviceToken", deviceToken);
        sisuReq.put("ProofKey", proofKey);
        sisuReq.put("RelyingParty", "https://multiplayer.minecraft.net/");
        byte[] sisuBody = sisuReq.toString().getBytes(StandardCharsets.UTF_8);
        String sisuSig = signXboxRequest(kp, "POST", "/authorize", "", sisuBody);
        JSONObject sisuResp = httpPost(
                "https://sisu.xboxlive.com/authorize",
                "application/json",
                sisuBody,
                "1",
                sisuSig);

        JSONObject userResp = sisuResp.optJSONObject("UserToken");
        JSONObject titleResp = sisuResp.optJSONObject("TitleToken");
        JSONObject bedrockXsts = sisuResp.optJSONObject("AuthorizationToken");
        String userToken = userResp != null ? userResp.optString("Token", "") : "";
        String titleToken = titleResp != null ? titleResp.optString("Token", "") : "";
        if (userToken.isEmpty() || titleToken.isEmpty()) {
            throw new IllegalStateException("Xbox SISU authorize failed (missing UserToken or TitleToken).");
        }

        // 4. Request XSTS tokens WITH DeviceToken + TitleToken + UserTokens (signed with proof key)
        JSONObject xblXsts = requestXsts(kp, deviceToken, titleToken, userToken, "http://xboxlive.com");
        JSONObject playFabXsts = null;
        try {
            playFabXsts = requestXsts(kp, deviceToken, titleToken, userToken, "https://b980a380.minecraft.playfabapi.com/");
        } catch (Throwable t) {
            Log.e(TAG, "PlayFab XSTS authorize failed: " + t.getMessage());
        }
        JSONObject realmsXsts = null;
        try {
            realmsXsts = requestXsts(kp, deviceToken, titleToken, userToken, "https://pocket.realms.minecraft.net/");
        } catch (Throwable t) {
            Log.w(TAG, "Realms XSTS warning: " + t.getMessage());
        }

        String gamertag = firstNonEmpty(
                extractXuiField(xblXsts, "gtg"),
                extractXuiField(bedrockXsts, "gtg"),
                "Xbox Player");
        String xuid = firstNonEmpty(
                extractXuiField(xblXsts, "xid"),
                extractXuiField(bedrockXsts, "xid"),
                "");
        String uhs = firstNonEmpty(
                extractXuiField(xblXsts, "uhs"),
                extractXuiField(bedrockXsts, "uhs"),
                extractXuiField(userResp, "uhs"),
                "");

        // 5. Export exact XAL cache files DIRECTLY into ctx.getApplicationContext().getFilesDir()
        //    (vanilla com.microsoft.xal.androidjava.Storage.getStoragePath() returns getFilesDir().getPath()!)
        File filesDir = ctx.getApplicationContext().getFilesDir();
        if (filesDir == null) {
            throw new IllegalStateException("Application filesDir is null.");
        }
        if (!filesDir.exists() && !filesDir.mkdirs()) {
            throw new IllegalStateException("Could not create application filesDir.");
        }
        clearXalFiles(ctx);

        String b64User = encodeUserId(msaUserId);

        String deviceIdBraced = "{" + deviceUuid + "}";

        // 5a. DeviceIdentity
        JSONObject di = new JSONObject();
        di.put("Id", deviceIdBraced);
        di.put("Key", "Serialized to SharedPreferences");
        writeAtomicJson(new File(filesDir, "Xal.Production.RETAIL.DeviceIdentity.json"), di);

        // 5b. Device token (D.json) and Title token (T.json)
        JSONObject dRoot = new JSONObject();
        dRoot.put("deviceId", deviceIdBraced);
        dRoot.put("token", buildTokenEnvelope("Dtoken", "http://auth.xboxlive.com",
                null, false, devResp, null, null, null));
        writeAtomicJson(new File(filesDir, "Xal.Production.RETAIL.D.json"), dRoot);

        JSONObject tRoot = new JSONObject();
        tRoot.put("deviceId", deviceIdBraced);
        tRoot.put("token", buildTokenEnvelope("Ttoken", "http://auth.xboxlive.com",
                null, false, titleResp, null, null, null));
        writeAtomicJson(new File(filesDir, "Xal." + TITLE_ID + ".Production.RETAIL.T.json"), tRoot);

        // 5c. Default user mapping
        JSONObject def = new JSONObject();
        def.put("default", msaUserId);
        writeAtomicJson(new File(filesDir, "Xal." + TITLE_ID + ".Production.Default.json"), def);

        // 5d. MSA token cache (include both MBI_SSL uppercase used by libminecraftpe.so
        //     and mbi_ssl lowercase so case-sensitive MsaTicketSet lookup always hits)
        String msaExpiresIso = formatUtcIso(msaExpireMs);
        JSONObject atUpper = new JSONObject();
        atUpper.put("access_token", "t=" + accessToken);
        atUpper.put("xal_expires", msaExpiresIso);
        atUpper.put("scopes", "service::user.auth.xboxlive.com::MBI_SSL");
        JSONObject atLower = new JSONObject();
        atLower.put("access_token", "t=" + accessToken);
        atLower.put("xal_expires", msaExpiresIso);
        atLower.put("scopes", "service::user.auth.xboxlive.com::mbi_ssl");
        JSONArray ats = new JSONArray();
        ats.put(atUpper);
        ats.put(atLower);
        JSONObject rootMsa = new JSONObject();
        rootMsa.put("user_id", msaUserId);
        rootMsa.put("refresh_token", refreshToken != null ? refreshToken : "");
        rootMsa.put("foci", "");
        rootMsa.put("access_tokens", ats);
        writeAtomicJson(new File(filesDir, "Xal." + TITLE_ID + ".Production.Msa." + b64User + ".json"), rootMsa);

        // 5e. User XSTS tokens envelope (preserving real DisplayClaims from Xbox Live)
        JSONArray tokens = new JSONArray();
        tokens.put(buildTokenEnvelope("Xtoken", "http://xboxlive.com",
                msaUserId, hasDisplaySignInClaims(xblXsts), xblXsts, gamertag, xuid, uhs));
        if (playFabXsts != null && !playFabXsts.optString("Token", "").isEmpty()) {
            tokens.put(buildTokenEnvelope("Xtoken", "https://b980a380.minecraft.playfabapi.com/",
                    msaUserId, hasDisplaySignInClaims(playFabXsts), playFabXsts, gamertag, xuid, uhs));
        }
        if (realmsXsts != null && !realmsXsts.optString("Token", "").isEmpty()) {
            tokens.put(buildTokenEnvelope("Xtoken", "https://pocket.realms.minecraft.net/",
                    msaUserId, hasDisplaySignInClaims(realmsXsts), realmsXsts, gamertag, xuid, uhs));
        }
        if (bedrockXsts != null && !bedrockXsts.optString("Token", "").isEmpty()) {
            tokens.put(buildTokenEnvelope("Xtoken", "https://multiplayer.minecraft.net/",
                    msaUserId, hasDisplaySignInClaims(bedrockXsts), bedrockXsts, gamertag, xuid, uhs));
        }
        tokens.put(buildTokenEnvelope("Utoken", "http://auth.xboxlive.com",
                msaUserId, false, userResp, gamertag, xuid, uhs));

        JSONObject uRoot = new JSONObject();
        uRoot.put("deviceId", deviceIdBraced);
        uRoot.put("tokens", tokens);
        writeAtomicJson(new File(filesDir, "Xal." + TITLE_ID + ".Production.RETAIL.User." + b64User + ".json"), uRoot);

        // 6. Write ECDSA device identity to exact SharedPreferences read by com.microsoft.xal.crypto.Ecdsa
        String pubB64 = Base64.encodeToString(
                kp.getPublic().getEncoded(),
                Base64.URL_SAFE | Base64.NO_PADDING | Base64.NO_WRAP);
        String privB64 = Base64.encodeToString(
                kp.getPrivate().getEncoded(),
                Base64.URL_SAFE | Base64.NO_PADDING | Base64.NO_WRAP);
        SharedPreferences.Editor cryptoEd = ctx.getSharedPreferences(XAL_CRYPTO_PREFS, Context.MODE_PRIVATE).edit();
        cryptoEd.clear();
        cryptoEd.putString("id", "{" + deviceUuid + "}");
        cryptoEd.putString("public", pubB64);
        cryptoEd.putString("private", privB64);
        if (!cryptoEd.commit()) {
            throw new IllegalStateException("Failed to commit XAL crypto preferences.");
        }

        // 7. Persist VCPE summary + refresh_token & sync gamertag into native voice client
        SharedPreferences.Editor ed = ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).edit();
        ed.putString("gamertag", gamertag);
        ed.putString("xuid", xuid);
        ed.putString("msaUserId", msaUserId);
        ed.putString("refreshToken", refreshToken != null ? refreshToken : "");
        ed.putLong("msaExpireMs", msaExpireMs);
        ed.putLong("signedInAt", System.currentTimeMillis());
        ed.putInt("schemaVersion", CACHE_SCHEMA_VERSION);
        ed.commit();

        try {
            VcpeBridge.safeSetGameProfileName(gamertag);
        } catch (Throwable ignored) {
        }
        Log.i(TAG, "SISU Xbox Sign-In exported to filesDir for " + gamertag
                + " (playfab=" + (playFabXsts != null) + " realms=" + (realmsXsts != null) + ")");
        return gamertag;
    }

    private static void clearXalFiles(Context ctx) {
        try {
            File filesDir = ctx.getApplicationContext().getFilesDir();
            if (filesDir == null || !filesDir.isDirectory()) return;
            File legacyDir = new File(filesDir, "xal");
            if (legacyDir.exists()) deleteTree(legacyDir);
            File[] kids = filesDir.listFiles();
            if (kids != null) {
                for (File f : kids) {
                    if (f == null) continue;
                    String lower = f.getName().toLowerCase(Locale.US);
                    if (lower.startsWith("xal.") || lower.startsWith("xal_")) {
                        deleteTree(f);
                    }
                }
            }
        } catch (Throwable t) {
            Log.w(TAG, "clearXalFiles error: " + t.getMessage());
        }
    }

    private static String encodeUserId(String msaUserId) {
        return Base64.encodeToString(
                msaUserId.getBytes(StandardCharsets.UTF_8),
                Base64.URL_SAFE | Base64.NO_PADDING | Base64.NO_WRAP);
    }

    private static String firstNonEmpty(String... vals) {
        for (String v : vals) {
            if (v != null && !v.isEmpty()) return v;
        }
        return "";
    }

    private static JSONObject requestXsts(KeyPair kp, String deviceToken, String titleToken,
                                          String userToken, String relyingParty) throws Exception {
        JSONArray utArr = new JSONArray();
        utArr.put(userToken);
        JSONObject props = new JSONObject();
        props.put("SandboxId", "RETAIL");
        if (deviceToken != null && !deviceToken.isEmpty()) {
            props.put("DeviceToken", deviceToken);
        }
        if (titleToken != null && !titleToken.isEmpty()) {
            props.put("TitleToken", titleToken);
        }
        props.put("UserTokens", utArr);

        JSONObject req = new JSONObject();
        req.put("Properties", props);
        req.put("RelyingParty", relyingParty);
        req.put("TokenType", "JWT");
        byte[] body = req.toString().getBytes(StandardCharsets.UTF_8);
        if (kp != null) {
            try {
                String sig = signXboxRequest(kp, "POST", "/xsts/authorize", "", body);
                return httpPost("https://xsts.auth.xboxlive.com/xsts/authorize", "application/json", body, "1", sig);
            } catch (IllegalStateException e) {
                String msg = e.getMessage();
                if (msg == null || !msg.startsWith("HTTP 4")) {
                    throw e;
                }
                Log.w(TAG, "Signed XSTS got " + msg + ", retrying unsigned");
            }
        }
        return httpPost("https://xsts.auth.xboxlive.com/xsts/authorize", "application/json", body, "1", null);
    }

    private static boolean hasDisplaySignInClaims(JSONObject resp) {
        String gtg = extractXuiField(resp, "gtg");
        String xid = extractXuiField(resp, "xid");
        return (gtg != null && !gtg.isEmpty()) || (xid != null && !xid.isEmpty());
    }

    private static JSONObject buildTokenEnvelope(String identityType, String relyingParty,
                                                 String msaUserId, boolean hasSignInDisplayClaims,
                                                 JSONObject resp, String fallbackGamertag,
                                                 String fallbackXuid, String fallbackUhs) throws Exception {
        String tokenStr = resp.optString("Token", "");
        String issueInstant = resp.optString("IssueInstant", formatUtcIso(System.currentTimeMillis()));
        String notAfter = resp.optString("NotAfter", formatUtcIso(System.currentTimeMillis() + 8 * 3600_000L));

        // Preserve real DisplayClaims (agg, prv, mgt, mgs, umg, usr, uer, utr, ugc, xti, tid, xdi, etc.)
        JSONObject origDc = resp.optJSONObject("DisplayClaims");
        JSONObject displayClaims;
        if (origDc != null) {
            displayClaims = new JSONObject(origDc.toString());
        } else {
            displayClaims = new JSONObject();
        }

        if ("Xtoken".equals(identityType) || "Utoken".equals(identityType)) {
            JSONArray xuiArr = displayClaims.optJSONArray("xui");
            JSONObject xui;
            if (xuiArr != null && xuiArr.length() > 0 && xuiArr.optJSONObject(0) != null) {
                xui = xuiArr.getJSONObject(0);
            } else {
                xui = new JSONObject();
                xuiArr = new JSONArray();
                xuiArr.put(xui);
                displayClaims.put("xui", xuiArr);
            }
            if (fallbackUhs != null && !fallbackUhs.isEmpty() && xui.optString("uhs", "").isEmpty()) {
                xui.put("uhs", fallbackUhs);
            }
            if ("Xtoken".equals(identityType)) {
                if (fallbackGamertag != null && !fallbackGamertag.isEmpty() && xui.optString("gtg", "").isEmpty()) {
                    xui.put("gtg", fallbackGamertag);
                }
                if (fallbackXuid != null && !fallbackXuid.isEmpty() && xui.optString("xid", "").isEmpty()) {
                    xui.put("xid", fallbackXuid);
                }
            }
        }

        JSONObject data = new JSONObject();
        data.put("Token", tokenStr);
        data.put("NotAfter", notAfter);
        data.put("IssueInstant", issueInstant);
        data.put("ClientAttested", false);
        data.put("DisplayClaims", displayClaims);

        JSONObject env = new JSONObject();
        if (msaUserId != null && !msaUserId.isEmpty()) {
            env.put("MsaUserId", msaUserId);
        }
        env.put("HasSignInDisplayClaims", hasSignInDisplayClaims);
        env.put("IdentityType", identityType);
        env.put("Environment", "Production");
        env.put("Sandbox", "RETAIL");
        env.put("TokenType", "JWT");
        env.put("RelyingParty", relyingParty);
        env.put("SubRelyingParty", "");
        env.put("TokenData", data);
        return env;
    }

    private static String extractXuiField(JSONObject resp, String key) {
        if (resp == null) return "";
        try {
            JSONObject dc = resp.optJSONObject("DisplayClaims");
            if (dc == null) return "";
            JSONArray xui = dc.optJSONArray("xui");
            if (xui == null || xui.length() == 0) return "";
            return xui.getJSONObject(0).optString(key, "");
        } catch (Throwable ignored) {
            return "";
        }
    }

    private static JSONObject buildJwkProofKey(ECPublicKey pubKey) throws Exception {
        ECPoint w = pubKey.getW();
        byte[] x = toFixed32(w.getAffineX());
        byte[] y = toFixed32(w.getAffineY());
        JSONObject jwk = new JSONObject();
        jwk.put("kty", "EC");
        jwk.put("x", Base64.encodeToString(x, Base64.URL_SAFE | Base64.NO_PADDING | Base64.NO_WRAP));
        jwk.put("y", Base64.encodeToString(y, Base64.URL_SAFE | Base64.NO_PADDING | Base64.NO_WRAP));
        jwk.put("crv", "P-256");
        jwk.put("alg", "ES256");
        jwk.put("use", "sig");
        return jwk;
    }

    private static byte[] toFixed32(BigInteger v) {
        byte[] raw = v.toByteArray();
        byte[] out = new byte[32];
        if (raw.length == 32) return raw;
        if (raw.length > 32) {
            System.arraycopy(raw, raw.length - 32, out, 0, 32);
        } else {
            System.arraycopy(raw, 0, out, 32 - raw.length, raw.length);
        }
        return out;
    }

    private static String signXboxRequest(KeyPair kp, String method, String path, String authHeader, byte[] body)
            throws Exception {
        long filetime = (System.currentTimeMillis() + 11644473600000L) * 10000L;
        ByteBuffer hdr = ByteBuffer.allocate(12).order(ByteOrder.BIG_ENDIAN);
        hdr.putInt(1);
        hdr.putLong(filetime);
        byte[] prefix = hdr.array();

        ByteArrayOutputStream toSign = new ByteArrayOutputStream();
        toSign.write(prefix, 0, 4);
        toSign.write(0);
        toSign.write(prefix, 4, 8);
        toSign.write(0);
        toSign.write(method.getBytes(StandardCharsets.US_ASCII));
        toSign.write(0);
        toSign.write(path.getBytes(StandardCharsets.US_ASCII));
        toSign.write(0);
        toSign.write(authHeader.getBytes(StandardCharsets.US_ASCII));
        toSign.write(0);
        if (body != null && body.length > 0) {
            toSign.write(body);
        }
        toSign.write(0);

        Signature sig = Signature.getInstance("SHA256withECDSA");
        sig.initSign(kp.getPrivate());
        sig.update(toSign.toByteArray());
        byte[] der = sig.sign();
        byte[] p1363 = derToP1363(der);

        byte[] out = new byte[12 + 64];
        System.arraycopy(prefix, 0, out, 0, 12);
        System.arraycopy(p1363, 0, out, 12, 64);
        return Base64.encodeToString(out, Base64.NO_WRAP);
    }

    private static byte[] derToP1363(byte[] der) throws Exception {
        if (der == null || der.length < 8 || der[0] != 0x30) {
            throw new IllegalArgumentException("Invalid ECDSA DER signature.");
        }
        int idx = 2;
        if ((der[1] & 0x80) != 0) {
            idx = 2 + (der[1] & 0x7F);
        }
        if (der[idx] != 0x02) throw new IllegalArgumentException("Invalid DER R marker.");
        int rLen = der[idx + 1] & 0xFF;
        byte[] r = new byte[rLen];
        System.arraycopy(der, idx + 2, r, 0, rLen);
        idx = idx + 2 + rLen;
        if (der[idx] != 0x02) throw new IllegalArgumentException("Invalid DER S marker.");
        int sLen = der[idx + 1] & 0xFF;
        byte[] s = new byte[sLen];
        System.arraycopy(der, idx + 2, s, 0, sLen);

        byte[] out = new byte[64];
        copyUnsigned32(r, out, 0);
        copyUnsigned32(s, out, 32);
        return out;
    }

    private static void copyUnsigned32(byte[] src, byte[] dst, int dstOff) {
        if (src.length >= 32) {
            System.arraycopy(src, src.length - 32, dst, dstOff, 32);
        } else {
            System.arraycopy(src, 0, dst, dstOff + (32 - src.length), src.length);
        }
    }

    private static JSONObject httpPost(String urlStr, String contentType, byte[] body,
                                       String xblContract, String signature) throws Exception {
        HttpsURLConnection conn = (HttpsURLConnection) new URL(urlStr).openConnection();
        try {
            conn.setRequestMethod("POST");
            conn.setConnectTimeout(15000);
            conn.setReadTimeout(15000);
            conn.setDoOutput(true);
            conn.setRequestProperty("Content-Type", contentType);
            conn.setRequestProperty("Accept", "application/json");
            conn.setRequestProperty("User-Agent", "VCPE/1.0");
            if (xblContract != null) {
                conn.setRequestProperty("x-xbl-contract-version", xblContract);
            }
            if (signature != null) {
                conn.setRequestProperty("Signature", signature);
            }
            conn.setFixedLengthStreamingMode(body.length);
            try (OutputStream out = conn.getOutputStream()) {
                out.write(body);
                out.flush();
            }
            int code = conn.getResponseCode();
            InputStream in = (code >= 200 && code < 300) ? conn.getInputStream() : conn.getErrorStream();
            String respText = readAll(in);
            if (code < 200 || code >= 300) {
                String shortErr = respText.length() > 220 ? respText.substring(0, 220) : respText;
                throw new IllegalStateException("HTTP " + code + " from " + urlStr + ": " + shortErr);
            }
            return new JSONObject(respText);
        } finally {
            conn.disconnect();
        }
    }

    private static String readAll(InputStream in) throws Exception {
        if (in == null) return "";
        ByteArrayOutputStream bos = new ByteArrayOutputStream();
        byte[] buf = new byte[1024];
        int n;
        while ((n = in.read(buf)) > 0) {
            bos.write(buf, 0, n);
            if (bos.size() > 65536) break;
        }
        return bos.toString("UTF-8");
    }

    private static void writeAtomicJson(File dst, JSONObject json) throws Exception {
        AtomicFile af = new AtomicFile(dst);
        FileOutputStream fos = null;
        try {
            fos = af.startWrite();
            fos.write(json.toString().getBytes(StandardCharsets.UTF_8));
            af.finishWrite(fos);
        } catch (Exception e) {
            if (fos != null) af.failWrite(fos);
            throw e;
        }
    }

    private static void deleteTree(File f) {
        if (f == null || !f.exists()) return;
        if (f.isDirectory()) {
            File[] kids = f.listFiles();
            if (kids != null) {
                for (File k : kids) deleteTree(k);
            }
        }
        f.delete();
    }

    private static String formatUtcIso(long ms) {
        SimpleDateFormat sdf = new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss.SSS'Z'", Locale.US);
        sdf.setTimeZone(TimeZone.getTimeZone("UTC"));
        return sdf.format(new Date(ms));
    }

    private static String enc(String s) throws Exception {
        return URLEncoder.encode(s, "UTF-8");
    }
}

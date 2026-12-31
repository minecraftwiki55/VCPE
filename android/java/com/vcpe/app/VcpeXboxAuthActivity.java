package com.vcpe.app;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.webkit.CookieManager;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * Built-in Microsoft / Xbox Live OAuth sign-in screen.
 * Intercepts oauth20_desktop.srf?code=... and exports valid XAL tokens for Minecraft 1.26.51.
 */
public class VcpeXboxAuthActivity extends Activity {
    public static final String EXTRA_GAMERTAG = "gamertag";
    public static final String EXTRA_ERROR = "error";

    private WebView webView;
    private TextView statusText;
    private boolean exchanging = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (Build.VERSION.SDK_INT >= 21) {
            Window w = getWindow();
            if (w != null) {
                w.setStatusBarColor(Color.parseColor("#313233"));
                w.setNavigationBarColor(Color.parseColor("#2A2B2D"));
            }
        }

        Typeface mcFont = VcpeBridge.loadMinecraftFont(this, false);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.parseColor("#2A2B2D"));

        // Minimal OreUI top bar
        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setBackgroundColor(Color.parseColor("#313233"));
        topBar.setPadding(dp(12), dp(8), dp(12), dp(8));

        TextView title = new TextView(this);
        title.setText("XBOX SIGN IN");
        title.setTextColor(Color.WHITE);
        title.setTypeface(mcFont);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        topBar.addView(title, new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        Button cancelBtn = new Button(this);
        cancelBtn.setText("CANCEL");
        cancelBtn.setTypeface(mcFont);
        cancelBtn.setTextColor(Color.WHITE);
        cancelBtn.setBackgroundColor(Color.parseColor("#CA3636"));
        cancelBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        cancelBtn.setPadding(dp(12), dp(4), dp(12), dp(4));
        if (Build.VERSION.SDK_INT >= 21) {
            cancelBtn.setStateListAnimator(null);
        }
        cancelBtn.setOnClickListener(new CancelClickListener(this));
        topBar.addView(cancelBtn, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, dp(34)));

        root.addView(topBar, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        statusText = new TextView(this);
        statusText.setText("Sign in with your Microsoft account...");
        statusText.setTextColor(Color.parseColor("#F3C433"));
        statusText.setTypeface(mcFont);
        statusText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        statusText.setPadding(dp(12), dp(6), dp(12), dp(6));
        statusText.setBackgroundColor(Color.parseColor("#1E1E1F"));
        root.addView(statusText, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        webView = new WebView(this);
        WebSettings ws = webView.getSettings();
        ws.setJavaScriptEnabled(true);
        ws.setDomStorageEnabled(true);
        ws.setDatabaseEnabled(true);
        ws.setJavaScriptCanOpenWindowsAutomatically(true);
        ws.setSupportMultipleWindows(false);
        if (Build.VERSION.SDK_INT >= 21) {
            ws.setMixedContentMode(WebSettings.MIXED_CONTENT_COMPATIBILITY_MODE);
        }
        String ua = ws.getUserAgentString();
        if (ua != null && ua.contains("; wv")) {
            ws.setUserAgentString(ua.replace("; wv", ""));
        }
        CookieManager cm = CookieManager.getInstance();
        if (cm != null) {
            cm.setAcceptCookie(true);
            cm.setAcceptThirdPartyCookies(webView, true);
        }
        webView.setWebViewClient(new AuthWebViewClient(this));

        root.addView(webView, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        setContentView(root);
        webView.loadUrl(VcpeXboxAuth.AUTHORIZE_URL);
    }

    @Override
    protected void onDestroy() {
        if (webView != null) {
            try {
                webView.stopLoading();
                webView.destroy();
            } catch (Throwable ignored) {
            }
            webView = null;
        }
        super.onDestroy();
    }

    private boolean handleMaybeRedirect(String url) {
        if (url == null || !url.startsWith(VcpeXboxAuth.REDIRECT_URI)) {
            return false;
        }
        if (exchanging) return true;
        exchanging = true;

        Uri uri = Uri.parse(url);
        String code = uri.getQueryParameter("code");
        String err = uri.getQueryParameter("error");
        String errDesc = uri.getQueryParameter("error_description");
        if (err != null && !err.isEmpty()) {
            Intent res = new Intent();
            res.putExtra(EXTRA_ERROR, errDesc != null && !errDesc.isEmpty() ? errDesc : err);
            setResult(RESULT_CANCELED, res);
            finish();
            return true;
        }
        if (code == null || code.isEmpty()) {
            Intent res = new Intent();
            res.putExtra(EXTRA_ERROR, "No authorization code returned.");
            setResult(RESULT_CANCELED, res);
            finish();
            return true;
        }

        statusText.setText("Exchanging Xbox Live tokens...");
        statusText.setTextColor(Color.parseColor("#6BC349"));
        if (webView != null) {
            webView.setVisibility(View.INVISIBLE);
        }
        final String finalCode = code;
        new Thread(new TokenExchangeRunnable(this, finalCode), "vcpe-xbox-auth").start();
        return true;
    }

    private void onExchangeSuccess(String gamertag) {
        Intent res = new Intent();
        res.putExtra(EXTRA_GAMERTAG, gamertag);
        setResult(RESULT_OK, res);
        finish();
    }

    private void onExchangeError(String msg) {
        Intent res = new Intent();
        res.putExtra(EXTRA_ERROR, msg);
        setResult(RESULT_CANCELED, res);
        finish();
    }

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }

    private static final class CancelClickListener implements View.OnClickListener {
        private final VcpeXboxAuthActivity host;
        CancelClickListener(VcpeXboxAuthActivity host) { this.host = host; }
        @Override
        public void onClick(View v) {
            host.setResult(RESULT_CANCELED);
            host.finish();
        }
    }

    private static final class AuthWebViewClient extends WebViewClient {
        private final VcpeXboxAuthActivity host;
        AuthWebViewClient(VcpeXboxAuthActivity host) { this.host = host; }

        @Override
        public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
            if (request != null && request.getUrl() != null) {
                return host.handleMaybeRedirect(request.getUrl().toString());
            }
            return false;
        }

        @Override
        public boolean shouldOverrideUrlLoading(WebView view, String url) {
            return host.handleMaybeRedirect(url);
        }
    }

    private static final class TokenExchangeRunnable implements Runnable {
        private final VcpeXboxAuthActivity host;
        private final String code;
        TokenExchangeRunnable(VcpeXboxAuthActivity host, String code) {
            this.host = host;
            this.code = code;
        }
        @Override
        public void run() {
            try {
                final String gt = VcpeXboxAuth.completeSignInWithCode(host.getApplicationContext(), code);
                host.runOnUiThread(new FinishOkRunnable(host, gt));
            } catch (Throwable t) {
                VcpeApp.recordHandledError(host.getApplicationContext(), "VcpeXboxAuth failed", t);
                final String msg = t.getMessage() != null ? t.getMessage() : t.getClass().getSimpleName();
                host.runOnUiThread(new FinishErrRunnable(host, msg));
            }
        }
    }

    private static final class FinishOkRunnable implements Runnable {
        private final VcpeXboxAuthActivity host;
        private final String gt;
        FinishOkRunnable(VcpeXboxAuthActivity host, String gt) { this.host = host; this.gt = gt; }
        @Override public void run() { host.onExchangeSuccess(gt); }
    }

    private static final class FinishErrRunnable implements Runnable {
        private final VcpeXboxAuthActivity host;
        private final String msg;
        FinishErrRunnable(VcpeXboxAuthActivity host, String msg) { this.host = host; this.msg = msg; }
        @Override public void run() { host.onExchangeError(msg); }
    }
}

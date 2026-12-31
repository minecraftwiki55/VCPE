package com.vcpe.app;

import android.Manifest;
import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.LayerDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputFilter;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.widget.Button;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

public class VcpeLaunchActivity extends Activity {
    private static final int REQ_RECORD_AUDIO = 24454;
    private static final int REQ_XBOX_AUTH = 24456;

    // Sharp square beveled palette matching Minecraft Bedrock UI (zero rounded corners)
    private static final int ORE_OUTLINE    = Color.parseColor("#1E1E1F");
    private static final int ORE_BG         = Color.parseColor("#2A2B2D");
    private static final int ORE_HEADER     = Color.parseColor("#313233");
    private static final int ORE_PANEL      = Color.parseColor("#48494A");
    private static final int ORE_PANEL_HI   = Color.parseColor("#6B6C6E");
    private static final int ORE_PANEL_SH   = Color.parseColor("#2F3031");
    private static final int ORE_WELL       = Color.parseColor("#1E1E1F");
    private static final int ORE_WELL_TOP   = Color.parseColor("#111112");
    private static final int ORE_WELL_BOT   = Color.parseColor("#5E6063");

    private static final int ORE_GREEN      = Color.parseColor("#3C8527");
    private static final int ORE_GREEN_HI   = Color.parseColor("#6BC349");
    private static final int ORE_GREEN_SH   = Color.parseColor("#2A641C");

    private static final int ORE_GRAY       = Color.parseColor("#D0D1D4");
    private static final int ORE_GRAY_HI    = Color.parseColor("#ECEDF0");
    private static final int ORE_GRAY_SH    = Color.parseColor("#8C8D90");

    private static final int ORE_DARK_BTN   = Color.parseColor("#585A5D");
    private static final int ORE_DARK_HI    = Color.parseColor("#7B7D81");
    private static final int ORE_DARK_SH    = Color.parseColor("#363739");

    private static final int ORE_BLUE       = Color.parseColor("#2B6CE6");
    private static final int ORE_BLUE_HI    = Color.parseColor("#6C9DF8");
    private static final int ORE_BLUE_SH    = Color.parseColor("#1E4BA8");

    private static final int ORE_RED        = Color.parseColor("#CA3636");
    private static final int ORE_RED_HI     = Color.parseColor("#E85B5B");
    private static final int ORE_RED_SH     = Color.parseColor("#8D1E1E");

    private static final int ORE_DISABLED   = Color.parseColor("#58595C");
    private static final int ORE_DISABLED_H = Color.parseColor("#6A6B6E");
    private static final int ORE_DISABLED_S = Color.parseColor("#3B3C3E");

    private static final int ORE_GOLD       = Color.parseColor("#F3C433");
    private static final int ORE_TEXT_WHITE = Color.parseColor("#FFFFFF");
    private static final int ORE_TEXT_LIGHT = Color.parseColor("#E0E0E0");
    private static final int ORE_TEXT_MUTED = Color.parseColor("#A6A8AD");
    private static final int ORE_TEXT_DARK  = Color.parseColor("#1E1E1F");

    private Typeface mcFontDisplay;
    private Typeface mcFontBody;
    private TextView titleView;
    private TextView lanTitleView;
    private TextView roomNameLabel;
    private TextView mcStatusText;
    private TextView lanStatusText;
    private TextView statusFooter;
    private LinearLayout logBtnRow;
    private Button xboxLoginBtn;
    private Button resetLoginBtn;
    private Button copyLogBtn;
    private Button clearLogBtn;
    private String initErrorMsg = "";
    private EditText roomNameInput;
    private Button startLanBtn;
    private Button playBtn;

    // Tunnel (Beta) Host UI (JOIN moved completely inside the in-game Voice Menu!)
    private boolean tunnelHostPrivate = false;
    private TextView tunnelHostTitleView;
    private Button modePublicBtn;
    private Button modePrivateBtn;
    private LinearLayout hostCodeRow;
    private TextView hostCodeLabel;
    private EditText hostCodeInput;
    private Button regenCodeBtn;
    private Button startTunnelBtn;
    private LinearLayout tunnelLiveRow;
    private TextView tunnelHostStatusText;
    private Button copyTunnelBtn;

    private volatile boolean launching = false;
    private final Handler uiHandler = new Handler(Looper.getMainLooper());
    private Runnable lanRefreshTick;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        lanRefreshTick = () -> {
            refreshLanUi();
            refreshTunnelUi();
            uiHandler.postDelayed(lanRefreshTick, 1000);
        };
        if (Build.VERSION.SDK_INT >= 21) {
            Window w = getWindow();
            if (w != null) {
                w.setStatusBarColor(ORE_HEADER);
                w.setNavigationBarColor(ORE_BG);
            }
        }
        try {
            VcpeBridge.ensureNativeInitialized(this);
        } catch (Throwable t) {
            initErrorMsg = t.getMessage() != null ? t.getMessage() : t.getClass().getSimpleName();
            VcpeApp.recordHandledError(this, "nativeInit failed in onCreate", t);
        }
        mcFontDisplay = VcpeBridge.loadMinecraftFont(this, true);
        mcFontBody = VcpeBridge.loadMinecraftFont(this, false);
        setContentView(buildUi());
        refreshStatus();
        refreshXboxAuthUi();
        refreshLanUi();
        refreshTunnelModeUi();
        refreshTunnelUi();
        if (!initErrorMsg.isEmpty()) {
            showFeedback("Init error: " + initErrorMsg, ORE_RED_HI);
            updateLogRowVisibility();
        } else {
            showSavedCrashIfAny();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        launching = false;
        if (!VcpeBridge.hasRealMinecraftFont()) {
            mcFontDisplay = VcpeBridge.loadMinecraftFont(this, true);
            mcFontBody = VcpeBridge.loadMinecraftFont(this, false);
            applyFonts();
        }
        if (playBtn != null) {
            playBtn.setEnabled(true);
            playBtn.setText("PLAY");
        }
        refreshStatus();
        refreshXboxAuthUi();
        refreshLanUi();
        refreshTunnelUi();
        if (initErrorMsg.isEmpty()) {
            showSavedCrashIfAny();
        }
        uiHandler.removeCallbacks(lanRefreshTick);
        uiHandler.postDelayed(lanRefreshTick, 1000);
    }

    private void applyFonts() {
        if (titleView != null) titleView.setTypeface(mcFontDisplay);
        if (playBtn != null) playBtn.setTypeface(mcFontDisplay);
        TextView[] bodyViews = {
            mcStatusText, lanTitleView, roomNameLabel, roomNameInput, lanStatusText, startLanBtn,
            tunnelHostTitleView, modePublicBtn, modePrivateBtn, hostCodeLabel, hostCodeInput,
            regenCodeBtn, startTunnelBtn, tunnelHostStatusText, copyTunnelBtn, statusFooter,
            xboxLoginBtn, resetLoginBtn, copyLogBtn, clearLogBtn
        };
        for (TextView tv : bodyViews) {
            if (tv != null) tv.setTypeface(mcFontBody);
        }
    }

    @Override
    protected void onPause() {
        super.onPause();
        uiHandler.removeCallbacks(lanRefreshTick);
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == REQ_RECORD_AUDIO) {
            refreshStatus();
            if (launching) {
                doInjectAndLaunch();
            }
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_XBOX_AUTH) {
            refreshXboxAuthUi();
            if (resultCode == RESULT_OK && data != null) {
                String gt = data.getStringExtra(VcpeXboxAuthActivity.EXTRA_GAMERTAG);
                showFeedback("Signed in as " + (gt != null ? gt : "Xbox User") + ". Tap PLAY.", ORE_GREEN_HI);
            } else if (data != null) {
                String err = data.getStringExtra(VcpeXboxAuthActivity.EXTRA_ERROR);
                if (err != null && !err.isEmpty()) {
                    showFeedback("Xbox Sign-In failed: " + err, ORE_RED_HI);
                }
            }
        }
    }

    private int scaleColor(int color, float factor) {
        int r = Math.min(255, Math.max(0, Math.round(Color.red(color) * factor)));
        int g = Math.min(255, Math.max(0, Math.round(Color.green(color) * factor)));
        int b = Math.min(255, Math.max(0, Math.round(Color.blue(color) * factor)));
        return Color.argb(Color.alpha(color), r, g, b);
    }

    private Drawable oreBevel(int face, int topHi, int botLip, int borderPx, int lipPx) {
        return oreBevelInternal(face, topHi, botLip, borderPx, lipPx, 0);
    }

    private Drawable oreBevelInternal(int face, int topHi, int botLip, int borderPx, int lipPx, int pressShiftPx) {
        int topPad = dp(2) + pressShiftPx;
        int effLip = Math.max(dp(1), lipPx - pressShiftPx);
        LayerDrawable ld = new LayerDrawable(new Drawable[] {
            new ColorDrawable(ORE_OUTLINE),
            new ColorDrawable(botLip),
            new ColorDrawable(topHi),
            new ColorDrawable(face),
        });
        ld.setLayerInset(1, borderPx, borderPx, borderPx, borderPx);
        ld.setLayerInset(2, borderPx, borderPx + pressShiftPx, borderPx, borderPx + effLip);
        ld.setLayerInset(3, borderPx + dp(1), borderPx + topPad, borderPx + dp(1), borderPx + effLip);
        return ld;
    }

    private StateListDrawable oreButtonStateful(int face, int topHi, int botLip, int borderPx, int lipPx) {
        StateListDrawable states = new StateListDrawable();
        states.addState(new int[] {-android.R.attr.state_enabled},
                oreBevelInternal(ORE_DISABLED, ORE_DISABLED_H, ORE_DISABLED_S, borderPx, dp(2), 0));
        int pressShift = Math.max(dp(1), lipPx - dp(1));
        states.addState(new int[] {android.R.attr.state_pressed},
                oreBevelInternal(scaleColor(face, 0.86f), scaleColor(topHi, 0.82f),
                        scaleColor(botLip, 0.80f), borderPx, lipPx, pressShift));
        states.addState(new int[] {},
                oreBevelInternal(face, topHi, botLip, borderPx, lipPx, 0));
        return states;
    }

    private Drawable oreWell() {
        LayerDrawable ld = new LayerDrawable(new Drawable[] {
            new ColorDrawable(ORE_OUTLINE),
            new ColorDrawable(ORE_WELL_BOT),
            new ColorDrawable(ORE_WELL_TOP),
            new ColorDrawable(ORE_WELL),
        });
        int b = dp(2);
        ld.setLayerInset(1, b, b, b, b);
        ld.setLayerInset(2, b, b, b, b + dp(1));
        ld.setLayerInset(3, b, b + dp(2), b, b + dp(1));
        return ld;
    }

    private Button makeBtn(String label, int face, int hi, int sh, int textColor, int sp, int lipDp) {
        Button b = new Button(this);
        b.setText(label);
        b.setAllCaps(true);
        b.setTypeface(mcFontBody);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        b.setIncludeFontPadding(false);
        b.setTextColor(textColor);
        b.setPadding(dp(8), dp(2), dp(8), dp(lipDp + 1));
        if (textColor == ORE_TEXT_WHITE) {
            b.setShadowLayer(1f, 1f, 1f, Color.BLACK);
        }
        if (Build.VERSION.SDK_INT >= 21) {
            b.setStateListAnimator(null);
        }
        b.setBackground(oreButtonStateful(face, hi, sh, dp(2), dp(lipDp)));
        return b;
    }

    private EditText makeCodeInput(String initial, String hint) {
        EditText et = new EditText(this);
        et.setText(initial);
        et.setHint(hint);
        et.setTextColor(ORE_TEXT_WHITE);
        et.setHintTextColor(ORE_TEXT_MUTED);
        et.setTypeface(mcFontBody);
        et.setSingleLine(true);
        et.setInputType(InputType.TYPE_CLASS_NUMBER);
        et.setFilters(new InputFilter[] {new InputFilter.LengthFilter(6)});
        et.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        et.setMinHeight(dp(40));
        et.setPadding(dp(10), dp(7), dp(10), dp(7));
        et.setBackground(oreWell());
        return et;
    }

    private void showFeedback(String msg, int color) {
        if (msg == null || msg.isEmpty()) {
            statusFooter.setText("");
            statusFooter.setVisibility(View.GONE);
            return;
        }
        statusFooter.setText(msg);
        statusFooter.setTextColor(color);
        statusFooter.setVisibility(View.VISIBLE);
    }

    private View buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(ORE_BG);

        // Top Bar: Logo + VCPE (Minecraft Display font) | Spacer | MC Version Badge
        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setBackground(oreBevel(ORE_HEADER, ORE_PANEL_HI, ORE_OUTLINE, 0, dp(3)));
        topBar.setPadding(dp(16), dp(10), dp(16), dp(12));

        ImageView logo = new ImageView(this);
        logo.setImageResource(R.drawable.vcpe_mic_logo);
        Drawable logoDrawable = logo.getDrawable();
        if (logoDrawable != null) {
            logoDrawable.setFilterBitmap(false);
        }
        logo.setScaleType(ImageView.ScaleType.FIT_CENTER);
        LinearLayout.LayoutParams lpLogo = new LinearLayout.LayoutParams(dp(28), dp(28));
        lpLogo.rightMargin = dp(10);
        topBar.addView(logo, lpLogo);

        titleView = new TextView(this);
        titleView.setText("VCPE");
        titleView.setTextColor(ORE_TEXT_WHITE);
        titleView.setTypeface(mcFontDisplay);
        titleView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        titleView.setIncludeFontPadding(false);
        titleView.setPadding(0, 0, 0, dp(2));
        titleView.setShadowLayer(1f, 2f, 2f, Color.BLACK);
        LinearLayout.LayoutParams lpTitle = new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        topBar.addView(titleView, lpTitle);

        mcStatusText = new TextView(this);
        mcStatusText.setText("SCANNING...");
        mcStatusText.setTextColor(ORE_TEXT_WHITE);
        mcStatusText.setTypeface(mcFontBody);
        mcStatusText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        mcStatusText.setIncludeFontPadding(false);
        mcStatusText.setShadowLayer(1f, 1f, 1f, Color.BLACK);
        mcStatusText.setPadding(dp(10), dp(6), dp(10), dp(7));
        mcStatusText.setBackground(oreBevel(ORE_PANEL, ORE_PANEL_HI, ORE_PANEL_SH, dp(2), dp(2)));
        topBar.addView(mcStatusText);

        root.addView(topBar, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        // Centered single-column container (capped at 460dp so landscape never stretches)
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setVerticalScrollBarEnabled(false);

        LinearLayout centerWrap = new LinearLayout(this);
        centerWrap.setOrientation(LinearLayout.VERTICAL);
        centerWrap.setGravity(Gravity.CENTER);
        centerWrap.setPadding(dp(16), dp(18), dp(16), dp(20));

        int screenW = getResources().getDisplayMetrics().widthPixels;
        int colWidth = Math.max(dp(240), Math.min(screenW - dp(32), dp(460)));

        LinearLayout column = new LinearLayout(this);
        column.setOrientation(LinearLayout.VERTICAL);

        // --- LAN SERVER + Optional Host TUNNEL (BETA) Card ---
        LinearLayout lanCard = new LinearLayout(this);
        lanCard.setOrientation(LinearLayout.VERTICAL);
        lanCard.setBackground(oreBevel(ORE_PANEL, ORE_PANEL_HI, ORE_PANEL_SH, dp(2), dp(3)));
        lanCard.setPadding(dp(14), dp(12), dp(14), dp(14));

        lanTitleView = new TextView(this);
        lanTitleView.setText("LAN SERVER");
        lanTitleView.setTextColor(ORE_TEXT_WHITE);
        lanTitleView.setTypeface(mcFontBody);
        lanTitleView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        lanTitleView.setIncludeFontPadding(false);
        lanTitleView.setShadowLayer(1f, 2f, 2f, Color.BLACK);
        lanCard.addView(lanTitleView);

        roomNameLabel = new TextView(this);
        roomNameLabel.setText("ROOM NAME");
        roomNameLabel.setTextColor(ORE_TEXT_MUTED);
        roomNameLabel.setTypeface(mcFontBody);
        roomNameLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        roomNameLabel.setIncludeFontPadding(false);
        LinearLayout.LayoutParams lpRnLbl = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lpRnLbl.topMargin = dp(10);
        lanCard.addView(roomNameLabel, lpRnLbl);

        roomNameInput = new EditText(this);
        roomNameInput.setText("VCPE LAN Room");
        roomNameInput.setTextColor(ORE_TEXT_WHITE);
        roomNameInput.setHintTextColor(ORE_TEXT_MUTED);
        roomNameInput.setTypeface(mcFontBody);
        roomNameInput.setSingleLine(true);
        roomNameInput.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        roomNameInput.setMinHeight(dp(40));
        roomNameInput.setPadding(dp(10), dp(7), dp(10), dp(7));
        roomNameInput.setBackground(oreWell());
        LinearLayout.LayoutParams lpRn = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lpRn.topMargin = dp(4);
        lanCard.addView(roomNameInput, lpRn);

        lanStatusText = new TextView(this);
        lanStatusText.setText("OFFLINE  \u2022  " + VcpeBridge.getLocalWifiIp() + ":24454");
        lanStatusText.setTextColor(ORE_TEXT_LIGHT);
        lanStatusText.setTypeface(mcFontBody);
        lanStatusText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        lanStatusText.setIncludeFontPadding(false);
        lanStatusText.setSingleLine(true);
        LinearLayout.LayoutParams lpLs = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lpLs.topMargin = dp(8);
        lanCard.addView(lanStatusText, lpLs);

        startLanBtn = makeBtn("START LAN", ORE_GRAY, ORE_GRAY_HI, ORE_GRAY_SH, ORE_TEXT_DARK, 13, 3);
        startLanBtn.setOnClickListener(v -> toggleLanServer());
        LinearLayout.LayoutParams lpLanBtn = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(42));
        lpLanBtn.topMargin = dp(8);
        lanCard.addView(startLanBtn, lpLanBtn);

        // Subtle beveled divider
        View divTop = new View(this);
        divTop.setBackgroundColor(ORE_PANEL_SH);
        LinearLayout.LayoutParams lpDiv = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(1));
        lpDiv.topMargin = dp(12);
        lanCard.addView(divTop, lpDiv);
        View divBot = new View(this);
        divBot.setBackgroundColor(ORE_PANEL_HI);
        lanCard.addView(divBot, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(1)));

        // TUNNEL (BETA) Host Section
        tunnelHostTitleView = new TextView(this);
        tunnelHostTitleView.setText("TUNNEL (BETA)");
        tunnelHostTitleView.setTextColor(ORE_GOLD);
        tunnelHostTitleView.setTypeface(mcFontBody);
        tunnelHostTitleView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        tunnelHostTitleView.setIncludeFontPadding(false);
        tunnelHostTitleView.setShadowLayer(1f, 1f, 1f, Color.BLACK);
        LinearLayout.LayoutParams lpTh = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lpTh.topMargin = dp(10);
        lanCard.addView(tunnelHostTitleView, lpTh);

        LinearLayout modeRow = new LinearLayout(this);
        modeRow.setOrientation(LinearLayout.HORIZONTAL);
        modePublicBtn = makeBtn("PUBLIC", ORE_DARK_BTN, ORE_DARK_HI, ORE_DARK_SH, ORE_TEXT_WHITE, 11, 2);
        modePrivateBtn = makeBtn("PRIVATE", ORE_BLUE, ORE_BLUE_HI, ORE_BLUE_SH, ORE_TEXT_WHITE, 11, 2);
        modePublicBtn.setOnClickListener(v -> {
            tunnelHostPrivate = false;
            refreshTunnelModeUi();
        });
        modePrivateBtn.setOnClickListener(v -> {
            tunnelHostPrivate = true;
            if (!VcpeTunnelManager.isValidCode6(hostCodeInput.getText().toString().trim())) {
                hostCodeInput.setText(VcpeTunnelManager.generateCode6());
            }
            refreshTunnelModeUi();
        });
        LinearLayout.LayoutParams lpM1 = new LinearLayout.LayoutParams(0, dp(36), 1f);
        lpM1.rightMargin = dp(4);
        LinearLayout.LayoutParams lpM2 = new LinearLayout.LayoutParams(0, dp(36), 1f);
        lpM2.leftMargin = dp(4);
        modeRow.addView(modePublicBtn, lpM1);
        modeRow.addView(modePrivateBtn, lpM2);
        LinearLayout.LayoutParams lpModeRow = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lpModeRow.topMargin = dp(6);
        lanCard.addView(modeRow, lpModeRow);

        // 6-digit vault code row (visible only in PRIVATE mode)
        hostCodeRow = new LinearLayout(this);
        hostCodeRow.setOrientation(LinearLayout.HORIZONTAL);
        hostCodeRow.setGravity(Gravity.CENTER_VERTICAL);

        hostCodeLabel = new TextView(this);
        hostCodeLabel.setText("6-DIGIT CODE");
        hostCodeLabel.setTextColor(ORE_TEXT_MUTED);
        hostCodeLabel.setTypeface(mcFontBody);
        hostCodeLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        hostCodeLabel.setIncludeFontPadding(false);
        LinearLayout.LayoutParams lpHcl = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lpHcl.rightMargin = dp(8);
        hostCodeRow.addView(hostCodeLabel, lpHcl);

        hostCodeInput = makeCodeInput(VcpeTunnelManager.generateCode6(), "123456");
        LinearLayout.LayoutParams lpHci = new LinearLayout.LayoutParams(0, dp(40), 1f);
        lpHci.rightMargin = dp(6);
        hostCodeRow.addView(hostCodeInput, lpHci);

        regenCodeBtn = makeBtn("NEW", ORE_DARK_BTN, ORE_DARK_HI, ORE_DARK_SH, ORE_TEXT_WHITE, 11, 2);
        regenCodeBtn.setOnClickListener(v -> hostCodeInput.setText(VcpeTunnelManager.generateCode6()));
        hostCodeRow.addView(regenCodeBtn, new LinearLayout.LayoutParams(dp(64), dp(40)));

        LinearLayout.LayoutParams lpHcr = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lpHcr.topMargin = dp(8);
        lanCard.addView(hostCodeRow, lpHcr);

        startTunnelBtn = makeBtn("START TUNNEL (BETA)", ORE_BLUE, ORE_BLUE_HI, ORE_BLUE_SH, ORE_TEXT_WHITE, 12, 3);
        startTunnelBtn.setOnClickListener(v -> toggleHostTunnel());
        LinearLayout.LayoutParams lpStb = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(42));
        lpStb.topMargin = dp(8);
        lanCard.addView(startTunnelBtn, lpStb);

        tunnelLiveRow = new LinearLayout(this);
        tunnelLiveRow.setOrientation(LinearLayout.HORIZONTAL);
        tunnelLiveRow.setGravity(Gravity.CENTER_VERTICAL);
        tunnelLiveRow.setVisibility(View.GONE);

        tunnelHostStatusText = new TextView(this);
        tunnelHostStatusText.setText("OFFLINE");
        tunnelHostStatusText.setTextColor(ORE_TEXT_LIGHT);
        tunnelHostStatusText.setTypeface(mcFontBody);
        tunnelHostStatusText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        tunnelHostStatusText.setIncludeFontPadding(false);
        tunnelHostStatusText.setSingleLine(true);
        tunnelLiveRow.addView(tunnelHostStatusText, new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        copyTunnelBtn = makeBtn("COPY", ORE_GRAY, ORE_GRAY_HI, ORE_GRAY_SH, ORE_TEXT_DARK, 10, 2);
        copyTunnelBtn.setOnClickListener(v -> copyHostTunnelInfo());
        LinearLayout.LayoutParams lpCopy = new LinearLayout.LayoutParams(dp(64), dp(34));
        lpCopy.leftMargin = dp(6);
        tunnelLiveRow.addView(copyTunnelBtn, lpCopy);

        LinearLayout.LayoutParams lpTlr = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lpTlr.topMargin = dp(6);
        lanCard.addView(tunnelLiveRow, lpTlr);

        column.addView(lanCard, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        // --- Primary Tactile Green PLAY Button ---
        playBtn = new Button(this);
        playBtn.setText("PLAY");
        playBtn.setAllCaps(true);
        playBtn.setTypeface(mcFontDisplay);
        playBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        playBtn.setIncludeFontPadding(false);
        playBtn.setTextColor(ORE_TEXT_WHITE);
        playBtn.setShadowLayer(1f, 2f, 2f, Color.BLACK);
        playBtn.setPadding(dp(16), 0, dp(16), dp(6));
        if (Build.VERSION.SDK_INT >= 21) {
            playBtn.setStateListAnimator(null);
        }
        playBtn.setBackground(oreButtonStateful(ORE_GREEN, ORE_GREEN_HI, ORE_GREEN_SH, dp(2), dp(4)));
        playBtn.setOnClickListener(v -> onPlayClicked());
        LinearLayout.LayoutParams lpPlay = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(54));
        lpPlay.topMargin = dp(12);
        column.addView(playBtn, lpPlay);

        // Subtle Feedback Footer (hidden when idle)
        statusFooter = new TextView(this);
        statusFooter.setText("");
        statusFooter.setTextColor(ORE_TEXT_MUTED);
        statusFooter.setTypeface(mcFontBody);
        statusFooter.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        statusFooter.setGravity(Gravity.CENTER);
        statusFooter.setVisibility(View.GONE);
        LinearLayout.LayoutParams lpFoot = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lpFoot.topMargin = dp(10);
        column.addView(statusFooter, lpFoot);

        // Compact utility/diagnostic row (XBOX SIGN IN + RESET LOGIN + COPY LOG always visible)
        logBtnRow = new LinearLayout(this);
        logBtnRow.setOrientation(LinearLayout.HORIZONTAL);
        logBtnRow.setGravity(Gravity.CENTER);
        logBtnRow.setVisibility(View.VISIBLE);

        xboxLoginBtn = makeBtn("XBOX SIGN IN", ORE_GREEN, ORE_GREEN_HI, ORE_GREEN_SH, ORE_TEXT_WHITE, 10, 2);
        xboxLoginBtn.setOnClickListener(v -> startActivityForResult(
                new Intent(this, VcpeXboxAuthActivity.class), REQ_XBOX_AUTH));
        LinearLayout.LayoutParams lpXbox = new LinearLayout.LayoutParams(dp(122), dp(34));
        lpXbox.rightMargin = dp(5);
        logBtnRow.addView(xboxLoginBtn, lpXbox);

        resetLoginBtn = makeBtn("RESET LOGIN", ORE_DARK_BTN, ORE_DARK_HI, ORE_DARK_SH, ORE_GOLD, 10, 2);
        resetLoginBtn.setOnClickListener(v -> {
            VcpeXboxAuth.signOut(this);
            refreshXboxAuthUi();
            showFeedback("Xbox login cache cleared. Tap XBOX SIGN IN.", ORE_GREEN_HI);
        });
        LinearLayout.LayoutParams lpReset = new LinearLayout.LayoutParams(dp(110), dp(34));
        lpReset.rightMargin = dp(5);
        logBtnRow.addView(resetLoginBtn, lpReset);

        copyLogBtn = makeBtn("COPY LOG", ORE_DARK_BTN, ORE_DARK_HI, ORE_DARK_SH, ORE_TEXT_WHITE, 10, 2);
        copyLogBtn.setOnClickListener(v -> copyLastCrashLog());
        LinearLayout.LayoutParams lpCopyLog = new LinearLayout.LayoutParams(dp(92), dp(34));
        lpCopyLog.rightMargin = dp(5);
        logBtnRow.addView(copyLogBtn, lpCopyLog);

        clearLogBtn = makeBtn("CLEAR", ORE_DARK_BTN, ORE_DARK_HI, ORE_DARK_SH, ORE_TEXT_LIGHT, 10, 2);
        clearLogBtn.setVisibility(View.GONE);
        clearLogBtn.setOnClickListener(v -> {
            VcpeApp.clearLastCrash(this);
            updateLogRowVisibility();
            showFeedback("", ORE_TEXT_MUTED);
        });
        logBtnRow.addView(clearLogBtn, new LinearLayout.LayoutParams(dp(64), dp(34)));

        LinearLayout.LayoutParams lpLogRow = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lpLogRow.topMargin = dp(10);
        column.addView(logBtnRow, lpLogRow);

        centerWrap.addView(column, new LinearLayout.LayoutParams(
                colWidth, LinearLayout.LayoutParams.WRAP_CONTENT));

        scroll.addView(centerWrap, new ScrollView.LayoutParams(
                ScrollView.LayoutParams.MATCH_PARENT, ScrollView.LayoutParams.WRAP_CONTENT));

        root.addView(scroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
        return root;
    }

    private void refreshXboxAuthUi() {
        if (xboxLoginBtn == null) return;
        String gt = VcpeXboxAuth.getSignedInGamertag(this);
        if (gt != null && !gt.isEmpty()) {
            String label = gt.length() > 10 ? gt.substring(0, 10) : gt;
            xboxLoginBtn.setText("XBOX: " + label);
            xboxLoginBtn.setBackground(oreButtonStateful(ORE_GREEN, ORE_GREEN_HI, ORE_GREEN_SH, dp(2), dp(2)));
        } else {
            xboxLoginBtn.setText("XBOX SIGN IN");
            xboxLoginBtn.setBackground(oreButtonStateful(ORE_BLUE, ORE_BLUE_HI, ORE_BLUE_SH, dp(2), dp(2)));
        }
    }

    private void refreshStatus() {
        VcpeBridge.GameInfo info = VcpeBridge.findMinecraft(this);
        if (info != null && info.hasArm64Libs) {
            mcStatusText.setText("MC " + info.versionName);
            mcStatusText.setBackground(oreBevel(ORE_GREEN, ORE_GREEN_HI, ORE_GREEN_SH, dp(2), dp(2)));
        } else if (info != null && info.is32BitOnly) {
            mcStatusText.setText("MC 32-BIT ONLY");
            mcStatusText.setBackground(oreBevel(ORE_RED, ORE_RED_HI, ORE_RED_SH, dp(2), dp(2)));
            showFeedback("Installed Minecraft is 32-bit. ARM64 Minecraft is required.", ORE_RED_HI);
        } else {
            mcStatusText.setText("MC NOT FOUND");
            mcStatusText.setBackground(oreBevel(ORE_RED, ORE_RED_HI, ORE_RED_SH, dp(2), dp(2)));
        }
    }

    private void updateLogRowVisibility() {
        if (logBtnRow != null) {
            logBtnRow.setVisibility(View.VISIBLE);
        }
        if (clearLogBtn != null) {
            String log = VcpeApp.readLastCrash(this);
            clearLogBtn.setVisibility((log != null && !log.isEmpty()) ? View.VISIBLE : View.GONE);
        }
    }

    private void showSavedCrashIfAny() {
        String log = VcpeApp.readLastCrash(this);
        if (log == null || log.isEmpty()) {
            updateLogRowVisibility();
            return;
        }
        String summary = "Previous error recorded.";
        String[] lines = log.split("\n");
        for (String line : lines) {
            String t = line.trim();
            if (t.startsWith("Stage:") || t.contains("Exception") || t.contains("Error")) {
                summary = t.length() > 96 ? t.substring(0, 96) + "..." : t;
                break;
            }
        }
        showFeedback("Last error: " + summary, ORE_RED_HI);
        updateLogRowVisibility();
    }

    private void copyLastCrashLog() {
        String log = VcpeApp.collectDiagnosticLog(this);
        if (log == null || log.isEmpty()) {
            log = VcpeBridge.buildDeviceReport(this);
        }
        try {
            ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm != null) {
                cm.setPrimaryClip(ClipData.newPlainText("VCPE Log", log));
                showFeedback("Diagnostic log copied.", ORE_GREEN_HI);
            }
        } catch (Throwable ignored) {
        }
    }

    private void refreshLanUi() {
        boolean running = false;
        int count = 0;
        try {
            running = VcpeBridge.nativeIsLanServerRunning();
            count = VcpeBridge.nativeGetLanPlayerCount();
        } catch (Throwable ignored) {
        }
        String ip = VcpeBridge.getLocalWifiIp();
        if (running) {
            lanStatusText.setText("LIVE  \u2022  " + ip + ":24454  \u2022  " + count + "/6");
            lanStatusText.setTextColor(ORE_GREEN_HI);
            startLanBtn.setText("STOP LAN");
            startLanBtn.setTextColor(ORE_TEXT_WHITE);
            startLanBtn.setShadowLayer(1f, 1f, 1f, Color.BLACK);
            startLanBtn.setBackground(oreButtonStateful(ORE_RED, ORE_RED_HI, ORE_RED_SH, dp(2), dp(3)));
        } else {
            lanStatusText.setText("OFFLINE  \u2022  " + ip + ":24454");
            lanStatusText.setTextColor(ORE_TEXT_LIGHT);
            startLanBtn.setText("START LAN");
            startLanBtn.setTextColor(ORE_TEXT_DARK);
            startLanBtn.setShadowLayer(0f, 0f, 0f, Color.TRANSPARENT);
            startLanBtn.setBackground(oreButtonStateful(ORE_GRAY, ORE_GRAY_HI, ORE_GRAY_SH, dp(2), dp(3)));
        }
    }

    private void refreshTunnelModeUi() {
        if (tunnelHostPrivate) {
            modePrivateBtn.setBackground(oreButtonStateful(ORE_BLUE, ORE_BLUE_HI, ORE_BLUE_SH, dp(2), dp(2)));
            modePrivateBtn.setTextColor(ORE_TEXT_WHITE);
            modePublicBtn.setBackground(oreButtonStateful(ORE_DARK_BTN, ORE_DARK_HI, ORE_DARK_SH, dp(2), dp(2)));
            modePublicBtn.setTextColor(ORE_TEXT_LIGHT);
            hostCodeRow.setVisibility(View.VISIBLE);
        } else {
            modePublicBtn.setBackground(oreButtonStateful(ORE_GREEN, ORE_GREEN_HI, ORE_GREEN_SH, dp(2), dp(2)));
            modePublicBtn.setTextColor(ORE_TEXT_WHITE);
            modePrivateBtn.setBackground(oreButtonStateful(ORE_DARK_BTN, ORE_DARK_HI, ORE_DARK_SH, dp(2), dp(2)));
            modePrivateBtn.setTextColor(ORE_TEXT_LIGHT);
            hostCodeRow.setVisibility(View.GONE);
        }
    }

    private void refreshTunnelUi() {
        boolean hLive = VcpeTunnelManager.isHostLive();
        boolean hStart = VcpeTunnelManager.isHostStarting();
        String hSt = VcpeTunnelManager.getHostStatus();
        if (hLive || hStart) {
            startTunnelBtn.setText("STOP TUNNEL");
            startTunnelBtn.setBackground(oreButtonStateful(ORE_RED, ORE_RED_HI, ORE_RED_SH, dp(2), dp(3)));
            tunnelLiveRow.setVisibility(View.VISIBLE);
            tunnelHostStatusText.setText(hSt);
            tunnelHostStatusText.setTextColor(hLive ? ORE_GREEN_HI : ORE_GOLD);
            copyTunnelBtn.setVisibility(hLive ? View.VISIBLE : View.GONE);
        } else {
            startTunnelBtn.setText("START TUNNEL (BETA)");
            startTunnelBtn.setBackground(oreButtonStateful(ORE_BLUE, ORE_BLUE_HI, ORE_BLUE_SH, dp(2), dp(3)));
            if (hSt != null && (hSt.startsWith("ERROR") || hSt.startsWith("TUNNEL ERROR"))) {
                tunnelLiveRow.setVisibility(View.VISIBLE);
                tunnelHostStatusText.setText(hSt);
                tunnelHostStatusText.setTextColor(ORE_RED_HI);
                copyTunnelBtn.setVisibility(View.GONE);
            } else {
                tunnelLiveRow.setVisibility(View.GONE);
            }
        }
    }

    private void toggleLanServer() {
        try {
            VcpeBridge.ensureNativeInitialized(this);
            if (VcpeBridge.nativeIsLanServerRunning()) {
                VcpeTunnelManager.stopHostTunnel();
                VcpeBridge.nativeStopLanServer();
                showFeedback("LAN server stopped.", ORE_TEXT_MUTED);
            } else {
                String rn = roomNameInput.getText().toString().trim();
                if (rn.isEmpty()) rn = "VCPE LAN Room";
                int rc = VcpeBridge.nativeStartLanServer(rn, 24454);
                if (rc == 0) {
                    showFeedback("LAN server live on " + VcpeBridge.getLocalWifiIp() + ":24454", ORE_GREEN_HI);
                } else {
                    showFeedback("Could not start LAN server on UDP 24454.", ORE_RED_HI);
                }
            }
        } catch (Throwable t) {
            showFeedback("LAN error: " + t.getMessage(), ORE_RED_HI);
        }
        refreshLanUi();
        refreshTunnelUi();
    }

    private void toggleHostTunnel() {
        if (VcpeTunnelManager.isHostLive() || VcpeTunnelManager.isHostStarting()) {
            VcpeTunnelManager.stopHostTunnel();
            showFeedback("Tunnel stopped.", ORE_TEXT_MUTED);
            refreshTunnelUi();
            return;
        }
        String rn = roomNameInput.getText().toString().trim();
        if (rn.isEmpty()) rn = "VCPE LAN Room";
        String code = hostCodeInput.getText().toString().trim();
        if (tunnelHostPrivate && !VcpeTunnelManager.isValidCode6(code)) {
            showFeedback("Enter a valid 6-digit code for Private room.", ORE_RED_HI);
            return;
        }
        VcpeTunnelManager.startHostTunnel(this, rn, 24454, tunnelHostPrivate, code);
        showFeedback("Starting Cloudflare Tunnel (Beta)...", ORE_GOLD);
        refreshTunnelUi();
    }

    private void copyHostTunnelInfo() {
        String url = VcpeTunnelManager.getHostUrl();
        if (url == null || url.isEmpty()) return;
        String text = VcpeTunnelManager.isHostPrivate()
                ? (url + "  CODE: " + VcpeTunnelManager.getHostCode())
                : url;
        try {
            ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm != null) {
                cm.setPrimaryClip(ClipData.newPlainText("VCPE Tunnel", text));
                showFeedback("Copied: " + text, ORE_GREEN_HI);
            }
        } catch (Throwable ignored) {
        }
    }

    private void onPlayClicked() {
        if (launching) return;
        launching = true;
        if (Build.VERSION.SDK_INT >= 23 &&
                checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            showFeedback("Requesting microphone permission...", ORE_TEXT_LIGHT);
            requestPermissions(new String[] {Manifest.permission.RECORD_AUDIO}, REQ_RECORD_AUDIO);
            return;
        }
        doInjectAndLaunch();
    }

    private void doInjectAndLaunch() {
        playBtn.setEnabled(false);
        playBtn.setText("LAUNCHING...");
        showFeedback("Starting Minecraft...", ORE_TEXT_LIGHT);
        VcpeTunnelDirectory.scanPublicTunnels(this);
        new Thread(() -> {
            try {
                try {
                    VcpeXboxAuth.refreshIfNeeded(this);
                } catch (Throwable authErr) {
                    android.util.Log.w("VCPE-XboxAuth", "Pre-launch token refresh skipped: " + authErr.getMessage());
                }
                final Intent intent = VcpeBridge.prepareMinecraftLaunch(this);
                runOnUiThread(() -> {
                    try {
                        startActivity(intent);
                    } catch (Throwable launchErr) {
                        launching = false;
                        VcpeApp.recordHandledError(this, "startActivity failed", launchErr);
                        String lmsg = launchErr.getMessage() != null
                                ? launchErr.getMessage() : launchErr.getClass().getSimpleName();
                        playBtn.setEnabled(true);
                        playBtn.setText("PLAY");
                        showFeedback("Launch failed: " + lmsg, ORE_RED_HI);
                        updateLogRowVisibility();
                    }
                });
            } catch (Throwable t) {
                launching = false;
                VcpeApp.recordHandledError(this, "prepareMinecraftLaunch failed", t);
                String msg = t.getMessage() != null ? t.getMessage() : t.getClass().getSimpleName();
                runOnUiThread(() -> {
                    playBtn.setEnabled(true);
                    playBtn.setText("PLAY");
                    showFeedback("Launch failed: " + msg, ORE_RED_HI);
                    updateLogRowVisibility();
                });
            }
        }).start();
    }

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }
}

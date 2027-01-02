package com.origin.launcher.discord;

import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.View;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.ProgressBar;

import androidx.appcompat.widget.Toolbar;

import com.google.android.material.floatingactionbutton.ExtendedFloatingActionButton;
import com.origin.launcher.R;
import com.origin.launcher.activity.BaseThemedActivity;

import java.util.concurrent.RejectedExecutionException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

import okhttp3.OkHttpClient;

/**
 * Runs the OAuth authorization-code flow and captures the hosted redirect so the
 * code can be exchanged with PKCE. WebView storage is never used for tokens.
 */
public class DiscordLoginActivity extends BaseThemedActivity {
    private static final String TAG = "DiscordLoginActivity";
    public static final int DISCORD_LOGIN_REQUEST_CODE = 1001;

    private final OkHttpClient httpClient = new OkHttpClient.Builder()
            .connectTimeout(15, java.util.concurrent.TimeUnit.SECONDS)
            .readTimeout(15, java.util.concurrent.TimeUnit.SECONDS)
            .build();
    private ExecutorService executor;
    private Handler mainHandler;
    private ProgressBar progressBar;
    private ExtendedFloatingActionButton backButton;
    private WebView webView;
    private volatile String pendingState;
    private volatile String pendingVerifier;
    private volatile String pendingRedirectUri;
    private volatile boolean finished;
    private volatile boolean callbackHandled;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_discord_login);
        executor = Executors.newSingleThreadExecutor();
        mainHandler = new Handler(Looper.getMainLooper());
        setupToolbar();
        initializeViews();
        setupWebView();
        startLogin();
    }

    private void setupToolbar() {
        Toolbar toolbar = findViewById(R.id.toolbar);
        if (toolbar != null) {
            setSupportActionBar(toolbar);
            if (getSupportActionBar() != null) {
                getSupportActionBar().setTitle("Link Discord");
                getSupportActionBar().setDisplayHomeAsUpEnabled(true);
            }
        }
    }

    private void initializeViews() {
        webView = findViewById(R.id.webview);
        progressBar = findViewById(R.id.progress_bar);
        backButton = findViewById(R.id.back_button);
        if (webView == null) {
            finishWithError("Unable to initialize Discord login");
            return;
        }
        if (progressBar != null) progressBar.setVisibility(View.VISIBLE);
        if (backButton != null) {
            backButton.setText("Cancel");
            backButton.setOnClickListener(v -> onBackPressed());
        }
    }

    private void setupWebView() {
        if (webView == null) return;
        WebSettings settings = webView.getSettings();
        settings.setJavaScriptEnabled(true);
        settings.setDomStorageEnabled(true);
        settings.setAllowFileAccess(false);
        settings.setAllowContentAccess(false);
        webView.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, String url) {
                return handleRedirect(url);
            }

            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                return handleRedirect(request.getUrl().toString());
            }

            @Override
            public void onPageStarted(WebView view, String url, android.graphics.Bitmap favicon) {
                super.onPageStarted(view, url, favicon);
                if (handleRedirect(url)) return;
                if (progressBar != null) progressBar.setVisibility(View.VISIBLE);
            }

            @Override
            public void onPageFinished(WebView view, String url) {
                super.onPageFinished(view, url);
                if (progressBar != null) progressBar.setVisibility(View.GONE);
            }
        });
    }

    private void startLogin() {
        if (finished || webView == null) return;
        try {
            pendingState = DiscordOAuth.newState();
            pendingVerifier = DiscordOAuth.generateCodeVerifier();
            pendingRedirectUri = DiscordOAuth.REDIRECT_URI;
            callbackHandled = false;
            String url = DiscordOAuth.buildAuthorizeUrl(
                    DiscordOAuth.APPLICATION_ID,
                    pendingRedirectUri,
                    DiscordOAuth.codeChallenge(pendingVerifier),
                    pendingState);
            webView.loadUrl(url);
        } catch (Exception e) {
            Log.e(TAG, "Unable to start Discord OAuth", e);
            finishWithError("Unable to start Discord login: " + e.getMessage());
        }
    }

    private boolean handleRedirect(String url) {
        if (finished || callbackHandled || url == null) return false;
        Uri callback = Uri.parse(url);
        if (!isHostedCallback(callback)) return false;

        callbackHandled = true;
        if (webView != null) webView.stopLoading();
        handleOAuthCallback(
                getParameter(callback, "state"),
                getParameter(callback, "code"),
                getParameter(callback, "error"),
                getParameter(callback, "error_description"));
        return true;
    }

    private static boolean isHostedCallback(Uri callback) {
        Uri expected = Uri.parse(DiscordOAuth.REDIRECT_URI);
        String expectedPath = expected.getPath();
        String callbackPath = callback.getPath();
        boolean samePath = same(expectedPath, callbackPath)
                || (expectedPath != null && (expectedPath + "/").equals(callbackPath));
        return same(expected.getScheme(), callback.getScheme())
                && same(expected.getHost(), callback.getHost())
                && expected.getPort() == callback.getPort()
                && samePath;
    }

    private static boolean same(String first, String second) {
        return first == null ? second == null : first.equalsIgnoreCase(second);
    }

    private static String getParameter(Uri uri, String name) {
        String value = uri.getQueryParameter(name);
        if (value == null && uri.getFragment() != null) {
            Uri fragment = Uri.parse("https://callback/?" + uri.getFragment());
            value = fragment.getQueryParameter(name);
        }
        return value;
    }

    private void handleOAuthCallback(String state, String code, String error,
                                     String errorDescription) {
        try {
            executor.execute(() -> {
                if (finished) return;
                if (pendingState == null || !pendingState.equals(state)) {
                    finishWithError("Discord login state mismatch. Please try again.");
                    return;
                }
                if (error != null) {
                    finishWithError("Discord login failed: " + error
                            + (errorDescription == null ? "" : ": " + errorDescription));
                    return;
                }
                if (code == null || code.isEmpty()) {
                    finishWithError("Discord did not return an authorization code");
                    return;
                }
                try {
                    String redirectUri = pendingRedirectUri == null
                            ? DiscordOAuth.REDIRECT_URI : pendingRedirectUri;
                    DiscordOAuth.Tokens tokens = DiscordOAuth.exchangeCode(
                            httpClient, DiscordOAuth.APPLICATION_ID, redirectUri,
                            code, pendingVerifier);
                    DiscordOAuth.User user = DiscordOAuth.fetchUser(httpClient, tokens);
                    Intent result = new Intent();
                    result.putExtra("success", true);
                    result.putExtra("access_token", tokens.accessToken);
                    result.putExtra("refresh_token", tokens.refreshToken);
                    result.putExtra("expires_in", tokens.expiresIn);
                    result.putExtra("obtained_at", tokens.obtainedAt);
                    result.putExtra("user_id", user.id);
                    result.putExtra("username", user.username);
                    result.putExtra("discriminator", user.discriminator);
                    result.putExtra("avatar", user.avatar);
                    mainHandler.post(() -> finishWithSuccess(result));
                } catch (Exception e) {
                    Log.e(TAG, "Discord OAuth exchange failed", e);
                    finishWithError("Discord login failed: " + e.getMessage());
                }
            });
        } catch (RejectedExecutionException e) {
            Log.w(TAG, "Discord login executor is no longer available", e);
        }
    }

    private void finishWithSuccess(Intent result) {
        if (Looper.myLooper() != Looper.getMainLooper()) {
            mainHandler.post(() -> finishWithSuccess(result));
            return;
        }
        if (finished) return;
        finished = true;
        if (webView != null) webView.stopLoading();
        setResult(RESULT_OK, result);
        finish();
    }

    private void finishWithError(String error) {
        if (Looper.myLooper() != Looper.getMainLooper()) {
            mainHandler.post(() -> finishWithError(error));
            return;
        }
        if (finished) return;
        finished = true;
        if (webView != null) webView.stopLoading();
        Intent result = new Intent();
        result.putExtra("success", false);
        result.putExtra("error", error == null ? "Discord login failed" : error);
        setResult(RESULT_CANCELED, result);
        finish();
    }

    @Override
    public boolean onSupportNavigateUp() {
        onBackPressed();
        return true;
    }

    @Override
    public void onBackPressed() {
        finishWithError("Login cancelled by user");
    }

    @Override
    protected void onDestroy() {
        finished = true;
        if (webView != null) {
            webView.stopLoading();
            webView.destroy();
            webView = null;
        }
        if (executor != null) executor.shutdownNow();
        super.onDestroy();
    }
}

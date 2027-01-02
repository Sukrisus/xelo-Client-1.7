package com.origin.launcher.discord;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.IOException;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.security.SecureRandom;
import java.util.Base64;
import java.util.UUID;

import okhttp3.FormBody;
import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.ResponseBody;

/** Optional legacy Discord account-linking helpers; Rich Presence no longer requires them. */
public final class DiscordOAuth {
    public static final String APPLICATION_ID = "1403634750559752296";
    // Temporary hosted callback. Register this exact URI in Discord's OAuth2 settings.
    public static final String REDIRECT_URI = "https://xelo-client.github.io/discord-callback.html";
    public static final String AUTHORIZE_URL = "https://discord.com/oauth2/authorize";
    public static final String TOKEN_URL = "https://discord.com/api/oauth2/token";
    public static final String USERS_ME_URL = "https://discord.com/api/users/@me";
    public static final String USER_AGENT = "XeloClient/1.0";
    public static final String SCOPE = "openid sdk.social_layer_presence";

    private DiscordOAuth() {}

    public static String newState() {
        return UUID.randomUUID().toString();
    }

    public static String generateCodeVerifier() {
        byte[] bytes = new byte[32];
        new SecureRandom().nextBytes(bytes);
        return Base64.getUrlEncoder().withoutPadding().encodeToString(bytes);
    }

    public static String codeChallenge(String verifier) {
        try {
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            byte[] hashed = digest.digest(verifier.getBytes(StandardCharsets.US_ASCII));
            return Base64.getUrlEncoder().withoutPadding().encodeToString(hashed);
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException("SHA-256 is unavailable", e);
        }
    }

    public static String buildAuthorizeUrl(String clientId, String redirectUri,
                                           String challenge, String state) {
        return AUTHORIZE_URL
                + "?client_id=" + encode(clientId)
                + "&redirect_uri=" + encode(redirectUri)
                + "&response_type=code"
                + "&scope=" + encode(SCOPE)
                + "&code_challenge=" + encode(challenge)
                + "&code_challenge_method=S256"
                + "&state=" + encode(state);
    }

    public static Tokens exchangeCode(OkHttpClient client, String clientId, String redirectUri,
                                      String code, String codeVerifier) throws IOException {
        FormBody body = new FormBody.Builder()
                .add("client_id", clientId)
                .add("grant_type", "authorization_code")
                .add("code", code)
                .add("code_verifier", codeVerifier)
                .add("redirect_uri", redirectUri)
                .build();
        return postToken(client, body);
    }

    public static Tokens refreshToken(OkHttpClient client, String clientId,
                                      String refreshToken) throws IOException {
        FormBody body = new FormBody.Builder()
                .add("client_id", clientId)
                .add("grant_type", "refresh_token")
                .add("refresh_token", refreshToken)
                .build();
        return postToken(client, body);
    }

    public static User fetchUser(OkHttpClient client, Tokens tokens) throws IOException {
        Request request = new Request.Builder()
                .url(USERS_ME_URL)
                .header("Authorization", tokens.bearerToken())
                .header("User-Agent", USER_AGENT)
                .build();
        try (Response response = client.newCall(request).execute()) {
            String body = responseBody(response);
            if (!response.isSuccessful()) {
                throw new IOException("Discord user request failed: " + response.code());
            }
            try {
                JSONObject json = new JSONObject(body);
                String id = json.getString("id");
                String username = json.optString("username", "");
                String globalName = json.optString("global_name", "");
                if (!globalName.isEmpty()) username = globalName;
                String discriminator = json.optString("discriminator", "0");
                String avatarHash = json.optString("avatar", "");
                String avatar = avatarHash.isEmpty() ? "" :
                        "https://cdn.discordapp.com/avatars/" + id + "/" + avatarHash + ".png";
                return new User(id, username, discriminator, avatar);
            } catch (JSONException e) {
                throw new IOException("Malformed Discord user response", e);
            }
        }
    }

    private static Tokens postToken(OkHttpClient client, FormBody body) throws IOException {
        Request request = new Request.Builder()
                .url(TOKEN_URL)
                .header("User-Agent", USER_AGENT)
                .post(body)
                .build();
        try (Response response = client.newCall(request).execute()) {
            String text = responseBody(response);
            if (!response.isSuccessful()) {
                throw new IOException("Discord token request failed: " + response.code());
            }
            try {
                JSONObject json = new JSONObject(text);
                String accessToken = json.getString("access_token");
                String refreshToken = json.optString("refresh_token", "");
                if (accessToken.isEmpty()) throw new IOException("Missing Discord access token");
                long expiresIn = json.optLong("expires_in", 604800L);
                String tokenType = json.optString("token_type", "Bearer");
                return new Tokens(accessToken, refreshToken, tokenType, expiresIn,
                        System.currentTimeMillis());
            } catch (JSONException e) {
                throw new IOException("Malformed Discord token response", e);
            }
        }
    }

    private static String responseBody(Response response) throws IOException {
        ResponseBody body = response.body();
        return body == null ? "" : body.string();
    }

    private static String encode(String value) {
        try {
            return URLEncoder.encode(value, StandardCharsets.UTF_8.name());
        } catch (Exception e) {
            throw new IllegalStateException("UTF-8 is unavailable", e);
        }
    }

    public static final class Tokens {
        public final String accessToken;
        public final String refreshToken;
        public final String tokenType;
        public final long expiresIn;
        public final long obtainedAt;

        Tokens(String accessToken, String refreshToken, String tokenType,
               long expiresIn, long obtainedAt) {
            this.accessToken = accessToken;
            this.refreshToken = refreshToken;
            this.tokenType = tokenType;
            this.expiresIn = expiresIn;
            this.obtainedAt = obtainedAt;
        }

        public String bearerToken() {
            String type = tokenType == null || tokenType.isEmpty() ? "Bearer" : tokenType;
            return type + " " + accessToken;
        }

        public boolean isExpired() {
            return obtainedAt > 0 && System.currentTimeMillis()
                    >= obtainedAt + expiresIn * 1000L - 60000L;
        }
    }

    public static final class User {
        public final String id;
        public final String username;
        public final String discriminator;
        public final String avatar;

        User(String id, String username, String discriminator, String avatar) {
            this.id = id;
            this.username = username;
            this.discriminator = discriminator;
            this.avatar = avatar;
        }
    }
}

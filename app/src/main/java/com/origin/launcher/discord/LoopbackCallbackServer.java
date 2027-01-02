package com.origin.launcher.discord;

import android.util.Log;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URI;
import java.net.URLDecoder;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Map;

/** Receives the OAuth redirect on a loopback-only ephemeral port. */
public final class LoopbackCallbackServer {
    public interface Callback {
        void onResult(String state, String code, String error, String errorDescription);
    }

    private static final String TAG = "DiscordOAuthCallback";
    private volatile ServerSocket serverSocket;
    private volatile Callback callback;
    private Thread acceptThread;

    public void start(Callback callback) throws IOException {
        this.callback = callback;
        serverSocket = new ServerSocket(0, 8, InetAddress.getByName("127.0.0.1"));
        acceptThread = new Thread(this::acceptLoop, TAG);
        acceptThread.setDaemon(true);
        acceptThread.start();
    }

    public String getRedirectUri() {
        ServerSocket socket = serverSocket;
        if (socket == null) throw new IllegalStateException("Callback server not started");
        return "http://127.0.0.1:" + socket.getLocalPort() + "/callback";
    }

    public void stop() {
        ServerSocket socket = serverSocket;
        serverSocket = null;
        callback = null;
        if (socket != null) {
            try {
                socket.close();
            } catch (IOException e) {
                Log.w(TAG, "Unable to close OAuth callback server", e);
            }
        }
    }

    private void acceptLoop() {
        while (true) {
            ServerSocket socket = serverSocket;
            if (socket == null || socket.isClosed()) return;
            try {
                handleConnection(socket.accept());
            } catch (IOException e) {
                ServerSocket current = serverSocket;
                if (current == null || current.isClosed()) return;
            }
        }
    }

    private void handleConnection(Socket socket) {
        String state = null;
        String code = null;
        String error = null;
        String errorDescription = null;
        boolean callbackHit = false;
        try (socket) {
            socket.setSoTimeout(10000);
            BufferedReader reader = new BufferedReader(new InputStreamReader(
                    socket.getInputStream(), StandardCharsets.US_ASCII));
            String requestLine = reader.readLine();
            if (requestLine == null || !requestLine.startsWith("GET ")) {
                respond(socket, "HTTP/1.1 400 Bad Request", "Bad request");
                return;
            }
            String target = requestLine.substring(4, requestLine.indexOf(' ', 4) > 4
                    ? requestLine.indexOf(' ', 4) : requestLine.length());
            URI uri = URI.create("http://localhost" + target.trim());
            if (!"/callback".equals(uri.getPath())) {
                respond(socket, "HTTP/1.1 404 Not Found", "Not found");
                return;
            }
            Map<String, String> params = parseQuery(uri.getRawQuery());
            state = params.get("state");
            code = params.get("code");
            error = params.get("error");
            errorDescription = params.get("error_description");
            callbackHit = true;
            if (error == null && code != null) {
                respond(socket, "HTTP/1.1 200 OK",
                        "Discord linked. You can close this tab and return to Xelo.");
            } else {
                respond(socket, "HTTP/1.1 400 Bad Request",
                        "Discord login failed. Return to Xelo and try again.");
            }
        } catch (Exception e) {
            Log.w(TAG, "OAuth callback connection failed", e);
            return;
        }
        if (callbackHit) {
            Callback cb = callback;
            if (cb != null) cb.onResult(state, code, error, errorDescription);
        }
    }

    private static Map<String, String> parseQuery(String rawQuery) {
        Map<String, String> params = new HashMap<>();
        if (rawQuery == null) return params;
        for (String pair : rawQuery.split("&")) {
            int equals = pair.indexOf('=');
            if (equals < 0) continue;
            try {
                params.put(URLDecoder.decode(pair.substring(0, equals), StandardCharsets.UTF_8),
                        URLDecoder.decode(pair.substring(equals + 1), StandardCharsets.UTF_8));
            } catch (IllegalArgumentException ignored) {
                // Ignore malformed parameters; state validation will reject the callback.
            }
        }
        return params;
    }

    private static void respond(Socket socket, String statusLine, String message) throws IOException {
        byte[] body = message.getBytes(StandardCharsets.UTF_8);
        OutputStream out = socket.getOutputStream();
        out.write((statusLine + "\r\n"
                + "Content-Type: text/plain; charset=utf-8\r\n"
                + "Content-Length: " + body.length + "\r\n"
                + "Connection: close\r\n\r\n").getBytes(StandardCharsets.US_ASCII));
        out.write(body);
        out.flush();
    }
}

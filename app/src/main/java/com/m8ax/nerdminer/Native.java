package com.m8ax.nerdminer;

import java.io.BufferedReader;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

public class Native {
    // Si la libreria no carga en un movil raro, la app abre igual y avisa,
    // no revienta al arrancar.
    private static final boolean CARGADA;
    static {
        boolean ok = false;
        try { System.loadLibrary("m8axminer"); ok = true; }
        catch (Throwable ignored) {}
        CARGADA = ok;
    }
    public static boolean ok() { return CARGADA; }
    public static native void initAssets(byte[] images, byte[] font);
    public static native void start(String dir);
    public static native void setMac4(String mac4);
    // Pitido Pendiente Empaquetado Freq<<16|Ms, 0 Si No Hay.
    public static native int pitido();
    public static native void stop();
    public static native boolean running();
    // Pausa Por Calor, La Del Servicio. La De Parar A Mano Va Aparte,
    // Que Si No Al Enfriarse Reanudaba Solo Aunque Yo Lo Hubiera Parado.
    public static native void setPaused(boolean p);
    public static native void setUserPaused(boolean p);
    public static native boolean userPaused();
    public static native void touch(int x, int y);
    // Enlace De La Noticia Pinchada En La Pantalla De Noticias, O ""
    public static native String newsLink(int x, int y);
    public static native void next(int d);
    public static native void setAuto(boolean on);
    public static native void tickAuto();
    public static native boolean auto();
    public static native int screen();
    public static native String screenName(int i);
    public static native void goScreen(int i);
    public static native String stats();
    // True Si El Frame Cambio Y Hay Que Repintarlo. Si Es El Mismo De
    // Antes, False Y No Se Toca Nada: Esa CPU Mina.
    public static native boolean render(android.graphics.Bitmap bmp, int w, int h);
    // True En Pantallas Quietas ( Reloj, Precio... ): A 15 fps Se Ven
    // Igual. Las Que Se Mueven Van A 60, Con El Vsync Del Panel.
    public static native boolean quieta();
    // Fija El Hilo Que Llama Al Nucleo Mas Pequeno, El Que El Minero
    // Deja Libre, Para No Robarle Un Nucleo Grande.
    public static native void fijaDibujo();

    // HTTPS Para Precios, Clima, Noticias Y Telegram, Que En Nativo No Hay TLS
    public static String http(String host, String path, boolean https, String postBody) {
        HttpURLConnection c = null;
        try {
            URL u = new URL((https ? "https://" : "http://") + host + path);
            c = (HttpURLConnection) u.openConnection();
            c.setConnectTimeout(5000);
            c.setReadTimeout(8000);
            c.setRequestProperty("User-Agent", "M8AX-NerdMiner-Android/1.0");
            if (postBody != null && !postBody.isEmpty()) {
                c.setRequestMethod("POST");
                c.setDoOutput(true);
                c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded");
                try (OutputStream os = c.getOutputStream()) {
                    os.write(postBody.getBytes(StandardCharsets.UTF_8));
                }
            }
            int code = c.getResponseCode();
            InputStream in = code >= 200 && code < 300 ? c.getInputStream() : c.getErrorStream();
            if (in == null) return "";
            StringBuilder sb = new StringBuilder();
            try (BufferedReader r = new BufferedReader(new InputStreamReader(in, StandardCharsets.UTF_8))) {
                char[] buf = new char[8192];
                int n;
                while ((n = r.read(buf)) > 0) {
                    sb.append(buf, 0, n);
                    if (sb.length() > 2 * 1024 * 1024) break;
                }
            }
            return sb.toString();
        } catch (Exception e) {
            return "";
        } finally {
            if (c != null) c.disconnect();
        }
    }
}
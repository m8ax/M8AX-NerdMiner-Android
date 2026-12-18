package com.m8ax.nerdminer;

import android.Manifest;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Environment;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.InputStream;
import java.io.OutputStream;

public class Prefs {
    public static SharedPreferences sp(Context c) {
        return c.getSharedPreferences("m8ax", Context.MODE_PRIVATE);
    }
    public static String wallet(Context c) {
        try {
            String w = sp(c).getString("wallet", "");
            return w == null ? "" : w;
        } catch (Throwable t) { return ""; }
    }
    public static boolean autostart(Context c) {
        try { return sp(c).getBoolean("autostart", true); }
        catch (Throwable t) { return false; }
    }
    // Parar Si La Bateria Pasa De Estos Grados. Minimo 46,
    // Recomendado 50, 0 = Nunca. Menos De 46 Se Queda En 46,
    // Porque Reactiva Al Bajar De 45 Y Si No No Arrancaria
    // Nunca. Pausa 30 Minutos Como Minimo Y Hasta Bajar De
    // 45, Las Dos Cosas, Y Luego Sigue Solo.
    public static int tempParar(Context c) {
        int v = ent(sp(c), "tempParar", 50);
        if (v == 0) return 0;
        return Math.max(46, Math.min(90, v));
    }
    private static String txt(SharedPreferences p, String k, String def) {
        try {
            String s = p.getString(k, def);
            return s == null ? def : s;
        } catch (Throwable t) { return def; }
    }
    private static int ent(SharedPreferences p, String k, int def) {
        try { return p.getInt(k, def); } catch (Throwable t) { return def; }
    }
    private static boolean bol(SharedPreferences p, String k, boolean def) {
        try { return p.getBoolean(k, def); } catch (Throwable t) { return def; }
    }

    // Todo En SdCard/M8AX-NerdMiner, Visible Sin Root Como En Mis
    // Placas: config.ini, M8AX-Minero.Log, Telegram Y Subidas Web.
    // Android 11+ Pide El Permiso De Todos Los Ficheros Para Una
    // Carpeta Publica Propia; En 8-10 Vale WRITE_EXTERNAL_STORAGE.
    // Sin Permiso No Reviento: Uso La Carpeta De La App Y Cuando
    // Des El Permiso Se Mueve Todo Solo A La SdCard.
    public static File carpetaPublica() {
        try {
            File raiz = Environment.getExternalStorageDirectory();
            if (raiz != null) return new File(raiz, "M8AX-NerdMiner");
        } catch (Throwable ignored) {}
        return new File("/sdcard/M8AX-NerdMiner");
    }
    public static boolean tienePermisoCarpeta(Context c) {
        try {
            if (Build.VERSION.SDK_INT >= 30)
                return Environment.isExternalStorageManager();
            return c.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)
                    == PackageManager.PERMISSION_GRANTED;
        } catch (Throwable t) { return false; }
    }
    public static File carpeta(Context c) {
        try {
            if (tienePermisoCarpeta(c)) {
                File pub = carpetaPublica();
                if ((pub.isDirectory() || pub.mkdirs()) && pub.canWrite())
                    return pub;
            }
        } catch (Throwable ignored) {}
        // Sin Permiso De Todos Los Ficheros: La Carpeta Externa De
        // La App, Que No Pide Permiso En Ningun Android ( Scoped
        // Storage Desde El 11, Y En El 17 Sera Igual O Mas Cerrado )
        // Y Se Ve En Android/data/com.m8ax.nerdminer/files. Las
        // Subidas De La Web Funcionan Igual Ahi. Si Ni Eso, La
        // Interna De Siempre.
        try {
            File ext = c.getExternalFilesDir(null);
            if (ext != null && (ext.isDirectory() || ext.mkdirs())
                    && ext.canWrite())
                return ext;
        } catch (Throwable ignored) {}
        try { return c.getFilesDir(); } catch (Throwable t) { return null; }
    }
    private static void copiaSiFalta(File de, File a) {
        try {
            if (de == null || a == null || !de.exists() || a.exists()) return;
            if (de.isDirectory()) {
                a.mkdirs();
                File[] hijos = de.listFiles();
                if (hijos != null)
                    for (File h : hijos) copiaSiFalta(h, new File(a, h.getName()));
                return;
            }
            File padre = a.getParentFile();
            if (padre != null) padre.mkdirs();
            try (InputStream in = new FileInputStream(de);
                 OutputStream out = new FileOutputStream(a)) {
                byte[] buf = new byte[65536];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            }
        } catch (Throwable ignored) {}
    }
    // La Carpeta Que Toca, Con Lo Viejo De La Carpeta De La App
    // Copiado Si La Publica Aun No Lo Tiene. Nada Se Borra.
    public static File preparaCarpeta(Context c) {
        File dir = carpeta(c);
        try {
            File interna = c.getFilesDir();
            if (dir != null && interna != null
                    && !dir.getAbsolutePath().equals(interna.getAbsolutePath())) {
                copiaSiFalta(new File(interna, "config.ini"),
                        new File(dir, "config.ini"));
                copiaSiFalta(new File(interna, "M8AX-Minero.Log"),
                        new File(dir, "M8AX-Minero.Log"));
                copiaSiFalta(new File(interna, "-M8AX-NerdMinerV2-PG-M8AX-Logs"),
                        new File(dir, "-M8AX-NerdMinerV2-PG-M8AX-Logs"));
                File ext = null;
                try { ext = c.getExternalFilesDir(null); }
                catch (Throwable ignored) {}
                if (ext != null
                        && !dir.getAbsolutePath().equals(ext.getAbsolutePath())) {
                    copiaSiFalta(new File(ext, "config.ini"),
                            new File(dir, "config.ini"));
                    copiaSiFalta(new File(ext, "M8AX-Minero.Log"),
                            new File(dir, "M8AX-Minero.Log"));
                    copiaSiFalta(new File(ext, "-M8AX-NerdMinerV2-PG-M8AX-Logs"),
                            new File(dir, "-M8AX-NerdMinerV2-PG-M8AX-Logs"));
                    copiaSiFalta(new File(ext, "Uploads"),
                            new File(dir, "Uploads"));
                }
            }
        } catch (Throwable ignored) {}
        return dir;
    }

    // Antes De Mirar Si Hay Wallet Importo El config.ini Que Ya
    // Este En SdCard/M8AX-NerdMiner. Si Borras Los Datos De La App
    // Las Preferencias Quedan Vacias, Pero Tu Fichero Sigue Ahi:
    // Sin Esto La App Te Pedia Los Datos Otra Vez Y Nunca Llegaba
    // A Arrancar El Servicio, Que Era Quien Importaba El Fichero.
    // Sin Permiso De Carpeta No Puedo Leer La Publica, Asi Que
    // Miro Tambien La Carpeta De La App Por Si El Bueno Esta Ahi.
    public static void importaConfig(Context c) {
        try {
            File dir = carpeta(c);
            if (dir != null && new File(dir, "config.ini").isFile()) {
                importaConfigSiEditado(c, dir);
                return;
            }
            File ext = null;
            try { ext = c.getExternalFilesDir(null); }
            catch (Throwable ignored) {}
            if (ext != null && new File(ext, "config.ini").isFile()) {
                importaConfigSiEditado(c, ext);
                return;
            }
            File interna = c.getFilesDir();
            if (interna != null
                    && new File(interna, "config.ini").isFile())
                importaConfigSiEditado(c, interna);
        } catch (Throwable ignored) {}
    }

    // Si Editas El config.ini A Mano En La SdCard, Manda El Fichero:
    // Lo Importo A La Config De La App Y No Te Lo Piso Al Arrancar.
    private static void importaConfigSiEditado(Context c, File dir) {
        try {
            File f = new File(dir, "config.ini");
            if (!f.isFile()) return;
            SharedPreferences p = sp(c);
            long visto = p.getLong("configVisto", 0);
            // Sin Wallet En Preferencias Importo Aunque El Fichero
            // Sea Viejo: Es Lo Que Pasa Al Borrar Los Datos De La
            // App, Que El config.ini De La SdCard Es De Antes. Y Si
            // El Fichero Es De Otra Carpeta Que El Ultimo Visto
            // Tambien, Que Al Dar El Permiso Manda El De La SdCard.
            boolean otraCarpeta = !f.getAbsolutePath().equals(
                    txt(p, "configRuta", ""));
            if (f.lastModified() <= visto && !otraCarpeta
                    && !wallet(c).isEmpty()) return;
            SharedPreferences.Editor e = p.edit();
            try (BufferedReader r = new BufferedReader(new FileReader(f))) {
                String linea;
                while ((linea = r.readLine()) != null) {
                    // BOM Del Bloc De Notas De Windows Al Principio,
                    // Como En Mi Codigo Nativo: Sin Quitarlo La
                    // Primera Clave No Casaba.
                    if (linea.startsWith("\uFEFF"))
                        linea = linea.substring(1);
                    String limpia = linea.trim();
                    if (limpia.isEmpty() || limpia.startsWith(";")
                            || limpia.startsWith("#")
                            || limpia.startsWith("[")) continue;
                    int eq = linea.indexOf('=');
                    if (eq < 0) continue;
                    String k = linea.substring(0, eq).trim()
                            .toLowerCase(java.util.Locale.ROOT);
                    String v = linea.substring(eq + 1);
                    // Comentario Solo Si El ; O El # Va Tras Un
                    // Espacio, Igual Que En Mi Codigo Nativo.
                    for (int i = 1; i < v.length(); i++) {
                        char ch = v.charAt(i);
                        if ((ch == ';' || ch == '#')
                                && (v.charAt(i - 1) == ' '
                                    || v.charAt(i - 1) == '\t')) {
                            v = v.substring(0, i);
                            break;
                        }
                    }
                    v = v.trim();
                    switch (k) {
                        case "pool": e.putString("pool", v); break;
                        case "puerto":
                        case "port":
                            e.putInt("port", entero(v, 3333)); break;
                        case "wallet":
                            e.putString("wallet",
                                    v.contains("EJEMPLO") ? "" : v);
                            break;
                        case "worker":
                            e.putString("worker",
                                    v.isEmpty() ? "M8AX-Android" : v);
                            break;
                        case "threads":
                        case "hilos":
                            e.putInt("threads", entero(v, 0)); break;
                        case "pantalla_automatica":
                            e.putBoolean("autoScreen", entero(v, 0) != 0); break;
                        case "horario":
                            e.putInt("horario",
                                    Math.max(1, Math.min(3, entero(v, 1)))); break;
                        case "token": e.putString("tgToken", v); break;
                        case "chat_id": e.putString("tgChat", v); break;
                        case "cada_minutos":
                            e.putInt("tgMinutes",
                                    Math.max(5, Math.min(1440, entero(v, 120))));
                            break;
                        case "sonido":
                        case "sound":
                            e.putBoolean("sonido", entero(v, 1) != 0); break;
                        case "puerto_web":
                        case "web_port":
                        case "webport":
                            e.putInt("webPort", entero(v, 8080)); break;
                        case "usuario_web":
                            e.putString("webUser", v); break;
                        case "clave_web":
                            e.putString("webPass", v); break;
                        case "parar_temperatura_bateria": {
                            int tp = entero(v, 50);
                            e.putInt("tempParar", tp == 0 ? 0
                                    : Math.max(46, Math.min(90, tp)));
                            break;
                        }
                        default: break;
                    }
                }
            }
            e.putLong("configVisto", f.lastModified());
            e.putString("configRuta", f.getAbsolutePath());
            // Grabado Del Todo Antes De Decidir El Arranque, Que Si
            // El Proceso Muere Justo Ahi No Se Pierda La Importacion.
            e.commit();
        } catch (Throwable ignored) {}
    }
    private static int entero(String v, int def) {
        try { return Integer.parseInt(v.trim()); }
        catch (Throwable t) { return def; }
    }

    // El config.ini De Siempre, En SdCard/M8AX-NerdMiner. El Nativo
    // Lo Lee Tal Cual. Solo Lo Reescribo Al Guardar En Config O Si
    // No Existe: Editado A Mano, Manda El Fichero.
    public static void writeConfig(Context c) { writeConfig(c, false); }
    public static void writeConfig(Context c, boolean forzar) {
        File dir = preparaCarpeta(c);
        if (dir == null) return;
        if (!forzar) importaConfigSiEditado(c, dir);
        File destino = new File(dir, "config.ini");
        if (!forzar && destino.isFile()) return;
        SharedPreferences p = sp(c);
        String wallet = txt(p, "wallet", "");
        if (wallet.isEmpty()) wallet = "bc1qEJEMPLO_CAMBIA_ESTA_WALLET_EN_CONFIG_INI";
        String s = "; M8AX NerdMiner Android - Configuracion\n"
            + "; Todo Se Guarda En SdCard/M8AX-NerdMiner\n"
            + "[minero]\n"
            + "pool = " + txt(p, "pool", "solobtc.nmminer.com")
            + "   ; Servidor De La Pool Stratum\n"
            + "puerto = " + ent(p, "port", 3333)
            + "   ; Puerto De La Pool, Por Defecto 3333\n"
            + "wallet = " + wallet
            + "   ; Tu Direccion Bitcoin, Si Dejas La De Ejemplo Minas Para Otro\n"
            + "worker = " + txt(p, "worker", "M8AX-Android")
            + "   ; Nombre De Este Movil En La Pool Y En Telegram\n"
            + "password = x\n"
            + "; Hilos: 0 = Automatico, Deja 1 Nucleo Libre Para El Movil.\n"
            + "; -1 = Todos Los Nucleos. Un Numero Positivo = Usa\n"
            + "; Exactamente Esos Hilos, Por Ejemplo 4 = 4 Hilos\n"
            + "; ( Maximo 256 ). Otro Negativo Se Trata Como 0.\n"
            + "threads = " + ent(p, "threads", 0) + "\n"
            + "motor = auto   ; Auto Elige El Mejor Motor De Tu Movil\n"
            + "sonido = " + (bol(p, "sonido", true) ? 1 : 0)
            + "                ; Pitidos Hora, Media Y Bloque\n"
            + "pantalla_automatica = " + (bol(p, "autoScreen", false) ? 1 : 0)
            + "   ; 1 = Cambia Solo De Pantalla Cada 60 Segundos\n"
            + "horario = " + ent(p, "horario", 1)
            + "               ; 1 = Todo El Tiempo, 2 = Dia 8h-20h, 3 = Noche 20h-8h\n"
            + "; Parar Si La Bateria Pasa De Estos Grados: Minimo 46,\n"
            + "; Recomendado 50, 0 = Nunca Para Por Calor. Si Pones\n"
            + "; Menos De 46 Se Queda En 46, Porque Reactiva Al Bajar\n"
            + "; De 45. Pausa 30 Minutos Como Minimo Y Hasta Bajar De\n"
            + "; 45, Las Dos Cosas, Y Luego Sigue Solo.\n"
            + "parar_temperatura_bateria = " + tempParar(c) + "\n"
            + "\n[telegram]\n"
            + "; Opcional: Token De Tu Bot De @BotFather Y Tu Chat Id.\n"
            + "; Sin Los Dos No Manda Nada.\n"
            + "token = " + txt(p, "tgToken", "") + "\n"
            + "chat_id = " + txt(p, "tgChat", "") + "\n"
            + "cada_minutos = " + ent(p, "tgMinutes", 120)
            + "   ; Cada Cuanto Manda El Telegram, De 5 A 1440\n"
            + "\n[web]\n"
            + "puerto_web = " + ent(p, "webPort", 8080)
            + "   ; 8080 Por Defecto, 0 = Sin Servidor Web\n"
            + "usuario_web = " + txt(p, "webUser", "")
            + "   ; Opcional, Vacio = Sin Clave, Solo Red Local\n"
            + "clave_web = " + txt(p, "webPass", "") + "\n";
        try {
            try (FileWriter w = new FileWriter(destino)) {
                w.write(s);
            }
            p.edit().putLong("configVisto", destino.lastModified())
                    .putString("configRuta", destino.getAbsolutePath())
                    .apply();
        } catch (Throwable ignored) {}
    }

    // Ultimos 4 Hex De La MAC Real Del Movil, Como En El PC Y En Mi
    // Firmware Para El Titulo Del Telegram. Sin Root Android Solo
    // Da La Aleatoria De Cada Red Wifi, Y Esa No La Quiero: Si La
    // De Fabrica No Sale, Devuelvo Vacio, Nada Inventado.
    public static String mac4(Context c) {
        String h = macHex(c);
        return h.isEmpty() ? "" : h.substring(8);
    }
    // La MAC Entera Con Dos Puntos, Para La Pagina De Mensaje.
    public static String mac(Context c) {
        String h = macHex(c);
        if (h.isEmpty()) return "";
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < 12; i += 2) {
            if (i > 0) sb.append(':');
            sb.append(h, i, i + 2);
        }
        return sb.toString();
    }
    private static String macHex(Context c) {
        String m = macHexBusca(c);
        if (!m.isEmpty()) {
            // La Guardo: Si Un Dia Android La Oculta, No Se Pierde.
            try { sp(c).edit().putString("macGuardada", m).apply(); }
            catch (Throwable ignored) {}
            return m;
        }
        // La Guardada De Antes Puede Ser La Aleatoria: La Reviso
        // Igual Y Si Lo Es La Borro, Que No Vuelva A Salir.
        try {
            String g = limpiaMac(sp(c).getString("macGuardada", ""));
            if (g.isEmpty())
                sp(c).edit().remove("macGuardada").apply();
            return g;
        } catch (Throwable ignored) { return ""; }
    }
    private static String macHexBusca(Context c) {
        try {
            android.net.wifi.WifiManager wm = (android.net.wifi.WifiManager)
                    c.getApplicationContext()
                            .getSystemService(Context.WIFI_SERVICE);
            if (wm != null && wm.getConnectionInfo() != null) {
                String m = limpiaMac(wm.getConnectionInfo().getMacAddress());
                if (!m.isEmpty()) return m;
            }
        } catch (Throwable ignored) {}
        try {
            java.util.List<java.net.NetworkInterface> lista =
                    java.util.Collections.list(
                            java.net.NetworkInterface.getNetworkInterfaces());
            // Solo wlan0, Que Es La Del Wifi Como En Mi Firmware:
            // La De Otra Interfaz No Es La MAC Del Movil.
            for (java.net.NetworkInterface ni : lista) {
                try {
                    if (!"wlan0".equals(ni.getName())) continue;
                    byte[] hw = ni.getHardwareAddress();
                    if (hw == null || hw.length < 6) continue;
                    StringBuilder sb = new StringBuilder();
                    for (byte b : hw)
                        sb.append(String.format("%02X", b & 0xFF));
                    String m = limpiaMac(sb.toString());
                    if (!m.isEmpty()) return m;
                } catch (Throwable ignored) {}
            }
        } catch (Throwable ignored) {}
        for (String ruta : new String[]{"/sys/class/net/wlan0/address"}) {
            try (BufferedReader r = new BufferedReader(new FileReader(ruta))) {
                String m = limpiaMac(r.readLine());
                if (!m.isEmpty()) return m;
            } catch (Throwable ignored) {}
        }
        return "";
    }
    private static String limpiaMac(String mac) {
        if (mac == null) return "";
        String h = mac.replaceAll("[^0-9A-Fa-f]", "").toUpperCase();
        if (h.length() < 12) return "";
        h = h.substring(h.length() - 12);
        if (h.equals("000000000000")) return "";
        // La Aleatoria De Cada Red Wifi Lleva El Bit Local Puesto
        // En El Primer Byte. Esa No Es La De Fabrica: Fuera.
        if ((Integer.parseInt(h.substring(0, 2), 16) & 0x03) != 0)
            return "";
        return h;
    }
    public static byte[] asset(Context c, String name) {
        try (java.io.InputStream in = c.getAssets().open(name)) {
            java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            return out.toByteArray();
        } catch (Throwable e) { return new byte[0]; }
    }
    public static void initNative(Context c) {
        if (c == null || !Native.ok()) return;
        try { Native.initAssets(asset(c, "m8ax_images.bin"), asset(c, "font.ttf")); }
        catch (Throwable ignored) {}
    }
}
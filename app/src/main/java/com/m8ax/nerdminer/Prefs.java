package com.m8ax.nerdminer;

import android.Manifest;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Environment;
import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

public class Prefs {
    // Importar Y Escribir El config.ini A La Vez Desde La App Y El
    // Servicio Es Como Se Pisa Uno A Otro: De Uno En Uno.
    private static final Object CONFIG_LOCK = new Object();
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
    // Miro El Contenido, No Solo La Fecha: Un Fichero Copiado Con
    // Fecha Vieja, O Editado Sin Cambiar El Tamano, Tambien Entra.
    // Y El Que Yo Mismo Acabo De Escribir No Se Reimporta, Que Eso
    // Pisaba Lo Que Acabas De Guardar En La App.
    private static void importaConfigSiEditado(Context c, File dir) {
        synchronized (CONFIG_LOCK) {
        try {
            File f = new File(dir, "config.ini");
            if (!f.isFile()) return;
            SharedPreferences p = sp(c);
            // Guardado En Config Aun Sin Escribir Al Fichero: Manda
            // Lo De La App Hasta Que El Servicio Lo Escriba.
            if (bol(p, "configDesdeUi", false)) return;
            byte[] bytes = leeBytes(f);
            if (bytes == null) return;
            String hash = hashHex(bytes);
            boolean mismaRuta = f.getAbsolutePath().equals(
                    txt(p, "configRuta", ""));
            if (mismaRuta && hash.equals(txt(p, "configHash", "")))
                return;
            SharedPreferences.Editor e = p.edit();
            // Lo Que No Este En El Fichero Vuelve A Su Valor De
            // Siempre, Igual Que Cuando Lo Lee El Nativo: Si Borras
            // Una Linea A Mano, No Resucita Al Guardar Desde La App.
            // El Sonido De Siempre En Android Es 0, Como Pone El
            // config.ini Que Genera El Nativo.
            e.putString("pool", "solobtc.nmminer.com");
            e.putInt("port", 3333);
            e.putString("wallet", "");
            e.putString("worker", "M8AX-Android");
            e.putString("password", "x");
            e.putInt("threads", 0);
            e.putString("motor", "auto");
            e.putBoolean("sonido", false);
            e.putBoolean("autoScreen", false);
            e.putInt("horario", 1);
            e.putInt("tempParar", 50);
            e.putString("tgToken", "");
            e.putString("tgChat", "");
            e.putInt("tgMinutes", 120);
            e.putInt("webPort", 8080);
            e.putString("webUser", "");
            e.putString("webPass", "");
            e.putString("latitud", "");
            e.putString("longitud", "");
            e.putString("ciudad", "");
            String texto = new String(bytes, StandardCharsets.UTF_8);
            for (String linea : texto.split("\n", -1)) {
                // BOM Del Bloc De Notas De Windows Al Principio,
                // Como En Mi Codigo Nativo: Sin Quitarlo La
                // Primera Clave No Casaba.
                if (linea.startsWith("\uFEFF"))
                    linea = linea.substring(1);
                if (linea.endsWith("\r"))
                    linea = linea.substring(0, linea.length() - 1);
                String limpia = linea.trim();
                if (limpia.isEmpty() || limpia.startsWith(";")
                        || limpia.startsWith("#")
                        || limpia.startsWith("[")) continue;
                int eq = linea.indexOf('=');
                if (eq < 0) continue;
                String k = linea.substring(0, eq).trim()
                        .toLowerCase(Locale.ROOT);
                String v = valorSinComentario(linea.substring(eq + 1));
                switch (k) {
                    case "pool": e.putString("pool", v); break;
                    case "puerto":
                    case "port": {
                        int puerto = enteroNativo(v);
                        e.putInt("port", puerto <= 0 || puerto > 65535
                                ? 3333 : puerto);
                        break;
                    }
                    case "wallet":
                        e.putString("wallet",
                                v.contains("EJEMPLO") ? "" : v);
                        break;
                    case "worker":
                        e.putString("worker",
                                v.isEmpty() ? "M8AX-Android" : v);
                        break;
                    // password, motor Y Ciudad No Se Tocan Desde
                    // Config, Pero Los Guardo Igual: Si Un Dia Se
                    // Pierde El Fichero, Al Regenerarlo Siguen Ahi.
                    case "password": e.putString("password", v); break;
                    case "motor":
                    case "engine": e.putString("motor", v); break;
                    case "latitud":
                    case "lat": e.putString("latitud", v); break;
                    case "longitud":
                    case "lon": e.putString("longitud", v); break;
                    case "ciudad": e.putString("ciudad", v); break;
                    case "threads":
                    case "hilos":
                        e.putInt("threads", enteroNativo(v)); break;
                    case "pantalla_automatica":
                        e.putBoolean("autoScreen",
                                enteroNativo(v) != 0); break;
                    case "horario": {
                        int h = enteroNativo(v);
                        e.putInt("horario", h == 2 || h == 3 ? h : 1);
                        break;
                    }
                    case "token": e.putString("tgToken", v); break;
                    case "chat_id": e.putString("tgChat", v); break;
                    case "cada_minutos":
                        e.putInt("tgMinutes", Math.max(5,
                                Math.min(1440, enteroNativo(v))));
                        break;
                    case "sonido":
                    case "sound":
                        e.putBoolean("sonido", enteroNativo(v) != 0);
                        break;
                    case "puerto_web":
                    case "web_port":
                    case "puerto web":
                    case "webport": {
                        int wp = enteroNativo(v);
                        e.putInt("webPort",
                                wp < 0 || wp > 65535 ? 8080 : wp);
                        break;
                    }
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
            e.putLong("configVisto", f.lastModified());
            e.putLong("configSize", bytes.length);
            e.putString("configRuta", f.getAbsolutePath());
            e.putString("configHash", hash);
            // Grabado Del Todo Antes De Decidir El Arranque, Que Si
            // El Proceso Muere Justo Ahi No Se Pierda La Importacion.
            e.commit();
        } catch (Throwable ignored) {}
        }
    }
    // Comentario Solo Si El ; O El # Va Tras Un Espacio, Igual Que
    // En Mi Codigo Nativo: Dentro De Un Token No Es Comentario.
    private static String valorSinComentario(String v) {
        for (int i = 1; i < v.length(); i++) {
            char ch = v.charAt(i);
            if ((ch == ';' || ch == '#')
                    && (v.charAt(i - 1) == ' ' || v.charAt(i - 1) == '\t'))
                return v.substring(0, i).trim();
        }
        return v.trim();
    }
    // Como El atoi Del Nativo: Lee El Numero Del Principio Y Si No
    // Hay Numero Vale 0, No El Valor De Siempre De Cada Clave.
    private static int enteroNativo(String v) {
        try {
            String t = v.trim();
            int i = 0;
            if (i < t.length() && (t.charAt(i) == '-' || t.charAt(i) == '+'))
                i++;
            int desde = i;
            while (i < t.length() && Character.isDigit(t.charAt(i))) i++;
            if (i == desde) return 0;
            return Integer.parseInt(t.substring(0, i));
        } catch (Throwable t) { return 0; }
    }
    private static byte[] leeBytes(File f) {
        try (InputStream in = new FileInputStream(f)) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[16384];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
                // Un config.ini De Verdad No Pesa Esto: Si Pesa Mas
                // No Es Mi Fichero Y No Lo Toco A Ciegas.
                if (out.size() > 2 * 1024 * 1024) return null;
            }
            return out.toByteArray();
        } catch (Throwable t) { return null; }
    }
    private static String hashHex(byte[] bytes) {
        try {
            byte[] h = MessageDigest.getInstance("SHA-256").digest(bytes);
            StringBuilder sb = new StringBuilder();
            for (byte b : h) sb.append(String.format("%02x", b & 0xFF));
            return sb.toString();
        } catch (Throwable t) { return ""; }
    }
    private static int entero(String v, int def) {
        try { return Integer.parseInt(v.trim()); }
        catch (Throwable t) { return def; }
    }

    // El config.ini De Siempre, En SdCard/M8AX-NerdMiner. El Nativo
    // Lo Lee Tal Cual. Solo Lo Reescribo Al Guardar En Config O Si
    // No Existe: Editado A Mano, Manda El Fichero. Y Al Reescribir
    // Solo Toco Las Claves De Config: Tu password, Tu motor, Tu
    // Latitud, Tu Longitud, Tu Ciudad, Tus Comentarios Y Cualquier
    // Clave Que Yo No Conozca Se Quedan Como Estaban.
    public static boolean writeConfig(Context c) {
        return writeConfig(c, false);
    }
    public static boolean writeConfig(Context c, boolean forzar) {
        synchronized (CONFIG_LOCK) {
        try {
            File dir = preparaCarpeta(c);
            if (dir == null) return false;
            File destino = new File(dir, "config.ini");
            if (!forzar) {
                importaConfigSiEditado(c, dir);
                if (destino.isFile()) return true;
            }
            String nuevo;
            if (destino.isFile()) {
                byte[] bytes = leeBytes(destino);
                // Si No Lo Puedo Leer Entero No Lo Piso A Ciegas,
                // Que Ahi Puede Estar Tu Configuracion A Mano.
                if (bytes == null) return false;
                nuevo = bytes.length == 0 ? plantillaConfig(c)
                        : reescribeConservando(
                                new String(bytes, StandardCharsets.UTF_8),
                                valoresApp(c));
            } else {
                nuevo = plantillaConfig(c);
            }
            byte[] salida = nuevo.getBytes(StandardCharsets.UTF_8);
            if (!escribeAtomico(destino, salida)) return false;
            // Apunto Lo Que Acabo De Escribir Para No Reimportarlo
            // Y Pisar Con El Fichero Viejo Lo Guardado En La App.
            sp(c).edit().putLong("configVisto", destino.lastModified())
                    .putLong("configSize", salida.length)
                    .putString("configRuta", destino.getAbsolutePath())
                    .putString("configHash", hashHex(salida))
                    .commit();
            return true;
        } catch (Throwable t) { return false; }
        }
    }
    // Temporal En La Misma Carpeta Y Rename Encima: Si Se Va La
    // Luz A Mitad De Escribir, El config.ini Viejo Sigue Entero.
    static boolean escribeAtomico(File destino, byte[] bytes) {
        File padre = destino.getParentFile();
        File tmp = new File(padre, ".config.ini.tmp");
        try {
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                out.write(bytes);
                out.flush();
                try { out.getFD().sync(); } catch (Throwable ignored) {}
            }
            if (tmp.renameTo(destino)) return true;
            try {
                java.nio.file.Files.move(tmp.toPath(), destino.toPath(),
                        java.nio.file.StandardCopyOption.ATOMIC_MOVE,
                        java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                return true;
            } catch (Throwable ignored) {}
            try { tmp.delete(); } catch (Throwable ignored) {}
            return false;
        } catch (Throwable t) {
            try { tmp.delete(); } catch (Throwable ignored) {}
            return false;
        }
    }
    private static String limpiaValor(String v) {
        if (v == null) return "";
        return v.replace('\r', ' ').replace('\n', ' ').trim();
    }
    // Solo Las Claves Que Se Tocan Desde Config, Con El Nombre Que
    // Llevan En El Fichero. Todo Lo Demas Ni Se Mira.
    private static Map<String, String> valoresApp(Context c) {
        SharedPreferences p = sp(c);
        String wallet = limpiaValor(txt(p, "wallet", ""));
        if (wallet.isEmpty())
            wallet = "bc1qEJEMPLO_CAMBIA_ESTA_WALLET_EN_CONFIG_INI";
        String worker = limpiaValor(txt(p, "worker", "M8AX-Android"));
        if (worker.isEmpty()) worker = "M8AX-Android";
        Map<String, String> m = new LinkedHashMap<>();
        m.put("pool", limpiaValor(txt(p, "pool", "solobtc.nmminer.com")));
        m.put("puerto", "" + ent(p, "port", 3333));
        m.put("wallet", wallet);
        m.put("worker", worker);
        m.put("threads", "" + ent(p, "threads", 0));
        m.put("sonido", bol(p, "sonido", false) ? "1" : "0");
        m.put("pantalla_automatica",
                bol(p, "autoScreen", false) ? "1" : "0");
        m.put("horario", "" + Math.max(1,
                Math.min(3, ent(p, "horario", 1))));
        m.put("parar_temperatura_bateria", "" + tempParar(c));
        m.put("token", limpiaValor(txt(p, "tgToken", "")));
        m.put("chat_id", limpiaValor(txt(p, "tgChat", "")));
        m.put("cada_minutos", "" + Math.max(5,
                Math.min(1440, ent(p, "tgMinutes", 120))));
        m.put("puerto_web", "" + ent(p, "webPort", 8080));
        m.put("usuario_web", limpiaValor(txt(p, "webUser", "")));
        m.put("clave_web", limpiaValor(txt(p, "webPass", "")));
        return m;
    }
    private static String claveCanonica(String k) {
        switch (k) {
            case "pool": return "pool";
            case "puerto":
            case "port": return "puerto";
            case "wallet": return "wallet";
            case "worker": return "worker";
            case "threads":
            case "hilos": return "threads";
            case "sonido":
            case "sound": return "sonido";
            case "pantalla_automatica": return "pantalla_automatica";
            case "horario": return "horario";
            case "parar_temperatura_bateria":
                return "parar_temperatura_bateria";
            case "token": return "token";
            case "chat_id": return "chat_id";
            case "cada_minutos": return "cada_minutos";
            case "puerto_web":
            case "web_port":
            case "puerto web":
            case "webport": return "puerto_web";
            case "usuario_web": return "usuario_web";
            case "clave_web": return "clave_web";
            default: return null;
        }
    }
    // Cambio El Valor De Mis Claves En Su Linea, Con Su Comentario
    // De Al Lado Y Su Final De Linea Como Estaban, Y Las Que Falten
    // Las Anado En Su Seccion. El Resto Del Fichero Ni Lo Toco.
    static String reescribeConservando(String texto,
                                       Map<String, String> valores) {
        List<String> lineas = new ArrayList<>();
        List<String> finales = new ArrayList<>();
        for (int i = 0; i < texto.length();) {
            int fin = texto.indexOf('\n', i);
            if (fin < 0) {
                lineas.add(texto.substring(i));
                finales.add("");
                break;
            }
            String linea = texto.substring(i, fin);
            if (linea.endsWith("\r")) {
                lineas.add(linea.substring(0, linea.length() - 1));
                finales.add("\r\n");
            } else {
                lineas.add(linea);
                finales.add("\n");
            }
            i = fin + 1;
        }
        String estilo = "\n";
        for (String f : finales)
            if (!f.isEmpty()) { estilo = f; break; }
        Set<String> presentes = new HashSet<>();
        for (int i = 0; i < lineas.size(); i++) {
            String linea = lineas.get(i);
            boolean bom = linea.startsWith("\uFEFF");
            String sinBom = bom ? linea.substring(1) : linea;
            String limpia = sinBom.trim();
            if (limpia.isEmpty() || limpia.startsWith(";")
                    || limpia.startsWith("#")
                    || limpia.startsWith("[")) continue;
            int eq = sinBom.indexOf('=');
            if (eq < 0) continue;
            String canonica = claveCanonica(sinBom.substring(0, eq)
                    .trim().toLowerCase(Locale.ROOT));
            if (canonica == null || !valores.containsKey(canonica))
                continue;
            presentes.add(canonica);
            int inicio = eq + 1;
            while (inicio < sinBom.length()
                    && (sinBom.charAt(inicio) == ' '
                        || sinBom.charAt(inicio) == '\t'))
                inicio++;
            String sufijo = "";
            for (int j = inicio; j < sinBom.length(); j++) {
                char ch = sinBom.charAt(j);
                if ((ch == ';' || ch == '#') && j > 0
                        && (sinBom.charAt(j - 1) == ' '
                            || sinBom.charAt(j - 1) == '\t')) {
                    int desde = j;
                    while (desde > inicio
                            && (sinBom.charAt(desde - 1) == ' '
                                || sinBom.charAt(desde - 1) == '\t'))
                        desde--;
                    sufijo = sinBom.substring(desde);
                    break;
                }
            }
            lineas.set(i, (bom ? "\uFEFF" : "")
                    + sinBom.substring(0, inicio)
                    + valores.get(canonica) + sufijo);
        }
        String[][] secciones = {
            {"[minero]", "pool", "puerto", "wallet", "worker",
             "threads", "sonido", "pantalla_automatica", "horario",
             "parar_temperatura_bateria"},
            {"[telegram]", "token", "chat_id", "cada_minutos"},
            {"[web]", "puerto_web", "usuario_web", "clave_web"},
        };
        // Primero Las Secciones Que Ya Estan, De Abajo Arriba Para
        // Que No Se Me Muevan Los Sitios, Y Luego Las Que Falten
        // Enteras Al Final Del Fichero.
        List<Integer> sitios = new ArrayList<>();
        List<List<String>> bloques = new ArrayList<>();
        List<String[]> sinSeccion = new ArrayList<>();
        for (String[] seccion : secciones) {
            List<String> faltan = new ArrayList<>();
            for (int i = 1; i < seccion.length; i++)
                if (!presentes.contains(seccion[i])
                        && valores.containsKey(seccion[i]))
                    faltan.add(seccion[i] + " = "
                            + valores.get(seccion[i]));
            if (faltan.isEmpty()) continue;
            int cabecera = -1;
            for (int i = 0; i < lineas.size(); i++) {
                String limpia = lineas.get(i).trim()
                        .toLowerCase(Locale.ROOT);
                if (limpia.startsWith("\uFEFF"))
                    limpia = limpia.substring(1);
                if (limpia.equals(seccion[0])
                        || limpia.startsWith(seccion[0] + " ")
                        || limpia.startsWith(seccion[0] + ";")
                        || limpia.startsWith(seccion[0] + "#")) {
                    cabecera = i;
                    break;
                }
            }
            if (cabecera < 0) {
                sinSeccion.add(new String[]{seccion[0],
                        String.join("\n", faltan)});
                continue;
            }
            int sitio = lineas.size();
            for (int i = cabecera + 1; i < lineas.size(); i++) {
                String limpia = lineas.get(i).trim();
                if (limpia.startsWith("[") && limpia.contains("]")) {
                    sitio = i;
                    break;
                }
            }
            sitios.add(sitio);
            bloques.add(faltan);
        }
        List<Integer> orden = new ArrayList<>();
        for (int b = 0; b < bloques.size(); b++) orden.add(b);
        orden.sort((a, b) -> Integer.compare(sitios.get(b), sitios.get(a)));
        for (int b : orden) {
            int sitio = sitios.get(b);
            if (sitio > 0 && finales.get(sitio - 1).isEmpty())
                finales.set(sitio - 1, estilo);
            for (int i = bloques.get(b).size() - 1; i >= 0; i--) {
                lineas.add(sitio, bloques.get(b).get(i));
                finales.add(sitio, estilo);
            }
        }
        for (String[] bloque : sinSeccion) {
            if (!lineas.isEmpty()
                    && finales.get(finales.size() - 1).isEmpty())
                finales.set(finales.size() - 1, estilo);
            if (!lineas.isEmpty()
                    && !lineas.get(lineas.size() - 1).trim().isEmpty()) {
                lineas.add("");
                finales.add(estilo);
            }
            lineas.add(bloque[0]);
            finales.add(estilo);
            for (String linea : bloque[1].split("\n", -1)) {
                lineas.add(linea);
                finales.add(estilo);
            }
        }
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < lineas.size(); i++)
            sb.append(lineas.get(i)).append(finales.get(i));
        return sb.toString();
    }
    // El Fichero De Siempre Cuando No Hay Ninguno, Con Lo Que
    // Hubiera Guardado De Tu password, Tu motor Y Tu Ciudad.
    private static String plantillaConfig(Context c) {
        SharedPreferences p = sp(c);
        String wallet = limpiaValor(txt(p, "wallet", ""));
        if (wallet.isEmpty())
            wallet = "bc1qEJEMPLO_CAMBIA_ESTA_WALLET_EN_CONFIG_INI";
        String worker = limpiaValor(txt(p, "worker", "M8AX-Android"));
        if (worker.isEmpty()) worker = "M8AX-Android";
        String s = "; M8AX NerdMiner Android - Configuracion\n"
            + "; Todo Se Guarda En SdCard/M8AX-NerdMiner\n"
            + "[minero]\n"
            + "pool = " + limpiaValor(txt(p, "pool", "solobtc.nmminer.com"))
            + "   ; Servidor De La Pool Stratum\n"
            + "puerto = " + ent(p, "port", 3333)
            + "   ; Puerto De La Pool, Por Defecto 3333\n"
            + "wallet = " + wallet
            + "   ; Tu Direccion Bitcoin, Si Dejas La De Ejemplo Minas Para Otro\n"
            + "worker = " + worker
            + "   ; Nombre De Este Movil En La Pool Y En Telegram\n"
            + "password = " + limpiaValor(txt(p, "password", "x")) + "\n"
            + "; Hilos: 0 = Automatico, Deja 1 Nucleo Libre Para El Movil.\n"
            + "; -1 = Todos Los Nucleos. Un Numero Positivo = Usa\n"
            + "; Exactamente Esos Hilos, Por Ejemplo 4 = 4 Hilos\n"
            + "; ( Maximo 256 ). Otro Negativo Se Trata Como 0.\n"
            + "threads = " + ent(p, "threads", 0) + "\n"
            + "motor = " + limpiaValor(txt(p, "motor", "auto"))
            + "   ; Auto Elige El Mejor Motor De Tu Movil\n"
            + "sonido = " + (bol(p, "sonido", false) ? 1 : 0)
            + "                ; Pitidos Hora, Media Y Bloque\n"
            + "pantalla_automatica = " + (bol(p, "autoScreen", false) ? 1 : 0)
            + "   ; 1 = Cambia Solo De Pantalla Cada 60 Segundos\n"
            + "horario = " + Math.max(1, Math.min(3, ent(p, "horario", 1)))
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
            + "token = " + limpiaValor(txt(p, "tgToken", "")) + "\n"
            + "chat_id = " + limpiaValor(txt(p, "tgChat", "")) + "\n"
            + "cada_minutos = " + Math.max(5,
                    Math.min(1440, ent(p, "tgMinutes", 120)))
            + "   ; Cada Cuanto Manda El Telegram, De 5 A 1440\n"
            + "\n[web]\n"
            + "puerto_web = " + ent(p, "webPort", 8080)
            + "   ; 8080 Por Defecto, 0 = Sin Servidor Web\n"
            + "usuario_web = " + limpiaValor(txt(p, "webUser", ""))
            + "   ; Opcional, Vacio = Sin Clave, Solo Red Local\n"
            + "clave_web = " + limpiaValor(txt(p, "webPass", "")) + "\n";
        String lat = limpiaValor(txt(p, "latitud", ""));
        String lon = limpiaValor(txt(p, "longitud", ""));
        String ciudad = limpiaValor(txt(p, "ciudad", ""));
        if (!lat.isEmpty() || !lon.isEmpty() || !ciudad.isEmpty()) {
            s += "\n[lugar]\n";
            if (!lat.isEmpty()) s += "latitud = " + lat + "\n";
            if (!lon.isEmpty()) s += "longitud = " + lon + "\n";
            if (!ciudad.isEmpty()) s += "ciudad = " + ciudad + "\n";
        }
        return s;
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
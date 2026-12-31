package com.m8ax.nerdminer;

import android.app.AlarmManager;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ServiceInfo;
import android.net.wifi.WifiManager;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.os.SystemClock;
import java.util.Calendar;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class MinerService extends Service {
    private PowerManager.WakeLock wake;
    private WifiManager.WifiLock wifi;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private String aviso = "";
    private boolean pausedThermal = false;
    private long pausedThermalDesde = 0;
    private int limiteAlPausar = 0;
    private long despertador = 0;
    // Los Pitidos En Cola Y De Uno En Uno: Antes Cada Uno Iba En
    // Su Hilo Y Se Pisaban Entre Ellos.
    private final ExecutorService hiloPitidos =
            Executors.newSingleThreadExecutor(r -> {
                Thread t = new Thread(r, "M8AX-Pitidos");
                t.setDaemon(true);
                return t;
            });
    private int ultimaTempBateria = 0;
    private boolean batteryRegistered = false;
    private final Object reinicioLock = new Object();
    private boolean reiniciando = false;
    private boolean reinicioPendiente = false;

    private final BroadcastReceiver batteryRx = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent i) {
            try {
                if (i == null) return;
                int temp = i.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, 0);
                int level = i.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
                int scale = i.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
                int pct = scale > 0 ? level * 100 / scale : -1;
                int status = i.getIntExtra(BatteryManager.EXTRA_STATUS, -1);
                boolean charging = status == BatteryManager.BATTERY_STATUS_CHARGING
                        || status == BatteryManager.BATTERY_STATUS_FULL;
                // Paro Si La Bateria Pasa De Lo Puesto En Config
                // ( Minimo 46, Recomendado 50, 0 = Nunca ). Pausa
                // De 30 Minutos Como Minimo Y Hasta Bajar De 45,
                // Las Dos Cosas, Luego Solo.
                // EXTRA_TEMPERATURE Viene En Decimas De Grado.
                ultimaTempBateria = temp;
                int limite = Prefs.tempParar(c);
                if (!pausedThermal && limite > 0 && temp > limite * 10) {
                    pausedThermal = true;
                    limiteAlPausar = limite;
                    pausedThermalDesde = SystemClock.elapsedRealtime();
                    if (Native.ok()) Native.setPaused(true);
                    aviso = "Pausado Por Calor";
                    actualizaLocks();
                } else if (pausedThermal && tocaReanudarCalor(limite)) {
                    reanudaCalor();
                } else if (!charging && pct >= 0 && pct <= 15) {
                    aviso = "Bateria Baja: " + pct + "%";
                } else if (!pausedThermal) {
                    aviso = "";
                }
                if (pausedThermal) aviso = "Pausado Por Calor";
                if (!aviso.isEmpty()) notifyNow();
            } catch (Throwable ignored) {}
        }
    };

    private boolean puedeReanudarCalor() {
        // Sin Temperatura Del Sensor ( 0 O Negativa ) No Me Quedo
        // Pausado Para Siempre: A Los 30 Minutos Sigo.
        return pausedThermal && ultimaTempBateria < 450
                && SystemClock.elapsedRealtime() - pausedThermalDesde
                        >= 30L * 60L * 1000L;
    }
    private boolean tocaReanudarCalor(int limite) {
        if (!pausedThermal) return false;
        // Si Subes El Limite O Lo Pones A 0, Sigo Ya: Esperar Los
        // 30 Minutos Y Bajar De 45 Era Para El Limite De Antes.
        if (limite == 0) return true;
        if (limite > limiteAlPausar && ultimaTempBateria > 0
                && ultimaTempBateria <= limite * 10)
            return true;
        return puedeReanudarCalor();
    }
    private void reanudaCalor() {
        pausedThermal = false;
        limiteAlPausar = 0;
        if (Native.ok()) Native.setPaused(false);
        aviso = "";
        actualizaLocks();
        notifyNow();
    }
    private void revisaCalor() {
        if (!pausedThermal) return;
        // Temperatura Fresca, Por Si El Aviso De Bateria Dejo De
        // Llegar Con Los Locks Soltados Y El Movil Dormido.
        try {
            Intent i = registerReceiver(null,
                    new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
            if (i != null)
                ultimaTempBateria = i.getIntExtra(
                        BatteryManager.EXTRA_TEMPERATURE, 0);
        } catch (Throwable ignored) {}
        if (tocaReanudarCalor(Prefs.tempParar(this))) reanudaCalor();
    }

    private final Runnable ticker = new Runnable() {
        @Override public void run() {
            try {
                // Si Editas El config.ini A Mano Minando, Entra: El
                // Limite De Calor Y El Horario De Los Locks Van Al
                // Dia Sin Tener Que Abrir La App.
                Prefs.importaConfig(MinerService.this);
                revisaCalor();
                // Horario En Segundo Plano: Repetir La Pausa De
                // Calor Tal Cual Obliga Al Nativo A Reevaluar
                // Horario, Calor Y Parado Aunque No Se Dibuje Nada.
                // Sin Esto El Horario Solo Se Aplicaba Al Dibujar Y
                // Minimizado Ni Paraba Ni Arrancaba A Su Hora.
                if (Native.ok()) Native.setPaused(pausedThermal);
                actualizaLocks();
                notifyNow();
            } catch (Throwable ignored) {}
            handler.postDelayed(this, 5000);
        }
    };


    // Pitidos Como En El PC Y Mi Firmware: Hora En Punto Pi Pi, A Y
    // Media Piiii Y Bloque Pi Pi Pi Cada 30 s Hasta Tocar. El Tick
    // De LEDs Los Genera En Nativo Y Aqui Suenan A 2000 Hz.
    private final Runnable pitidos = new Runnable() {
        @Override public void run() {
            try {
                // Modo Auto Tambien En Segundo Plano, Como El PC
                // Minimizado: Sin Esto Se Quedaba En La Misma Pantalla.
                // Y Recojo El Pitido Cada 25 ms, No Cada 200: El De
                // Bloque Va En Pasos De 80 Y 100 ms Y El Nativo Solo
                // Guarda Uno Pendiente, A 200 Se Perdia Algun Pi.
                if (Native.ok()) {
                    Native.tickAuto();
                    int p = Native.pitido();
                    if (p != 0) tocaPitido(p >> 16, p & 0xFFFF);
                }
            } catch (Throwable ignored) {}
            handler.postDelayed(this, 25);
        }
    };
    private void tocaPitido(final int freq, final int ms) {
        if (freq <= 0 || ms <= 0) return;
        // En Cola Y De Uno En Uno, Con Su Duracion Exacta: El
        // Hueco Entre Pi Y Pi Lo Marca Cuando Llega El Siguiente.
        try {
            hiloPitidos.execute(() -> reproducePitido(freq, ms));
        } catch (Throwable ignored) {}
    }
    private void reproducePitido(int freq, int ms) {
        long desde = SystemClock.elapsedRealtime();
        android.media.AudioTrack at = null;
        try {
            int rate = 44100;
            int n = rate * ms / 1000;
            short[] buf = new short[n];
            for (int i = 0; i < n; i++)
                buf[i] = (short) (Math.sin(2 * Math.PI * freq * i / rate)
                        * 12000);
            at = new android.media.AudioTrack(
                    android.media.AudioManager.STREAM_NOTIFICATION,
                    rate,
                    android.media.AudioFormat.CHANNEL_OUT_MONO,
                    android.media.AudioFormat.ENCODING_PCM_16BIT,
                    Math.max(buf.length * 2,
                            android.media.AudioTrack.getMinBufferSize(rate,
                                    android.media.AudioFormat.CHANNEL_OUT_MONO,
                                    android.media.AudioFormat.ENCODING_PCM_16BIT)),
                    android.media.AudioTrack.MODE_STATIC);
            at.write(buf, 0, buf.length);
            at.play();
            Thread.sleep(ms);
        } catch (Throwable ignored) {
        } finally {
            try { if (at != null) { at.stop(); at.release(); } }
            catch (Throwable ignored) {}
            // Si Algo Fallo Al Principio, Espero Igual Lo Que Dura
            // El Pitido Para No Juntar El Siguiente Con Este.
            long queda = desde + ms - SystemClock.elapsedRealtime();
            if (queda > 0) {
                try { Thread.sleep(queda); }
                catch (Throwable ignored) {}
            }
        }
    }

    @Override public void onCreate() {
        super.onCreate();
        // Cada paso con su guarda: un movil sin WiFi, una capa rara o un
        // permiso denegado no me tumban el servicio entero.
        try {
            NotificationManager nm = getSystemService(NotificationManager.class);
            if (nm != null && Build.VERSION.SDK_INT >= 26) {
                // Canal nuevo: el viejo era de importancia baja y MIUI lo escondia.
                NotificationChannel canal = new NotificationChannel(
                        "minero_activo", "M8AX NerdMiner Activo",
                        NotificationManager.IMPORTANCE_DEFAULT);
                canal.setSound(null, null);
                canal.enableVibration(false);
                canal.setShowBadge(false);
                canal.setLockscreenVisibility(Notification.VISIBILITY_PUBLIC);
                nm.createNotificationChannel(canal);
            }
        } catch (Throwable ignored) {}
        try {
            PowerManager pm = getSystemService(PowerManager.class);
            if (pm != null) {
                wake = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "M8AX:Minero");
                if (wake != null) {
                    wake.setReferenceCounted(false);
                    wake.acquire();
                }
            }
        } catch (Throwable ignored) {}
        try {
            Context app = getApplicationContext();
            WifiManager wm = app == null ? null
                    : (WifiManager) app.getSystemService(WIFI_SERVICE);
            if (wm != null) {
                // El modo de baja latencia es de Android 10; en 8 y 9 uso
                // el de siempre, que si no alguna capa lo rechaza.
                int modo = Build.VERSION.SDK_INT >= 29
                        ? WifiManager.WIFI_MODE_FULL_LOW_LATENCY
                        : WifiManager.WIFI_MODE_FULL_HIGH_PERF;
                wifi = wm.createWifiLock(modo, "M8AX:Minero");
                if (wifi != null) {
                    wifi.setReferenceCounted(false);
                    wifi.acquire();
                }
            }
        } catch (Throwable ignored) {}
        try {
            registerReceiver(batteryRx, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
            batteryRegistered = true;
        } catch (Throwable ignored) {}
        // Primero a primer plano, que Android da unos segundos desde que
        // se arranca como foreground y si no mata la app.
        boolean enPrimerPlano = false;
        try {
            Notification n = buildNotification();
            if (Build.VERSION.SDK_INT >= 34) {
                startForeground(1, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE);
            } else {
                startForeground(1, n);
            }
            enPrimerPlano = true;
        } catch (Throwable t) {
            try {
                startForeground(1, buildNotification());
                enPrimerPlano = true;
            } catch (Throwable ignored) {}
        }
        if (!enPrimerPlano || !Native.ok()) {
            stopSelf();
            return;
        }
        // Arrancar Fuera Del Hilo Principal: Leer Assets Y Levantar
        // Hilos Ahi Es Pedir El Cartel De No Responde.
        new Thread(() -> {
            try {
                Prefs.initNative(this);
                try { Native.setMac4(Prefs.mac(this)); }
                catch (Throwable ignored) {}
                // Si Guardaste En Config Con El Servicio Parado, Lo
                // Escribo Antes De Arrancar: Si No, El Nativo Leia
                // El config.ini Viejo Y Tu Cambio No Entraba.
                boolean desdeUi = reclamaConfigUi();
                if (!Prefs.writeConfig(this, desdeUi) && desdeUi)
                    Prefs.sp(this).edit()
                            .putBoolean("configDesdeUi", true).apply();
                java.io.File dir = Prefs.preparaCarpeta(this);
                if (dir != null) {
                    Prefs.sp(this).edit()
                            .putString("carpetaEnUso", dir.getAbsolutePath())
                            .apply();
                    Native.start(dir.getAbsolutePath());
                }
            } catch (Throwable ignored) {}
        }, "M8AX-Arranque").start();
        actualizaLocks();
        handler.postDelayed(ticker, 5000);
        handler.postDelayed(pitidos, 1000);
    }

    private Notification buildNotification() {
        String text = "Arrancando...";
        try {
            if (Native.ok() && Native.running()) {
                String s = Native.stats();
                if (s != null && !s.isEmpty()) text = s;
            }
        } catch (Throwable ignored) {}
        if (!aviso.isEmpty()) text = aviso + " | " + text;
        try {
            Intent open = new Intent(this, MainActivity.class);
            PendingIntent pi = PendingIntent.getActivity(this, 0, open,
                    PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
            boolean parado = parado();
            Intent stop = new Intent(this, MinerService.class)
                    .setAction(parado ? "REANUDAR" : "PARAR");
            PendingIntent ps = PendingIntent.getService(this, parado ? 2 : 1, stop,
                    PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
            Notification.Builder b = Build.VERSION.SDK_INT >= 26
                    ? new Notification.Builder(this, "minero_activo")
                    : new Notification.Builder(this);
            return b.setContentTitle(parado ? "M8AX NerdMiner Parado"
                            : "M8AX NerdMiner Minando")
                    .setContentText(text)
                    .setSmallIcon(android.R.drawable.stat_sys_download_done)
                    .setContentIntent(pi)
                    .setOngoing(true)
                    .setOnlyAlertOnce(true)
                    .setCategory(Notification.CATEGORY_SERVICE)
                    .setVisibility(Notification.VISIBILITY_PUBLIC)
                    .setShowWhen(true)
                    .setStyle(new Notification.BigTextStyle().bigText(text))
                    .addAction(parado ? android.R.drawable.ic_media_play
                            : android.R.drawable.ic_media_pause,
                            parado ? "Reanudar" : "Parar", ps)
                    .build();
        } catch (Throwable t) {
            // Notificacion minima de repuesto: sin ella no hay foreground.
            Notification.Builder b = Build.VERSION.SDK_INT >= 26
                    ? new Notification.Builder(this, "minero_activo")
                    : new Notification.Builder(this);
            return b.setContentTitle("M8AX NerdMiner Minando")
                    .setContentText(text)
                    .setSmallIcon(android.R.drawable.stat_sys_download_done)
                    .setOngoing(true)
                    .build();
        }
    }
    private boolean parado() {
        try { return Native.ok() && Native.userPaused(); }
        catch (Throwable t) { return false; }
    }
    // Parado A Mano No Retengo El Movil Despierto, Que Eso Gasta
    // Bateria Para Nada. Al Reanudar Los Cojo Otra Vez.
    private void sueltaLocks() {
        try { if (wake != null && wake.isHeld()) wake.release(); }
        catch (Throwable ignored) {}
        try { if (wifi != null && wifi.isHeld()) wifi.release(); }
        catch (Throwable ignored) {}
    }
    private void cogeLocks() {
        try { if (wake != null && !wake.isHeld()) wake.acquire(); }
        catch (Throwable ignored) {}
        try { if (wifi != null && !wifi.isHeld()) wifi.acquire(); }
        catch (Throwable ignored) {}
    }
    private boolean dentroHorario() {
        int h = 1;
        try { h = Prefs.sp(this).getInt("horario", 1); }
        catch (Throwable ignored) {}
        if (h != 2 && h != 3) return true;
        int hora = Calendar.getInstance().get(Calendar.HOUR_OF_DAY);
        return h == 2 ? hora >= 8 && hora < 20 : hora >= 20 || hora < 8;
    }
    // Los Locks Solo Cuando Se Mina De Verdad: Parado A Mano, Por
    // Calor O Fuera De Horario No Retengo El Movil Despierto, Que
    // Eso Gasta Bateria Para Nada. Al Volver A Minar Los Cojo.
    private void actualizaLocks() {
        if (!parado() && !pausedThermal && dentroHorario())
            cogeLocks();
        else
            sueltaLocks();
        programaDespertador();
    }
    // Con Los Locks Soltados El Movil Se Duerme Y Mi Ticker No
    // Corre: Una Alarma Me Despierta Cuando Toca Reanudar, Al
    // Cumplir Los 30 Minutos De Calor O Al Entrar En Horario.
    private void programaDespertador() {
        try {
            long ahora = System.currentTimeMillis();
            long cuando = 0;
            if (pausedThermal) {
                long queda = 30L * 60L * 1000L
                        - (SystemClock.elapsedRealtime()
                            - pausedThermalDesde);
                // Pasados Los 30 Si Sigue Caliente, Vuelvo A Mirar
                // Cada 10 Minutos Hasta Que Baje De 45.
                cuando = ahora + (queda > 0 ? queda : 10L * 60L * 1000L);
            }
            int h = 1;
            try { h = Prefs.sp(this).getInt("horario", 1); }
            catch (Throwable ignored) {}
            if ((h == 2 || h == 3) && !dentroHorario()) {
                Calendar cal = Calendar.getInstance();
                cal.set(Calendar.MINUTE, 0);
                cal.set(Calendar.SECOND, 0);
                cal.set(Calendar.MILLISECOND, 0);
                int hora = cal.get(Calendar.HOUR_OF_DAY);
                if (hora < 8) {
                    cal.set(Calendar.HOUR_OF_DAY, 8);
                } else if (hora < 20) {
                    cal.set(Calendar.HOUR_OF_DAY, 20);
                } else {
                    cal.add(Calendar.DAY_OF_YEAR, 1);
                    cal.set(Calendar.HOUR_OF_DAY, 8);
                }
                long borde = cal.getTimeInMillis();
                if (cuando == 0 || borde < cuando) cuando = borde;
            }
            AlarmManager am = getSystemService(AlarmManager.class);
            if (am == null) return;
            Intent i = new Intent(this, MinerService.class)
                    .setAction("REVISAR");
            PendingIntent pi = PendingIntent.getService(this, 3, i,
                    PendingIntent.FLAG_IMMUTABLE
                            | PendingIntent.FLAG_UPDATE_CURRENT);
            // Parado A Mano No Hay Nada Que Despertar.
            if (parado()) cuando = 0;
            if (cuando <= ahora) {
                if (despertador != 0) {
                    am.cancel(pi);
                    despertador = 0;
                }
                return;
            }
            if (Math.abs(cuando - despertador) < 60000) return;
            despertador = cuando;
            boolean exacto = false;
            if (Build.VERSION.SDK_INT >= 31) {
                try { exacto = am.canScheduleExactAlarms(); }
                catch (Throwable ignored) {}
            }
            try {
                if (exacto)
                    am.setExactAndAllowWhileIdle(
                            AlarmManager.RTC_WAKEUP, cuando, pi);
                else
                    am.setAndAllowWhileIdle(
                            AlarmManager.RTC_WAKEUP, cuando, pi);
            } catch (Throwable t) {
                try {
                    am.setAndAllowWhileIdle(
                            AlarmManager.RTC_WAKEUP, cuando, pi);
                } catch (Throwable ignored) {}
            }
        } catch (Throwable ignored) {}
    }
    // El Guardado De Config Lo Reclama Un Solo Hilo: El De Arranque
    // Y El De Reinicio Pueden Cruzarse Y No Escriben Los Dos.
    private boolean reclamaConfigUi() {
        synchronized (reinicioLock) {
            boolean desdeUi = false;
            try {
                desdeUi = Prefs.sp(this)
                        .getBoolean("configDesdeUi", false);
                if (desdeUi)
                    Prefs.sp(this).edit()
                            .putBoolean("configDesdeUi", false).commit();
            } catch (Throwable ignored) {}
            return desdeUi;
        }
    }
    private void notifyNow() {
        try {
            NotificationManager nm = getSystemService(NotificationManager.class);
            if (nm != null) nm.notify(1, buildNotification());
        } catch (Throwable ignored) {}
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        try {
            // Parar Es Pausar El Minado, No Matar El Servicio: Si Lo
            // Mato, La Notificacion Desaparece Y No Hay Reanudar.
            if (intent != null && "REVISAR".equals(intent.getAction())) {
                despertador = 0;
                Prefs.importaConfig(this);
                revisaCalor();
                if (Native.ok()) Native.setPaused(pausedThermal);
                actualizaLocks();
                notifyNow();
                return START_STICKY;
            }
            if (intent != null && "PARAR".equals(intent.getAction())) {
                if (Native.ok()) Native.setUserPaused(true);
                actualizaLocks();
                notifyNow();
                return START_STICKY;
            }
            if (intent != null && "REANUDAR".equals(intent.getAction())) {
                if (Native.ok()) Native.setUserPaused(false);
                actualizaLocks();
                notifyNow();
                return START_STICKY;
            }
            if (intent != null && "REINICIAR".equals(intent.getAction()) && Native.ok()) {
                Native.setUserPaused(false);
                // Si El Cambio Era Subir El Limite De Calor O
                // Ponerlo A 0, Reanudo Ya, Sin Esperar Al Reinicio.
                revisaCalor();
                actualizaLocks();
                // Guardar Dos Veces Seguidas No Lanza Dos Reinicios
                // Peleandose: Uno Solo, Y El Segundo Espera A Que
                // Acabe El Primero En El Mismo Hilo.
                synchronized (reinicioLock) {
                    if (reiniciando) { reinicioPendiente = true; return START_STICKY; }
                    reiniciando = true;
                }
                // Parar Espera A Los Hilos Mineros: Fuera Del Principal.
                new Thread(() -> {
                    try {
                        boolean otra;
                        do {
                            // La Config Primero, Que Quede Grabada
                            // Aunque Parar Tarde.
                            // Solo Reescribo El config.ini Si Guardaste
                            // En Config; Si Lo Editaste A Mano En La
                            // SdCard, Manda El Fichero.
                            boolean desdeUi = reclamaConfigUi();
                            try { Native.setMac4(Prefs.mac(this)); }
                            catch (Throwable ignored) {}
                            if (!Prefs.writeConfig(this, desdeUi)
                                    && desdeUi)
                                Prefs.sp(this).edit().putBoolean(
                                        "configDesdeUi", true).apply();
                            Native.stop();
                            java.io.File dir = Prefs.preparaCarpeta(this);
                            if (dir != null) {
                                Prefs.sp(this).edit()
                                        .putString("carpetaEnUso",
                                                dir.getAbsolutePath())
                                        .apply();
                                Native.start(dir.getAbsolutePath());
                            }
                            synchronized (reinicioLock) {
                                otra = reinicioPendiente;
                                reinicioPendiente = false;
                                if (!otra) reiniciando = false;
                            }
                        } while (otra);
                    } catch (Throwable ignored) {
                        synchronized (reinicioLock) {
                            reiniciando = false;
                            reinicioPendiente = false;
                        }
                    }
                    handler.post(() -> {
                        actualizaLocks();
                        notifyNow();
                    });
                }, "M8AX-Reinicio").start();
            }
        } catch (Throwable ignored) {}
        return START_STICKY;
    }

    @Override public void onDestroy() {
        try { handler.removeCallbacks(ticker); } catch (Throwable ignored) {}
        try { handler.removeCallbacks(pitidos); } catch (Throwable ignored) {}
        try { hiloPitidos.shutdownNow(); } catch (Throwable ignored) {}
        // Sin Servicio No Hay Despertador: Que La Alarma No Lo
        // Rearranque Solo Despues De Matar La App.
        try {
            AlarmManager am = getSystemService(AlarmManager.class);
            if (am != null) {
                Intent i = new Intent(this, MinerService.class)
                        .setAction("REVISAR");
                am.cancel(PendingIntent.getService(this, 3, i,
                        PendingIntent.FLAG_IMMUTABLE
                                | PendingIntent.FLAG_UPDATE_CURRENT));
            }
            despertador = 0;
        } catch (Throwable ignored) {}
        if (batteryRegistered) {
            try { unregisterReceiver(batteryRx); } catch (Throwable ignored) {}
            batteryRegistered = false;
        }
        try {
            if (Native.ok())
                new Thread(() -> {
                    try { Native.stop(); } catch (Throwable ignored) {}
                }, "M8AX-Parada").start();
        } catch (Throwable ignored) {}
        try { if (wake != null && wake.isHeld()) wake.release(); }
        catch (Throwable ignored) {}
        try { if (wifi != null && wifi.isHeld()) wifi.release(); }
        catch (Throwable ignored) {}
        super.onDestroy();
    }
    @Override public IBinder onBind(Intent i) { return null; }

    public static void arranca(Context c) { arranca(c, null); }

    public static void arranca(Context c, String action) {
        if (c == null) return;
        Intent i = new Intent(c, MinerService.class);
        if (action != null) i.setAction(action);
        // MIUI y demas capas a veces rechazan arrancar en segundo plano:
        // pruebo foreground, luego normal, y si no, no reviento.
        try {
            if (Build.VERSION.SDK_INT >= 26) c.startForegroundService(i);
            else c.startService(i);
            return;
        } catch (Throwable ignored) {}
        try { c.startService(i); } catch (Throwable ignored) {}
    }
}
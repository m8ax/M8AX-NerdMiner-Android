package com.m8ax.nerdminer;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ResolveInfo;
import java.util.List;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.PowerManager;
import android.provider.Settings;
import android.os.Process;
import android.view.Choreographer;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

public class MainActivity extends Activity {
    private MinerView view;
    private Button autoBtn;
    private Button pararBtn;
    private Button expandirBtn;
    // Esperando A Que Vuelvas De Ajustes Con El Permiso De La
    // Carpeta: Hasta Entonces No Decido Si Pedirte Los Datos, Que
    // Tu config.ini Puede Estar Ya En SdCard/M8AX-NerdMiner.
    private boolean esperandoCarpeta = false;
    private boolean configAvisado = false;
    private AlertDialog configDlg = null;
    private boolean configAuto = false;
    private LinearLayout bar;
    private View barraScroll;
    private final Runnable ocultaBarra = () -> {
        if (bar != null) bar.setVisibility(View.GONE);
        if (barraScroll != null) barraScroll.setVisibility(View.GONE);
    };
    // Notas, Calculadora, Simon Y Conecta 4: Ahi No Saco La Barra,
    // Que Tapa Lo De Abajo. Salgo Con Las Flechas De Mi CYD.
    private boolean pantallaTactil() {
        try {
            int s = Native.ok() ? Native.screen() : -1;
            return s >= 41 && s <= 44;
        } catch (Throwable ignored) { return false; }
    }
    private final Handler handler = new Handler(Looper.getMainLooper());
    // Dibujo Sincronizado Con El Vsync Del Panel: Lo Que Se Mueve A
    // 60 fps, Las Pantallas Quietas A 15 Como En El PC, Que A 5 fps
    // Iba Todo A Saltos. El Choreographer Solo Avisa; Quien Dibuja Es
    // Un Hilo Aparte En El Nucleo Pequeno, No El Hilo Principal.
    private volatile boolean dibujando = false;
    private Thread hiloDibujo = null;
    private final Object avisoVsync = new Object();
    private boolean vsyncPendiente = false;
    private int vsyncSaltados = 0;
    private final Choreographer.FrameCallback vsync =
            new Choreographer.FrameCallback() {
        @Override public void doFrame(long frameTimeNanos) {
            if (!dibujando) return;
            Choreographer.getInstance().postFrameCallback(this);
            // Si Entro En Una Tactil Con La Barra Fuera, La Escondo Ya.
            if (bar != null && bar.getVisibility() == View.VISIBLE
                    && pantallaTactil()) {
                handler.removeCallbacks(ocultaBarra);
                ocultaBarra.run();
            }
            boolean quieta = false;
            try { quieta = Native.ok() && Native.quieta(); }
            catch (Throwable ignored) {}
            // Quieta: Uno De Cada Cuatro Vsync, 15 fps. El Reloj Y Los
            // Segundos Van Suaves Y No Gasto CPU En Ver Lo Mismo.
            if (quieta && ++vsyncSaltados < 4) return;
            vsyncSaltados = 0;
            synchronized (avisoVsync) {
                // Si El Hilo De Dibujo Aun Va Con El Frame Anterior, Este
                // Se Salta: Nada De Cola De Frames Viejos.
                vsyncPendiente = true;
                avisoVsync.notify();
            }
        }
    };
    private void arrancaDibujo() {
        if (hiloDibujo != null) return;
        dibujando = true;
        hiloDibujo = new Thread(() -> {
            // Prioridad Normal: Los Mineros Van En Fondo Y Ceden, Asi
            // Dibujar Y La App Responden Siempre Sin Robar Hashrate
            // Que Se Note, Que Los Nucleos Siguen Siendo Para Minar.
            try { Process.setThreadPriority(Process.THREAD_PRIORITY_DEFAULT); }
            catch (Throwable ignored) {}
            try { if (Native.ok()) Native.fijaDibujo(); }
            catch (Throwable ignored) {}
            while (dibujando) {
                synchronized (avisoVsync) {
                    while (dibujando && !vsyncPendiente) {
                        try { avisoVsync.wait(100); }
                        catch (InterruptedException e) { return; }
                    }
                    vsyncPendiente = false;
                }
                if (!dibujando) break;
                try { if (view != null) view.dibujaFrame(); }
                catch (Throwable ignored) {}
            }
        }, "M8AX-Dibujo");
        hiloDibujo.start();
        Choreographer.getInstance().postFrameCallback(vsync);
    }
    private void paraDibujo() {
        dibujando = false;
        try { Choreographer.getInstance().removeFrameCallback(vsync); }
        catch (Throwable ignored) {}
        synchronized (avisoVsync) { avisoVsync.notifyAll(); }
        hiloDibujo = null;
    }

    class MinerView extends View {
        // Doble Buffer: El Hilo De Dibujo Pinta En El De Atras Y El
        // Principal Solo Ensenya El De Delante. Nada De Dibujar En El
        // Hilo Principal Robandole El Nucleo Grande Al Minero.
        private volatile Bitmap bmpFrente = null;
        // Expandir: Toda La Pantalla Del Movil, Estirado. Centrar:
        // 4:3 En El Medio Sin Deformar, Como Hasta Ahora.
        volatile boolean expandir = false;
        private Bitmap bmpAtras = null;
        private final Paint paint = new Paint();
        private final Rect dst = new Rect();
        // Sin filtro: el nativo ya compone a tamano de panel, como el PC.
        // Filtrar otra vez era lo que dejaba las letras blandas.
        MinerView(Context c) { super(c); paint.setFilterBitmap(false); }
        // Lo Llama El Hilo De Dibujo En Cada Vsync Que Toca.
        void dibujaFrame() {
            if (!Native.ok()) return;
            // Como en la CYD y en el PC: 320x240 con su proporcion 4:3,
            // lo mas grande que quepa y centrado, negro a los lados.
            // Nada de estirar, que las letras salian deformadas.
            int w = getWidth(), h = getHeight();
            if (w <= 0 || h <= 0) return;
            int dw = w, dh = h;
            if (!expandir) {
                dh = w * 240 / 320;
                if (dh > h) { dh = h; dw = h * 320 / 240; }
            }
            int x = (w - dw) / 2, y = (h - dh) / 2;
            dst.set(x, y, x + dw, y + dh);
            if (bmpAtras == null || bmpAtras.getWidth() != dw
                    || bmpAtras.getHeight() != dh) {
                bmpAtras = Bitmap.createBitmap(dw, dh, Bitmap.Config.ARGB_8888);
            }
            boolean cambio;
            // Directo Al Bitmap: Antes Copiaba El Frame Entero Dos
            // Veces Por Vsync Y Eso En El Nucleo Pequeno Se Notaba.
            try { cambio = Native.render(bmpAtras, dw, dh); }
            catch (Throwable t) { return; }
            // Frame Identico Al De Antes: Ni Copio Ni Repinto.
            if (!cambio && bmpFrente != null) return;
            Bitmap tmp = bmpFrente;
            bmpFrente = bmpAtras;
            bmpAtras = tmp;
            postInvalidate();
        }
        @Override protected void onDraw(Canvas canvas) {
            if (canvas == null) return;
            canvas.drawColor(Color.BLACK);
            Bitmap b = bmpFrente;
            if (b != null) canvas.drawBitmap(b, dst.left, dst.top, paint);
        }
        @Override public boolean onTouchEvent(MotionEvent e) {
            if (e.getAction() == MotionEvent.ACTION_DOWN && dst.width() > 0) {
                int x = (int) ((e.getX() - dst.left) * 320f / dst.width());
                int y = (int) ((e.getY() - dst.top) * 240f / dst.height());
                // En Las Tactiles El Toque Va A La Pantalla, Sin Barra.
                if (pantallaTactil()) {
                    handler.removeCallbacks(ocultaBarra);
                    ocultaBarra.run();
                    if (Native.ok() && x >= 0 && x < 320 && y >= 0 && y < 240) {
                        try { Native.touch(x, y); } catch (Throwable ignored) {}
                    }
                    return true;
                }
                // En Noticias, Pinchar Una Noticia La Abre En El
                // Navegador. Pinchar Fuera De Las Noticias Saca La
                // Barra Como En Las Demas Pantallas.
                try {
                    if (Native.ok() && Native.screen() == 15
                            && x >= 0 && x < 320 && y >= 0 && y < 240) {
                        String enlace = Native.newsLink(x, y);
                        if (enlace != null
                                && (enlace.startsWith("https://")
                                    || enlace.startsWith("http://"))) {
                            abreUrl(enlace);
                            return true;
                        }
                    }
                } catch (Throwable ignored) {}
                // Primer Toque: Solo Salen Los Botones. Si Tambien
                // Llegara A La Pantalla, En SOS/Cine Te Cambiaba De
                // Pantalla O Salia El Cartel De No Toques.
                boolean barraOculta = bar == null
                        || bar.getVisibility() != View.VISIBLE;
                muestraBarra();
                if (barraOculta) return true;
                if (Native.ok() && x >= 0 && x < 320 && y >= 0 && y < 240) {
                    try { Native.touch(x, y); } catch (Throwable ignored) {}
                }
            }
            return true;
        }
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        // Sin barra de titulo ni action bar, como en la CYD.
        try { requestWindowFeature(Window.FEATURE_NO_TITLE); }
        catch (Throwable ignored) {}
        try {
            if (getWindow() != null)
                getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        } catch (Throwable ignored) {}
        // Assets En Hilo Aparte, No En El Principal.
        new Thread(() -> Prefs.initNative(this), "M8AX-Assets").start();
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);
        view = new MinerView(this);
        root.addView(view, new FrameLayout.LayoutParams(-1, -1));
        bar = new LinearLayout(this);
        bar.setGravity(Gravity.CENTER);
        bar.setBackgroundColor(0xCC111111);
        bar.addView(btnAncho("<", v -> Native.next(-1)));
        bar.addView(btnAncho(">", v -> Native.next(1)));
        autoBtn = btn("Auto", v -> {
            Native.setAuto(!Native.auto());
            autoBtn.setText(Native.auto() ? "Auto On" : "Auto");
        });
        bar.addView(autoBtn);
        bar.addView(btn("Pantallas", v -> selectorPantallas()));
        bar.addView(btn("Config", v -> configDialog()));
        expandirBtn = btn("Expandir", v -> {
            view.expandir = !view.expandir;
            expandirBtn.setText(view.expandir ? "Centrar" : "Expandir");
            try {
                Prefs.sp(this).edit()
                        .putBoolean("expandir", view.expandir).apply();
            } catch (Throwable ignored) {}
            view.postInvalidate();
        });
        bar.addView(expandirBtn);
        // Parar Y Reanudar En El Mismo Boton, Como En La Notificacion.
        // Antes Parar Mataba El Servicio Y No Habia Manera De Volver.
        pararBtn = btn("Parar", v -> {
            // Por Si Editaste El config.ini A Mano Con La App Abierta.
            Prefs.importaConfig(this);
            boolean corriendo = false, parado = false;
            try {
                corriendo = Native.ok() && Native.running();
                parado = corriendo && Native.userPaused();
            } catch (Throwable ignored) {}
            if (corriendo && !parado) {
                MinerService.arranca(this, "PARAR");
                pararBtn.setText("Reanudar");
                Toast.makeText(this, "Minero Parado", Toast.LENGTH_SHORT).show();
            } else if (corriendo) {
                MinerService.arranca(this, "REANUDAR");
                pararBtn.setText("Parar");
                Toast.makeText(this, "A Minar", Toast.LENGTH_SHORT).show();
            } else if (Prefs.wallet(this).isEmpty()) {
                configDialog();
            } else {
                MinerService.arranca(this);
                pararBtn.setText("Parar");
                Toast.makeText(this, "A Minar", Toast.LENGTH_SHORT).show();
            }
            handler.postDelayed(this::refrescaParar, 800);
        });
        bar.addView(pararBtn);
        // Minimizar: Al Home Y Sigue Minando En El Servicio.
        bar.addView(btn("Minimizar", v -> moveTaskToBack(true)));
        // Matar La App Del Todo: Deja De Minar Y Se Cierra.
        bar.addView(btn("Matar App", v -> confirmaMatar()));
        // Como En El Menu Del PC: Donacion, YouTube, NFTs Y Web.
        bar.addView(btn("Donar Con PayPal", v -> abreUrl("https://paypal.me/m8ax")));
        bar.addView(btn("M8AX YouTube", v -> abreUrl("https://youtube.com/m8ax")));
        bar.addView(btn("\u00bfTe Gustan Los NFTs De Mi Padre?",
                v -> abreUrl("https://opensea.io/m8ax")));
        bar.addView(btn("Abrir Servidor Web", v -> {
            int puerto = 8080;
            try { puerto = Prefs.sp(this).getInt("webPort", 8080); }
            catch (Throwable ignored) {}
            if (puerto > 0) abreUrl("http://127.0.0.1:" + puerto + "/");
        }));
        FrameLayout.LayoutParams blp = new FrameLayout.LayoutParams(-1, -2);
        blp.gravity = Gravity.BOTTOM;
        bar.setVisibility(View.GONE);
        HorizontalScrollView scroll = new HorizontalScrollView(this);
        scroll.setHorizontalScrollBarEnabled(false);
        scroll.addView(bar, new HorizontalScrollView.LayoutParams(-2, -2));
        scroll.setVisibility(View.GONE);
        barraScroll = scroll;
        root.addView(scroll, blp);
        try {
            view.expandir = Prefs.sp(this).getBoolean("expandir", false);
            expandirBtn.setText(view.expandir ? "Centrar" : "Expandir");
        } catch (Throwable ignored) {}
        setContentView(root);
        pantallaEntera();
        // Permiso de notificaciones solo desde Android 13, y si la capa
        // lo rechaza, la app sigue igual.
        try {
            if (Build.VERSION.SDK_INT >= 33
                    && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
                        != android.content.pm.PackageManager.PERMISSION_GRANTED)
                requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, 1);
        } catch (Throwable ignored) {}
        // Primero Leo El config.ini Que Ya Este En La SdCard Y
        // Despues Decido: Si Borraste Los Datos De La App, Tu
        // Fichero Sigue Ahi Y No Hay Que Pedirte Nada Otra Vez.
        Prefs.importaConfig(this);
        boolean carpetaAntes = Prefs.tienePermisoCarpeta(this)
                || Prefs.sp(this).getBoolean("carpetaPedida", false);
        esperandoCarpeta = pideCarpetaSdCard();
        if (carpetaAntes) pideSinOptimizacion();
        // Si Te Mande A Ajustes A Dar El Permiso De La Carpeta,
        // Decido Al Volver: Sin Permiso Aun No Puedo Leer Tu
        // config.ini De La SdCard Y Te Pediria Los Datos En Vano.
        if (!esperandoCarpeta) decideArranque();
    }
    // Con El config.ini Ya Importado: Si Hay Wallet A Minar, Y Si
    // No La Hay Te Abro Config Una Sola Vez Por Apertura.
    private void decideArranque() {
        if (isFinishing()) return;
        Prefs.importaConfig(this);
        if (!Native.ok()) {
            if (!configAvisado) {
                configAvisado = true;
                Toast.makeText(this, "Este Movil No Carga El Minero",
                        Toast.LENGTH_LONG).show();
            }
        } else if (Prefs.wallet(this).isEmpty()) {
            if (!configAvisado) {
                configAvisado = true;
                Toast.makeText(this, "Pon Tu Wallet En Config Y A Minar",
                        Toast.LENGTH_LONG).show();
                configDialog(true);
            }
        } else {
            // La Wallet Llego Del config.ini: El Config Que Te
            // Abri Solo Ya No Hace Falta, Lo Cierro Y A Minar.
            if (configAuto && configDlg != null && configDlg.isShowing())
                configDlg.dismiss();
            boolean corriendo = false;
            try { corriendo = Native.running(); }
            catch (Throwable ignored) {}
            if (!corriendo) MinerService.arranca(this);
        }
    }
    @Override protected void onActivityResult(int req, int res,
                                                Intent data) {
        super.onActivityResult(req, res, data);
        // Vuelves De Ajustes: Con El Permiso Ya Puedo Leer Tu
        // config.ini De La SdCard, Y Sin El Te Pido Los Datos.
        if (req == 77) {
            esperandoCarpeta = false;
            decideArranque();
        }
    }
    @Override public void onRequestPermissionsResult(int req,
            String[] permisos, int[] resultados) {
        super.onRequestPermissionsResult(req, permisos, resultados);
        // Android 8-10: El Permiso De Escritura Es El De La Carpeta.
        if (req == 2) {
            esperandoCarpeta = false;
            decideArranque();
        }
    }
    private void pantallaEntera() {
        // La pantalla entera nunca me tumba la app: si MIUI o lo que sea
        // devuelve nulo, tiro de flags clasicos y a minar.
        try {
            Window w = getWindow();
            if (w == null) return;
            // Fondo negro en la ventana entera: nada de mancha blanca
            // arriba a la izquierda ni en la zona de la camara.
            try {
                w.setBackgroundDrawable(
                    new android.graphics.drawable.ColorDrawable(Color.BLACK));
                w.setStatusBarColor(Color.BLACK);
                w.setNavigationBarColor(Color.BLACK);
                if (w.getDecorView() != null)
                    w.getDecorView().setBackgroundColor(Color.BLACK);
            } catch (Throwable ignored) {}
            w.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
            if (Build.VERSION.SDK_INT >= 28)
                w.getAttributes().layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            View decor = w.getDecorView();
            if (decor == null) return;
            boolean moderno = false;
            if (Build.VERSION.SDK_INT >= 30) {
                try {
                    w.setDecorFitsSystemWindows(false);
                    // En el POCO esto peta por dentro si la decor aun no
                    // existe, por eso va con guarda y no a pelo.
                    WindowInsetsController c = w.getInsetsController();
                    if (c != null) {
                        c.hide(WindowInsets.Type.statusBars()
                            | WindowInsets.Type.navigationBars());
                        c.setSystemBarsBehavior(
                            WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                        moderno = true;
                    }
                } catch (Throwable ignored) {
                    moderno = false;
                }
            }
            if (!moderno) {
                decor.setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
            }
        } catch (Throwable ignored) {
        }
    }
    private void refrescaParar() {
        if (pararBtn == null) return;
        try {
            boolean parado = !Native.ok() || !Native.running()
                    || Native.userPaused();
            pararBtn.setText(parado ? "Reanudar" : "Parar");
        } catch (Throwable ignored) {}
    }
    private void abreUrl(String url) {
        try {
            startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
        } catch (Throwable ignored) {}
    }
    private void confirmaMatar() {
        if (isFinishing()) return;
        try {
            new AlertDialog.Builder(this).setTitle("Matar La App")
                    .setMessage("Deja De Minar Y Se Cierra Del Todo.")
                    .setPositiveButton("Matar", (d, w) -> mataApp())
                    .setNegativeButton("Cancelar", null)
                    .show();
        } catch (Throwable ignored) {}
    }
    private void mataApp() {
        // Primero Paro El Servicio, Que Si Mato El Proceso Sin Mas
        // Android Lo Puede Rearrancar Solo Por Ser Sticky.
        try { stopService(new Intent(this, MinerService.class)); }
        catch (Throwable ignored) {}
        try { finishAndRemoveTask(); }
        catch (Throwable ignored) { finish(); }
        handler.postDelayed(
                () -> Process.killProcess(Process.myPid()), 300);
    }
    private void muestraBarra() {
        refrescaParar();
        if (bar == null) return;
        // En Las Tactiles No Saco La Barra Ni Aunque La Pidan.
        if (pantallaTactil()) { ocultaBarra.run(); return; }
        bar.setVisibility(View.VISIBLE);
        if (barraScroll != null) barraScroll.setVisibility(View.VISIBLE);
        handler.removeCallbacks(ocultaBarra);
        handler.postDelayed(ocultaBarra, 4000);
    }
    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) pantallaEntera();
    }
    // Derecha E Izquierda Un Poco Mas Anchos, Que Se Tocan Mucho.
    private Button btnAncho(String t, View.OnClickListener l) {
        Button b = btn(t, l);
        int dp = (int) (76 * getResources().getDisplayMetrics().density);
        b.setLayoutParams(new LinearLayout.LayoutParams(dp, -2));
        return b;
    }
    private Button btn(String t, View.OnClickListener l) {
        Button b = new Button(this);
        b.setText(t);
        b.setTextSize(13);
        b.setOnClickListener(v -> {
            muestraBarra();
            try { if (Native.ok()) l.onClick(v); } catch (Throwable ignored) {}
        });
        return b;
    }

    // Carpeta Publica SdCard/M8AX-NerdMiner: En Android 11+ Hay Que
    // Dar El Permiso De Todos Los Ficheros En Ajustes, En 8-10 Es
    // El Permiso Normal De Escritura. Solo Lo Pido Una Vez; Sin
    // Permiso La App Mina Igual Guardando En Su Carpeta.
    // True Si Te Mande A Ajustes O Te Pedi El Permiso Y Hay Que
    // Esperar A Que Vuelvas Para Decidir El Arranque.
    private boolean pideCarpetaSdCard() {
        try {
            if (Prefs.tienePermisoCarpeta(this)) return false;
            SharedPreferences p = Prefs.sp(this);
            if (p.getBoolean("carpetaPedida", false)) return false;
            p.edit().putBoolean("carpetaPedida", true).commit();
            Toast.makeText(this,
                    "Da Permiso Para Guardar En SdCard/M8AX-NerdMiner",
                    Toast.LENGTH_LONG).show();
            if (Build.VERSION.SDK_INT >= 30) {
                Intent i = new Intent(
                        Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName()));
                try { startActivityForResult(i, 77); return true; }
                catch (Throwable ignored) {}
                try {
                    startActivityForResult(new Intent(
                            Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION),
                            77);
                    return true;
                } catch (Throwable ignored) {}
            } else {
                requestPermissions(new String[]{
                        Manifest.permission.WRITE_EXTERNAL_STORAGE,
                        Manifest.permission.READ_EXTERNAL_STORAGE}, 2);
                return true;
            }
        } catch (Throwable ignored) {}
        return false;
    }
    // Si Al Volver De Ajustes Ya Hay Permiso Y El Minero Arranco En
    // La Carpeta Interna, Reinicio Para Que Todo Vaya A La SdCard.
    private void revisaCarpetaSdCard() {
        try {
            if (!Prefs.tienePermisoCarpeta(this)) return;
            if (!Native.ok() || !Native.running()) return;
            String enUso = Prefs.sp(this).getString("carpetaEnUso", "");
            String toca = Prefs.carpetaPublica().getAbsolutePath();
            if (enUso != null && !enUso.isEmpty() && !toca.equals(enUso))
                MinerService.arranca(this, "REINICIAR");
        } catch (Throwable ignored) {}
    }
    private void pideSinOptimizacion() {
        try {
            PowerManager pm = getSystemService(PowerManager.class);
            if (pm == null) return;
            if (pm.isIgnoringBatteryOptimizations(getPackageName())) return;
            // Solo una vez en la vida de la app. Si digo que no, no me
            // lo vuelve a pedir en cada arranque.
            SharedPreferences p = Prefs.sp(this);
            if (p.getBoolean("bateriaPedida", false)) return;
            p.edit().putBoolean("bateriaPedida", true).commit();
            Intent i = new Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,
                    Uri.parse("package:" + getPackageName()));
            // En MIUI hay dos apps que responden a esto y Android saca
            // el selector de "Completar accion utilizando". Elijo yo el
            // componente, el de Ajustes, y ya no sale selector.
            if (!lanzaSinSelector(i)) {
                Intent ajustes = new Intent(
                        Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                        Uri.parse("package:" + getPackageName()));
                lanzaSinSelector(ajustes);
            }
        } catch (Throwable ignored) {}
    }
    private boolean lanzaSinSelector(Intent i) {
        try {
            List<ResolveInfo> lista = getPackageManager()
                    .queryIntentActivities(i, 0);
            if (lista == null || lista.isEmpty()) return false;
            ResolveInfo elegido = lista.get(0);
            for (ResolveInfo r : lista) {
                if (r.activityInfo != null
                        && "com.android.settings".equals(r.activityInfo.packageName)) {
                    elegido = r;
                    break;
                }
            }
            if (elegido.activityInfo == null) return false;
            i.setComponent(new ComponentName(elegido.activityInfo.packageName,
                    elegido.activityInfo.name));
            startActivity(i);
            return true;
        } catch (Throwable t) {
            return false;
        }
    }
    private void selectorPantallas() {
        if (!Native.ok() || isFinishing()) return;
        try {
            String[] names = new String[51];
            for (int i = 0; i < 51; i++) {
                String n = null;
                try { n = Native.screenName(i); } catch (Throwable ignored) {}
                names[i] = (i + 1) + " - " + (n == null ? "" : n);
            }
            new AlertDialog.Builder(this).setTitle("Ir A Pantalla")
                    .setItems(names, (d, w) -> {
                        try { Native.goScreen(w); } catch (Throwable ignored) {}
                    }).show();
        } catch (Throwable ignored) {}
    }
    private EditText campo(LinearLayout box, String label, String ayuda,
                           String val, boolean num) {
        return campo(box, label, ayuda, val, num, false);
    }
    private EditText campo(LinearLayout box, String label, String ayuda,
                           String val, boolean num, boolean conSigno) {
        TextView t = new TextView(this); t.setText(label); box.addView(t);
        EditText e = new EditText(this);
        e.setText(val);
        e.setSingleLine(true);
        if (num) e.setInputType(android.text.InputType.TYPE_CLASS_NUMBER
                | (conSigno
                   ? android.text.InputType.TYPE_NUMBER_FLAG_SIGNED : 0));
        box.addView(e);
        ayuda(box, ayuda);
        return e;
    }
    private void ayuda(LinearLayout box, String texto) {
        TextView a = new TextView(this);
        a.setText(texto);
        a.setTextSize(12);
        box.addView(a);
    }
    private void configDialog() { configDialog(false); }
    private void configDialog(boolean auto) {
        if (isFinishing()) return;
        // Si Editaste El config.ini A Mano, Que Config Ensenye
        // Lo Del Fichero Y No Lo Viejo De Las Preferencias.
        Prefs.importaConfig(this);
        configAuto = auto;
        SharedPreferences p;
        try { p = Prefs.sp(this); } catch (Throwable t) { return; }
        if (p == null) return;
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        int pad = 40; box.setPadding(pad, pad, pad, pad);
        EditText wallet = campo(box, "Wallet BTC",
                "Tu Direccion Bitcoin. Si La Dejas Vacia No Minas Para Ti.",
                txt(p, "wallet", ""), false);
        EditText pool = campo(box, "Pool",
                "Servidor De La Pool Stratum. Por Defecto solobtc.nmminer.com.",
                txt(p, "pool", "solobtc.nmminer.com"), false);
        EditText port = campo(box, "Puerto",
                "Puerto De La Pool. El De Por Defecto Es 3333.",
                "" + ent(p, "port", 3333), true);
        EditText worker = campo(box, "Worker",
                "Nombre De Este Movil En La Pool Y En Telegram. "
                + "Se Ve Como Wallet.Worker.",
                txt(p, "worker", "M8AX-Android"), false);
        EditText threads = campo(box, "Hilos",
                "0 = Automatico, Deja 1 Nucleo Libre Para El Movil. "
                + "-1 = Todos Los Nucleos. Un Numero Positivo = Usa "
                + "Exactamente Esos Hilos, Por Ejemplo 4 = 4 Hilos "
                + "( Maximo 256 ). Otro Negativo Se Trata Como 0.",
                "" + ent(p, "threads", 0), true, true);
        EditText horario = campo(box, "Horario",
                "1 = Minar Todo El Tiempo. 2 = Solo De Dia, 8h-20h. "
                + "3 = Solo De Noche, 20h-8h.",
                "" + ent(p, "horario", 1), true);
        EditText tempParar = campo(box, "Parar Si Bateria Pasa De Grados",
                "Minimo 46, Recomendado 50, 0 = Nunca Para Por Calor. "
                + "Si Pones Menos De 46 Se Queda En 46. Pausa 30 "
                + "Minutos Como Minimo Y Hasta Bajar De 45.",
                "" + Prefs.tempParar(this), true);
        EditText webPort = campo(box, "Puerto Web",
                "8080 Por Defecto. 0 = Sin Servidor Web. Se Abre En "
                + "http://IP-Del-Movil:Puerto.",
                "" + ent(p, "webPort", 8080), true);
        EditText webUser = campo(box, "Usuario Web (Opcional)",
                "Usuario Para Entrar En La Web Del Movil. "
                + "Vacio = Sin Clave, Solo Red Local.",
                txt(p, "webUser", ""), false);
        EditText webPass = campo(box, "Clave Web (Opcional)",
                "Clave Para Entrar En La Web Del Movil. "
                + "Si Pones Usuario Y Clave, La Web Los Pide. "
                + "Vacios = No Pide Nada.",
                txt(p, "webPass", ""), false);
        EditText tgToken = campo(box, "Telegram Token (Opcional)",
                "Token De Tu Bot De @BotFather. Vacio = Sin Telegram.",
                txt(p, "tgToken", ""), false);
        EditText tgChat = campo(box, "Telegram Chat Id (Opcional)",
                "Tu Chat Id De Telegram. Sin Token Y Chat Id No Manda Nada.",
                txt(p, "tgChat", ""), false);
        EditText tgMin = campo(box, "Telegram Cada Minutos",
                "Cada Cuanto Manda El Telegram. De 5 A 1440 Minutos.",
                "" + ent(p, "tgMinutes", 120), true);
        CheckBox autoScreen = new CheckBox(this);
        autoScreen.setText("Pantallas Automaticas Cada Minuto");
        autoScreen.setChecked(bol(p, "autoScreen", false));
        box.addView(autoScreen);
        ayuda(box, "Cambia Solo De Pantalla Cada 60 Segundos.");
        CheckBox sonido = new CheckBox(this);
        sonido.setText("Pitidos Hora, Media Y Si Minas Un Bloque");
        // De Siempre Sin Pitidos En Android, Como El config.ini
        // Que Genera El Nativo: Si Los Quieres, Los Marcas Tu.
        sonido.setChecked(bol(p, "sonido", false));
        box.addView(sonido);
        ayuda(box, "Pitidos A La Hora En Punto, A Y Media Y Si Minas "
                + "Un Bloque.");
        CheckBox autostart = new CheckBox(this);
        autostart.setText("Arrancar Al Encender El Movil");
        autostart.setChecked(bol(p, "autostart", true));
        box.addView(autostart);
        ayuda(box, "Al Encender El Movil Arranca Solo Si Hay Wallet Puesta.");
        TextView nota = new TextView(this);
        nota.setText("Minar Calienta Y Gasta Bateria. Mejor Enchufado. "
                + "Parar Por Temperatura: Minimo 46 Grados, "
                + "Recomendado 50, Y 0 = Nunca Para Por Calor. "
                + "Si Pones Menos De 46 Se Queda En 46, Porque "
                + "Reactiva Al Bajar De 45 Y Si No No Arrancaria "
                + "Nunca. Si La Bateria Pasa De Lo Puesto Arriba "
                + "Se Pausa 30 Minutos Como Minimo Y Hasta Bajar "
                + "De 45, Las Dos Cosas, Con Aviso En Pantalla, "
                + "Y Luego Sigue Solo. "
                + "Todo Se Guarda En SdCard/M8AX-NerdMiner.");
        box.addView(nota);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(box);
        try {
        configDlg = new AlertDialog.Builder(this)
                .setTitle("M8AX NerdMiner Android")
                .setView(scroll)
                .setPositiveButton("Guardar Y Minar", (d, w) -> {
                    p.edit()
                        .putString("wallet", wallet.getText().toString().trim())
                        .putString("pool", pool.getText().toString().trim())
                        .putInt("port", num(port, 3333))
                        .putString("worker", worker.getText().toString().trim())
                        .putInt("threads", num(threads, 0))
                        .putInt("horario", Math.max(1, Math.min(3, num(horario, 1))))
                        .putInt("tempParar", num(tempParar, 50) == 0 ? 0
                                : Math.max(46, Math.min(90, num(tempParar, 50))))
                        .putInt("webPort", num(webPort, 8080))
                        .putString("webUser", webUser.getText().toString().trim())
                        .putString("webPass", webPass.getText().toString().trim())
                        .putString("tgToken", tgToken.getText().toString().trim())
                        .putString("tgChat", tgChat.getText().toString().trim())
                        .putInt("tgMinutes", Math.max(5, Math.min(1440, num(tgMin, 120))))
                        .putBoolean("autoScreen", autoScreen.isChecked())
                        .putBoolean("autostart", autostart.isChecked())
                        .putBoolean("sonido", sonido.isChecked())
                        .putBoolean("configDesdeUi", true)
                        .commit();
                    // REINICIAR Aunque No Estuviera Corriendo: Es
                    // Quien Escribe El config.ini Antes De Arrancar
                    // El Nativo, Si No Leia El Fichero Viejo.
                    MinerService.arranca(this, "REINICIAR");
                    Toast.makeText(this, "A Minar", Toast.LENGTH_SHORT).show();
                })
                .setNegativeButton("Cancelar", null)
                .show();
        } catch (Throwable ignored) {}
    }
    private static String txt(SharedPreferences p, String k, String def) {
        try { String v = p.getString(k, def); return v == null ? def : v; }
        catch (Throwable t) { return def; }
    }
    private static int ent(SharedPreferences p, String k, int def) {
        try { return p.getInt(k, def); } catch (Throwable t) { return def; }
    }
    private static boolean bol(SharedPreferences p, String k, boolean def) {
        try { return p.getBoolean(k, def); } catch (Throwable t) { return def; }
    }
    private int num(EditText e, int def) {
        try { return Integer.parseInt(e.getText().toString().trim()); }
        catch (Exception ex) { return def; }
    }
    @Override protected void onResume() {
        super.onResume();
        pantallaEntera();
        revisaCarpetaSdCard();
        // Al Volver A La App Releo El config.ini: Si Diste El
        // Permiso De La Carpeta A Mano En Ajustes O Editaste El
        // Fichero, Arranco Con Lo Que Ponga Ahi Sin Pedirte Nada.
        // Si Estoy Esperando El Permiso, Decido Al Volver De
        // Ajustes, No En Este Primer onResume.
        if (!esperandoCarpeta) decideArranque();
        try {
            if (autoBtn != null)
                autoBtn.setText(Native.ok() && Native.auto() ? "Auto On" : "Auto");
            refrescaParar();
        } catch (Throwable ignored) {}
        arrancaDibujo();
    }
    @Override protected void onPause() {
        paraDibujo();
        super.onPause();
    }
}
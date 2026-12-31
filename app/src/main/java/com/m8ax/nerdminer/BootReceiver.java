package com.m8ax.nerdminer;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

public class BootReceiver extends BroadcastReceiver {
    @Override public void onReceive(Context c, Intent i) {
        // Al encender no reviento nunca: si la capa no deja arrancar el
        // servicio, se arranca a mano desde la app y listo.
        try {
            if (c == null || i == null) return;
            // El config.ini De La SdCard Manda Tambien Al Encender:
            // Lo Importo Antes De Mirar Si Hay Wallet.
            Prefs.importaConfig(c);
            if (Intent.ACTION_BOOT_COMPLETED.equals(i.getAction())
                    && Prefs.autostart(c) && !Prefs.wallet(c).isEmpty()) {
                MinerService.arranca(c);
            }
        } catch (Throwable ignored) {}
    }
}
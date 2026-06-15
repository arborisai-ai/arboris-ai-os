// =============================================================================
// ARBORIS AI OS — BootReceiver.kt
// Ressurreição automática: reinicia o Daemon Imortal após reboot do dispositivo.
// =============================================================================
package ai.arboris.os

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.os.Build
import android.util.Log

class BootReceiver : BroadcastReceiver() {

    companion object {
        private const val TAG = "ArborisBootReceiver"
    }

    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action == Intent.ACTION_BOOT_COMPLETED) {
            Log.i(TAG, "Boot completado — ressuscitando Daemon Arboris...")

            val serviceIntent = Intent(context, ArborisService::class.java)
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                context.startForegroundService(serviceIntent)
            } else {
                context.startService(serviceIntent)
            }

            Log.i(TAG, "Daemon Arboris ressuscitado com sucesso.")
        }
    }
}

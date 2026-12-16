package com.motorgrafico.runtime;

import android.app.ActivityManager;
import android.content.Context;
import android.os.Build;
import android.os.PowerManager;
import android.util.DisplayMetrics;
import android.view.WindowManager;

/** Lê do Android o que {@link DeviceTier} usa: memória, núcleos, GPU (do GameView), tela e temperatura. */
public final class DeviceInfo {
    /** Nome da GPU (GL_RENDERER), preenchido pelo GameView quando a superfície OpenGL é criada. */
    public static volatile String gpu = "";

    private DeviceInfo() {}

    public static DeviceTier.Info read(Context ctx) {
        DeviceTier.Info d = new DeviceTier.Info();
        try {
            ActivityManager am = (ActivityManager) ctx.getSystemService(Context.ACTIVITY_SERVICE);
            ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
            am.getMemoryInfo(mi);
            d.totalRamMb = mi.totalMem / (1024 * 1024);
            d.availRamMb = mi.availMem / (1024 * 1024);
            d.lowRamDevice = am.isLowRamDevice();
        } catch (Exception ignored) {
        }
        d.cores = Runtime.getRuntime().availableProcessors();
        d.gpu = gpu;
        try {
            DisplayMetrics dm = new DisplayMetrics();
            ((WindowManager) ctx.getSystemService(Context.WINDOW_SERVICE)).getDefaultDisplay().getRealMetrics(dm);
            d.screenW = Math.max(dm.widthPixels, dm.heightPixels);
            d.screenH = Math.min(dm.widthPixels, dm.heightPixels);
        } catch (Exception ignored) {
        }
        d.thermal = thermalStatus(ctx);
        return d;
    }

    /** PowerManager.getCurrentThermalStatus() no Android 10+; 0 (normal) antes disso. */
    public static int thermalStatus(Context ctx) {
        if (Build.VERSION.SDK_INT < 29) return 0;
        try {
            PowerManager pm = (PowerManager) ctx.getSystemService(Context.POWER_SERVICE);
            return (Integer) PowerManager.class.getMethod("getCurrentThermalStatus").invoke(pm);
        } catch (Exception e) {
            return 0;
        }
    }
}

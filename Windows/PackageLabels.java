import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.os.Looper;
import java.io.PrintWriter;
import java.io.OutputStreamWriter;
import java.util.List;

/** Short-lived, read-only label query for the authorized ADB shell.
 * No app installation, persistent services, permissions or network calls.
 */
public final class PackageLabels {
    @SuppressWarnings("deprecation")
    public static void main(String[] args) throws Exception {
        if (Looper.getMainLooper() == null) Looper.prepareMainLooper();
        // app_process has no Activity. If the system context is unavailable
        // on a particular Android build, the PC falls back to package IDs.
        Class<?> thread = Class.forName("android.app.ActivityThread");
        Object instance = thread.getMethod("systemMain").invoke(null);
        Context context = (Context) thread.getMethod("getSystemContext").invoke(instance);
        PackageManager pm = context.getPackageManager();
        PrintWriter writer = new PrintWriter(new OutputStreamWriter(System.out, "UTF-8"));
        List<ApplicationInfo> apps = pm.getInstalledApplications(0);
        for (ApplicationInfo app : apps) {
            try {
                String title = pm.getApplicationLabel(app).toString()
                    .replaceAll("[\\p{Cc}\\p{Cf}\\p{Zl}\\p{Zp}]+", " ").trim();
                if (title.length() > 0 && title.length() <= 200 && !title.equals(app.packageName)) {
                    writer.println("HB_LABEL\t" + app.packageName + "\t" + title);
                }
            } catch (RuntimeException ignored) {
                // A missing resource in one package must not discard the rest.
            }
        }
        writer.flush();
        System.exit(0);
    }
}

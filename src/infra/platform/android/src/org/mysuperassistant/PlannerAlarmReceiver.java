package org.mysuperassistant;

import android.Manifest;
import android.app.Activity;
import android.app.AlarmManager;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.database.sqlite.SQLiteDatabase;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import java.time.Instant;
import java.time.LocalDateTime;
import java.time.ZoneId;
import java.time.ZoneOffset;
import org.json.JSONArray;
import org.json.JSONObject;

/** Системная доставка из локальной базы без запуска Qt или сети. */
public final class PlannerAlarmReceiver extends BroadcastReceiver {
    private static final String PREFERENCES = "msa_planner_alarms";
    private static final String CHANNEL = "msa_planner";
    private static final long DELIVERY_WINDOW_SECONDS = 300;
    private static final int NOTIFICATION_PERMISSION_REQUEST = 831;

    private static SharedPreferences preferences(Context context) {
        return context.getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE);
    }

    private static PendingIntent pending(Context context, String database, String uuid, long due) {
        Intent intent = new Intent(context, PlannerAlarmReceiver.class);
        intent.setData(new Uri.Builder().scheme("msa").authority("planner")
            .appendQueryParameter("database", database).appendQueryParameter("uuid", uuid).build());
        intent.putExtra("database", database);
        intent.putExtra("uuid", uuid);
        intent.putExtra("due", due);
        return PendingIntent.getBroadcast(context, 0, intent,
            PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
    }

    /** Возвращает причину недоступности, не выдавая сохранение за готовую доставку. */
    public static String replace(Context context, String database, String zone, String encoded) {
        try {
            JSONArray desired = new JSONArray(encoded);
            SharedPreferences storage = preferences(context);
            JSONObject state = new JSONObject().put("zone", zone).put("entries", desired);
            JSONArray previous = new JSONObject(storage.getString(database, "{\"entries\":[]}"))
                .getJSONArray("entries");
            AlarmManager alarms = (AlarmManager) context.getSystemService(Context.ALARM_SERVICE);
            for (int index = 0; index < previous.length(); ++index) {
                JSONObject entry = previous.getJSONObject(index);
                alarms.cancel(pending(context, database, entry.getString("uuid"), 0));
            }
            if (!storage.edit().putString(database, state.toString()).commit()) {
                return "Не удалось сохранить системное расписание Android.";
            }
            if (desired.length() == 0) { return ""; }
            NotificationManager notifications = (NotificationManager) context.getSystemService(Context.NOTIFICATION_SERVICE);
            notifications.createNotificationChannel(new NotificationChannel(CHANNEL,
                "Напоминания планировщика", NotificationManager.IMPORTANCE_HIGH));
            if (Build.VERSION.SDK_INT >= 33 && context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
                != PackageManager.PERMISSION_GRANTED) {
                if (context instanceof Activity && !storage.getBoolean("asked_notifications", false)) {
                    storage.edit().putBoolean("asked_notifications", true).apply();
                    ((Activity) context).runOnUiThread(() -> ((Activity) context).requestPermissions(
                        new String[]{Manifest.permission.POST_NOTIFICATIONS}, NOTIFICATION_PERMISSION_REQUEST));
                }
                return "Разрешите уведомления приложения в настройках Android.";
            }
            if (!notifications.areNotificationsEnabled()) { return "Уведомления приложения отключены в Android."; }
            if (Build.VERSION.SDK_INT >= 31 && !alarms.canScheduleExactAlarms()) {
                if (context instanceof Activity && !storage.getBoolean("asked_alarms", false)) {
                    storage.edit().putBoolean("asked_alarms", true).apply();
                    ((Activity) context).runOnUiThread(() -> context.startActivity(new Intent(
                        Settings.ACTION_REQUEST_SCHEDULE_EXACT_ALARM, Uri.parse("package:" + context.getPackageName()))));
                }
                return "Разрешите приложению будильники и напоминания в настройках Android.";
            }
            for (int index = 0; index < desired.length(); ++index) {
                JSONObject entry = desired.getJSONObject(index);
                long due = entry.getLong("due");
                alarms.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, Math.max(System.currentTimeMillis(), due * 1000),
                    pending(context, database, entry.getString("uuid"), due));
            }
            return "";
        } catch (Exception exception) {
            return "Android не разрешил постановку напоминаний; данные сохранены на устройстве.";
        }
    }

    private static boolean deliverPending(Context context, String database) {
        NotificationManager notifications = (NotificationManager) context.getSystemService(Context.NOTIFICATION_SERVICE);
        if (!notifications.areNotificationsEnabled()) { return false; }
        if (Build.VERSION.SDK_INT >= 33 && context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
            != PackageManager.PERMISSION_GRANTED) { return false; }
        try (SQLiteDatabase store = SQLiteDatabase.openDatabase(database, null, SQLiteDatabase.OPEN_READWRITE);
            Cursor pending = store.rawQuery("SELECT delivery.uuid, delivery.due, delivery.title FROM replica_delivery delivery "
                + "JOIN replica_notification notification ON notification.uuid=delivery.uuid "
                + "JOIN replica_records record ON record.uuid=delivery.uuid JOIN reminders reminder ON record.kind='reminder' AND record.local_id=reminder.identifier "
                + "WHERE delivery.shown=0 AND notification.enabled=1", null)) {
            while (pending.moveToNext()) {
                int icon = context.getApplicationInfo().icon;
                Notification notification = new Notification.Builder(context, CHANNEL)
                    .setSmallIcon(icon == 0 ? android.R.drawable.ic_dialog_info : icon)
                    .setContentTitle("MySuperAssistant").setContentText(pending.getString(2))
                    .setCategory(Notification.CATEGORY_REMINDER).setAutoCancel(true).build();
                notifications.notify(database + ":" + pending.getString(0) + ":" + pending.getLong(1), 1, notification);
                store.execSQL("UPDATE replica_delivery SET shown=1 WHERE uuid=? AND due=?", new Object[]{pending.getString(0), pending.getLong(1)});
            }
            return true;
        } catch (Exception exception) { return false; }
    }

    @Override public void onReceive(Context context, Intent intent) {
        if (intent.getStringExtra("database") == null) {
            for (String database : preferences(context).getAll().keySet()) {
                if (!database.startsWith("/")) { continue; }
                try {
                    JSONObject state = new JSONObject(preferences(context).getString(database, "{}"));
                    replace(context, database, state.getString("zone"), state.getJSONArray("entries").toString());
                } catch (Exception ignored) { /* Сохранённое расписание проверяется при следующем запуске. */ }
            }
            return;
        }
        String database = intent.getStringExtra("database");
        String uuid = intent.getStringExtra("uuid");
        long expected = intent.getLongExtra("due", -1);
        try {
            JSONObject schedule = new JSONObject(preferences(context).getString(database, "{}"));
            ZoneId zone = ZoneId.of(schedule.getString("zone"));
            if (uuid.startsWith("delivery-")) {
                boolean delivered = deliverPending(context, database);
                JSONArray entries = schedule.getJSONArray("entries");
                JSONArray updated = new JSONArray();
                for (int index = 0; index < entries.length(); ++index) {
                    JSONObject entry = entries.getJSONObject(index);
                    if (!uuid.equals(entry.getString("uuid"))) { updated.put(entry); }
                    else if (!delivered) { entry.put("due", Instant.now().getEpochSecond() + 60); updated.put(entry); }
                }
                replace(context, database, zone.getId(), updated.toString());
                return;
            }

            boolean show = false;
            String title = "";
            long next = -1;
            try (SQLiteDatabase store = SQLiteDatabase.openDatabase(database, null, SQLiteDatabase.OPEN_READWRITE)) {
                store.execSQL("PRAGMA busy_timeout=5000");
                store.beginTransaction();
                try (Cursor cursor = store.rawQuery("SELECT reminder.identifier, reminder.title, reminder.kind, reminder.due_at, reminder.interval_minutes, reminder.status "
                    + "FROM reminders reminder JOIN replica_records record ON record.kind='reminder' AND record.local_id=reminder.identifier "
                    + "JOIN replica_notification notification ON notification.uuid=record.uuid WHERE record.uuid=? AND notification.enabled=1",
                    new String[]{uuid})) {
                    if (!cursor.moveToFirst()) { return; }
                    long identifier = cursor.getLong(0);
                    title = cursor.getString(1);
                    String kind = cursor.getString(2);
                    long civil = cursor.getLong(3);
                    long absolute = LocalDateTime.ofEpochSecond(civil, 0, ZoneOffset.UTC).atZone(zone).toEpochSecond();
                    long now = Instant.now().getEpochSecond();
                    if (absolute != expected || absolute > now || "Place".equals(kind)) { return; }
                    if ("Timed".equals(kind)) {
                        if (cursor.getInt(5) != 0) { return; }
                        show = now - absolute <= DELIVERY_WINDOW_SECONDS;
                        store.execSQL("UPDATE reminders SET status=? WHERE identifier=?", new Object[]{show ? 1 : 2, identifier});
                    } else {
                        show = true;
                        long interval = Math.multiplyExact(cursor.getLong(4), 60);
                        long nextCivil = LocalDateTime.now(zone).toEpochSecond(ZoneOffset.UTC) + interval;
                        next = LocalDateTime.ofEpochSecond(nextCivil, 0, ZoneOffset.UTC).atZone(zone).toEpochSecond();
                        store.execSQL("UPDATE reminders SET due_at=? WHERE identifier=?", new Object[]{nextCivil, identifier});
                    }
                    if (show) {
                        store.execSQL("INSERT OR IGNORE INTO replica_delivery(uuid, due, title) VALUES (?, ?, ?)",
                            new Object[]{uuid, civil, title});
                    }
                    // При следующем открытии capture фиксирует изменение в журнале обмена.
                    store.setTransactionSuccessful();
                } finally { store.endTransaction(); }
            }
            boolean delivered = !show || deliverPending(context, database);
            JSONArray entries = schedule.getJSONArray("entries");
            JSONArray updated = new JSONArray();
            for (int index = 0; index < entries.length(); ++index) {
                JSONObject entry = entries.getJSONObject(index);
                if (!uuid.equals(entry.getString("uuid"))) { updated.put(entry); }
                else if (next >= 0) { entry.put("due", next); updated.put(entry); }
            }
            if (!delivered) {
                updated.put(new JSONObject().put("uuid", "delivery-" + uuid).put("title", title)
                    .put("due", Instant.now().getEpochSecond() + 60));
            }
            replace(context, database, zone.getId(), updated.toString());
        } catch (Exception ignored) {
            // Сбой не открывает UI и не запускает сеть; база остаётся источником восстановления.
        }
    }
}

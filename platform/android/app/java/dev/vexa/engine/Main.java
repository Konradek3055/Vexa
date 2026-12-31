// The part of the app that only Java can do: the keyboard, the file chooser, the edges of the screen. Everything else is C++ (../main.cpp).
package dev.vexa.engine;

import android.app.NativeActivity;
import android.app.PendingIntent;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageInstaller;
import android.database.Cursor;
import android.graphics.Rect;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;

public class Main extends NativeActivity {
    static { System.loadLibrary("vxapp"); }

    private static final int OPEN = 1, SAVE = 2;
    private static final String INSTALLED = "dev.vexa.engine.INSTALLED";
    private Typing typing;
    private String saving;

    static native void typed(String text);
    static native void key(int code);
    static native void picked(String path);
    static native void edges(int left, int top, int right, int bottom);

    /** An invisible field: the keyboard writes into it, the text goes to the engine. */
    private static final class Typing extends View {
        Typing(Context c) { super(c); setFocusable(true); setFocusableInTouchMode(true); }
        @Override public boolean onCheckIsTextEditor() { return true; }
        @Override public InputConnection onCreateInputConnection(EditorInfo info) {
            info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD;
            info.imeOptions = EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_ACTION_NONE;
            return new BaseInputConnection(this, false) {
                private String composing = "";
                private void replace(String now) {                  // what the keyboard is still changing
                    int same = 0;
                    while (same < composing.length() && same < now.length() && composing.charAt(same) == now.charAt(same)) same++;
                    for (int i = composing.codePointCount(same, composing.length()); i > 0; i--) key(KeyEvent.KEYCODE_DEL);
                    if (same < now.length()) typed(now.substring(same));
                }
                @Override public boolean commitText(CharSequence t, int pos) {
                    replace(t.toString());
                    composing = "";
                    return true;
                }
                @Override public boolean setComposingText(CharSequence t, int pos) { replace(t.toString()); composing = t.toString(); return true; }
                @Override public boolean finishComposingText() { composing = ""; return true; }
                @Override public boolean deleteSurroundingText(int before, int after) {
                    composing = "";
                    for (int i = 0; i < Math.min(before, 256); i++) key(KeyEvent.KEYCODE_DEL);
                    for (int i = 0; i < Math.min(after, 256); i++) key(KeyEvent.KEYCODE_FORWARD_DEL);
                    return true;
                }
                @Override public boolean performEditorAction(int action) { key(KeyEvent.KEYCODE_ENTER); return true; }
                @Override public boolean sendKeyEvent(KeyEvent e) {
                    if (e.getAction() != KeyEvent.ACTION_DOWN) return true;
                    composing = "";
                    final int c = e.getUnicodeChar();
                    if (c >= 32) typed(new String(Character.toChars(c)));
                    else key(e.getKeyCode());
                    return true;
                }
            };
        }
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        typing = new Typing(this);
        addContentView(typing, new ViewGroup.LayoutParams(1, 1));
        final View root = getWindow().getDecorView();
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            root.setOnApplyWindowInsetsListener((v, in) -> {
                final android.graphics.Insets i = in.getInsets(WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
                edges(i.left, i.top, i.right, i.bottom);
                return v.onApplyWindowInsets(in);
            });
        } else {
            root.getViewTreeObserver().addOnGlobalLayoutListener(() -> {
                final Rect r = new Rect();
                root.getWindowVisibleDisplayFrame(r);
                edges(0, 0, 0, Math.max(0, root.getHeight() - r.bottom));
            });
        }
        // thumbs rest at both edges of a game: there a pull inwards is not "back" (the system grants 200 dp of each edge)
        if (Build.VERSION.SDK_INT >= 29) root.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            final int d = (int) (200 * getResources().getDisplayMetrics().density), e = (int) (48 * getResources().getDisplayMetrics().density);
            v.setSystemGestureExclusionRects(java.util.Arrays.asList(new Rect(0, b - t - d, e, b - t), new Rect(r - l - e, b - t - d, r - l, b - t)));
        });
        hideBars();
    }

    @Override public void onWindowFocusChanged(boolean has) { super.onWindowFocusChanged(has); if (has) hideBars(); }

    @SuppressWarnings("deprecation")
    private void hideBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            final WindowInsetsController c = getWindow().getInsetsController();
            if (c != null) { c.hide(WindowInsets.Type.systemBars()); c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE); }
        } else getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    // ---- called by the engine, from its own thread
    void keyboard(final boolean show) {
        runOnUiThread(() -> {
            final InputMethodManager m = (InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
            if (show) { typing.requestFocus(); m.showSoftInput(typing, 0); }
            else m.hideSoftInputFromWindow(typing.getWindowToken(), 0);
        });
    }

    /** 0 turns with the phone, also when its rotation is locked; 1 always lying; 2 always standing. */
    void turn(final int how) {
        runOnUiThread(() -> setRequestedOrientation(how == 1 ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE : how == 2 ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT : ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR));
    }

    /** The engine cannot go on: say why, then close. */
    void sorry(final String why) {
        runOnUiThread(() -> new android.app.AlertDialog.Builder(this).setTitle("VX Engine cannot start").setMessage(why).setCancelable(false).setPositiveButton("Close", (d, w) -> finish()).show());
    }

    void choose() {
        runOnUiThread(() -> {
            final Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            try { startActivityForResult(i, OPEN); } catch (Exception e) { picked("!This phone has no file chooser"); }
        });
    }

    void export(final String path) {
        runOnUiThread(() -> {
            saving = path;
            final Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType(path.endsWith(".mp4") ? "video/mp4" : path.endsWith(".gif") ? "image/gif" : "application/octet-stream").putExtra(Intent.EXTRA_TITLE, new File(path).getName());
            try { startActivityForResult(i, SAVE); } catch (Exception e) { picked("!This phone has no file chooser"); }
        });
    }

    /** The update of this app: the system shows what it is and asks. */
    void install(final String path) {
        if (!getPackageManager().canRequestPackageInstalls()) {
            picked("!Allow VX Engine to install updates, then press Update again");
            runOnUiThread(() -> { try { startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + getPackageName()))); } catch (Exception e) { picked("!" + e.getMessage()); } });
            return;
        }
        new Thread(() -> {
            try {
                final PackageInstaller all = getPackageManager().getPackageInstaller();
                final PackageInstaller.SessionParams p = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
                p.setAppPackageName(getPackageName());
                final int id = all.createSession(p);
                try (PackageInstaller.Session s = all.openSession(id)) {
                    try (InputStream in = new FileInputStream(path); OutputStream out = s.openWrite("update", 0, new File(path).length())) { pour(in, out); s.fsync(out); }
                    final Intent back = new Intent(this, Main.class).setAction(INSTALLED);
                    s.commit(PendingIntent.getActivity(this, id, back, PendingIntent.FLAG_UPDATE_CURRENT | (Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0)).getIntentSender());
                }
            } catch (Exception e) { picked("!" + e.getMessage()); }
        }).start();
    }

    /** What the system says about the update: first it wants to ask the user. */
    @SuppressWarnings("deprecation")
    @Override protected void onNewIntent(Intent i) {
        super.onNewIntent(i);
        if (!INSTALLED.equals(i.getAction())) return;
        final int how = i.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
        if (how == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            final Intent ask = i.getParcelableExtra(Intent.EXTRA_INTENT);
            if (ask != null) try { startActivity(ask); } catch (Exception e) { picked("!" + e.getMessage()); }
        } else if (how != PackageInstaller.STATUS_SUCCESS && how != PackageInstaller.STATUS_FAILURE_ABORTED) picked("!" + i.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE));
    }

    /** Loads an address into a file: "" or what went wrong. Called from any thread of the engine. */
    static String load(String address, String file, long most) {
        HttpURLConnection c = null;
        try {
            final URL u = new URL(address);
            if (!"https".equals(u.getProtocol())) return "This address cannot be loaded";
            c = (HttpURLConnection) u.openConnection();
            c.setConnectTimeout(12000); c.setReadTimeout(30000);
            c.setRequestProperty("User-Agent", "Vexa");
            final int code = c.getResponseCode();                        // follows redirects, but never from https to http
            if (code == 404) return "The server does not have this file";
            if (code != 200) return "The server answered with error " + code;
            long all = 0;
            try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(file)) {
                final byte[] b = new byte[1 << 16];
                for (int n; (n = in.read(b)) > 0; ) { all += n; if (all > most) return "The file is too large"; out.write(b, 0, n); }
            }
            return "";
        } catch (java.net.UnknownHostException | java.net.ConnectException e) { return "No connection to the internet";
        } catch (Exception e) { return "The connection was interrupted";
        } finally { if (c != null) c.disconnect(); }
    }

    /** Where this app lies: it is the player of the games it exports. */
    String self() { return getPackageCodePath(); }

    String clipboard() {
        final ClipData c = ((ClipboardManager) getSystemService(CLIPBOARD_SERVICE)).getPrimaryClip();
        final CharSequence t = c == null || c.getItemCount() == 0 ? null : c.getItemAt(0).coerceToText(this);
        return t == null ? "" : t.toString();
    }

    void copy(String text) { ((ClipboardManager) getSystemService(CLIPBOARD_SERVICE)).setPrimaryClip(ClipData.newPlainText("VX Engine", text)); }

    @Override protected void onActivityResult(int what, int result, Intent data) {
        super.onActivityResult(what, result, data);
        if (result != RESULT_OK || data == null) return;
        new Thread(() -> {
            try {
                if (what == SAVE && saving != null) {
                    try (InputStream in = new FileInputStream(saving); OutputStream out = getContentResolver().openOutputStream(data.getData(), "wt")) { pour(in, out); }
                    picked("!Saved");
                } else if (what == OPEN) {
                    if (data.getClipData() != null) for (int i = 0; i < data.getClipData().getItemCount(); i++) take(data.getClipData().getItemAt(i).getUri());
                    else if (data.getData() != null) take(data.getData());
                }
            } catch (Exception e) { picked("!" + e.getMessage()); }
        }).start();
    }

    private void take(Uri u) throws Exception {
        String name = null;
        try (Cursor c = getContentResolver().query(u, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) { if (c != null && c.moveToFirst()) name = c.getString(0); }
        // the name comes from another app: only its last part, only harmless characters
        name = name == null ? "file" : new File(name).getName().replaceAll("[^\\p{L}\\p{N} ._()-]", "_");
        if (name.startsWith(".")) name = "_" + name;
        final File dir = new File(getCacheDir(), "import");
        dir.mkdirs();
        final File f = new File(dir, name);
        try (InputStream in = getContentResolver().openInputStream(u); OutputStream out = new FileOutputStream(f)) { pour(in, out); }
        picked(f.getPath());
    }

    private static void pour(InputStream in, OutputStream out) throws Exception {
        final byte[] b = new byte[1 << 16];
        for (int n; (n = in.read(b)) > 0; ) out.write(b, 0, n);
    }
}

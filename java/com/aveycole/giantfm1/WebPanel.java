// Giant FM-1: the old PC's web browser. An Android WebView on a private virtual display whose Surface feeds a
// SurfaceTexture: the native code shows that texture (GL_TEXTURE_EXTERNAL_OES) on the PC's screen. The native side calls
// in from its render thread: create() once, update() each frame, and touch / scroll / type / back / home as the laser,
// the mallets and the glass keyboard work it. Everything that touches the WebView runs on the UI thread.
package com.aveycole.giantfm1;

import android.app.Activity;
import android.app.Presentation;
import android.content.Context;
import android.graphics.Color;
import android.graphics.SurfaceTexture;
import android.hardware.display.DisplayManager;
import android.hardware.display.VirtualDisplay;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.View;
import android.view.ViewGroup;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.FrameLayout;
import org.json.JSONObject;

public class WebPanel {
    static final String TAG = "GiantFM1";
    static final String HOME = "https://www.google.com/";
    final Activity act;
    final int w, h;
    final Handler ui = new Handler(Looper.getMainLooper());
    final SurfaceTexture st;
    final Surface surf;
    VirtualDisplay vd;
    Presentation pres;
    FrameLayout root;
    WebView web;
    View custom;                  // a video gone full screen
    WebChromeClient.CustomViewCallback customCb;
    volatile boolean frameReady, wantKeys, loading;
    volatile String url = HOME;
    long downTime;

    // (render thread) tex: a GL_TEXTURE_EXTERNAL_OES texture made on the render thread's context
    public static WebPanel create(Activity a, int tex, int w, int h) { return new WebPanel(a, tex, w, h); }

    WebPanel(Activity a, int tex, int w, int h) {
        act = a; this.w = w; this.h = h;
        st = new SurfaceTexture(tex);
        st.setDefaultBufferSize(w, h);
        st.setOnFrameAvailableListener(t -> frameReady = true, ui);
        surf = new Surface(st);
        ui.post(this::build);
    }

    void build() {
        try {
            DisplayManager dm = (DisplayManager) act.getSystemService(Context.DISPLAY_SERVICE);
            vd = dm.createVirtualDisplay("GiantFM1-PC", w, h, 240, surf, 0);   // (private to the app: needs no permission)
            pres = new Presentation(act, vd.getDisplay());
            root = new FrameLayout(pres.getContext());
            root.setBackgroundColor(Color.WHITE);
            web = new WebView(pres.getContext());
            WebSettings s = web.getSettings();
            s.setJavaScriptEnabled(true);
            s.setDomStorageEnabled(true);
            s.setMediaPlaybackRequiresUserGesture(false);
            s.setUseWideViewPort(true);
            s.setLoadWithOverviewMode(true);
            s.setSupportZoom(false);
            web.setBackgroundColor(Color.WHITE);
            web.setWebViewClient(new WebViewClient() {
                @Override public void onPageStarted(WebView v, String u, android.graphics.Bitmap f) { url = u; loading = true; }
                @Override public void onPageFinished(WebView v, String u) { url = u; loading = false; }
            });
            web.setWebChromeClient(new WebChromeClient() {
                @Override public void onShowCustomView(View v, CustomViewCallback cb) {
                    hideCustom();
                    custom = v; customCb = cb;
                    root.addView(v, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
                }
                @Override public void onHideCustomView() { hideCustom(); }
            });
            root.addView(web, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            pres.setContentView(root);
            pres.show();
            web.loadUrl(HOME);
            Log.i(TAG, "web: up, " + w + "x" + h);
        } catch (Throwable e) { Log.e(TAG, "web: didn't start", e); }
    }

    void hideCustom() {
        if (custom == null) return;
        root.removeView(custom);
        custom = null;
        if (customCb != null) customCb.onCustomViewHidden();
        customCb = null;
    }

    // (render thread, its context current) the newest frame into the texture
    public void update() {
        if (frameReady) { frameReady = false; try { st.updateTexImage(); } catch (Throwable e) { } }
    }

    // a touch at u, v (0..1 across, down): action 0 down, 1 up, 2 move
    public void touch(int action, float u, float v) {
        final float x = u * w, y = v * h;
        ui.post(() -> {
            if (web == null) return;
            long now = SystemClock.uptimeMillis();
            if (action == MotionEvent.ACTION_DOWN) downTime = now;
            MotionEvent e = MotionEvent.obtain(downTime, now, action, x, y, 0);
            e.setSource(InputDevice.SOURCE_TOUCHSCREEN);
            root.dispatchTouchEvent(e);
            e.recycle();
            if (action == MotionEvent.ACTION_UP)   // a text box tapped: the keyboard comes up
                ui.postDelayed(() -> {
                    WebView.HitTestResult r = web.getHitTestResult();
                    if (r != null && r.getType() == WebView.HitTestResult.EDIT_TEXT_TYPE) wantKeys = true;
                }, 150);
        });
    }

    public void scroll(int dy) {
        ui.post(() -> { if (web != null && custom == null) web.evaluateJavascript("window.scrollBy(0," + dy + ")", null); });
    }

    // typing: text as it is, or a key: 1 backspace, 2 enter. Straight into the page's focused box, by script: the
    // browser's window never has the input focus (the headset's app does), so key events would be dropped
    public void type(String text, int key) {
        final String js;
        if (key == 1)
            js = "(function(){var e=document.activeElement;if(!e)return;"
               + "if(!document.execCommand('delete')&&'value' in e){e.value=e.value.slice(0,-1);e.dispatchEvent(new Event('input',{bubbles:true}));}})()";
        else if (key == 2)
            js = "(function(){var e=document.activeElement;if(!e)return;"
               + "var o={key:'Enter',code:'Enter',keyCode:13,which:13,bubbles:true,cancelable:true};"
               + "var go=e.dispatchEvent(new KeyboardEvent('keydown',o));e.dispatchEvent(new KeyboardEvent('keypress',o));e.dispatchEvent(new KeyboardEvent('keyup',o));"
               + "if(go&&e.form){if(e.form.requestSubmit)e.form.requestSubmit();else e.form.submit();}})()";
        else
            js = "(function(s){var e=document.activeElement;if(!e)return;"
               + "if(!document.execCommand('insertText',false,s)&&'value' in e){e.value+=s;e.dispatchEvent(new Event('input',{bubbles:true}));}})("
               + JSONObject.quote(text) + ")";
        ui.post(() -> { if (web != null) web.evaluateJavascript(js, null); });
    }

    public void back() {
        ui.post(() -> {
            if (web == null) return;
            if (custom != null) { hideCustom(); return; }
            if (web.canGoBack()) web.goBack();
        });
    }
    public void home() { ui.post(() -> { if (web != null) { hideCustom(); web.loadUrl(HOME); } }); }
    public void reload() { ui.post(() -> { if (web != null) web.reload(); }); }

    // whether a text box was just tapped (cleared by asking)
    public boolean takeWantKeys() { boolean k = wantKeys; wantKeys = false; return k; }
    public boolean loading() { return loading; }
}

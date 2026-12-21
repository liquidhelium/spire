package org.spire.game;

import android.animation.ValueAnimator;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.os.Build;
import android.os.Bundle;
import android.view.DisplayCutout;
import android.view.View;
import android.view.WindowInsets;
import org.cocos2dx.lib.Cocos2dxActivity;

public final class SpireActivity extends Cocos2dxActivity {
    private static native void displayChanged(int left, int bottom, int right, int top, boolean reducedMotion);
    private static native void trimTextures();

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        View surface = getGLSurfaceView();
        if (surface == null) return; // Cocos finishes duplicate launcher activities.
        setEnableAudioFocusGain(true);
        setKeepScreenOn(true);
        surface.setOnApplyWindowInsetsListener((view, insets) -> {
            updateDisplay(insets);
            return insets;
        });
        surface.requestApplyInsets();
    }

    // Clipboard access is explicit, never triggered by lobby refresh.
    private static String readAddress() {
        ClipboardManager clipboard = getContext().getSystemService(ClipboardManager.class);
        try {
            ClipData clip = clipboard.getPrimaryClip();
            if (clip == null || clip.getItemCount() == 0) return "";
            CharSequence text = clip.getItemAt(0).getText();
            return text != null && text.length() <= 64 ? text.toString() : "";
        } catch (SecurityException denied) {
            return "";
        }
    }

    private static boolean copyAddress(String address) {
        ClipboardManager clipboard = getContext().getSystemService(ClipboardManager.class);
        try {
            clipboard.setPrimaryClip(ClipData.newPlainText("Spire", address));
            return true;
        } catch (SecurityException denied) {
            return false;
        }
    }

    private void updateDisplay(WindowInsets insets) {
        int left = insets.getSystemWindowInsetLeft();
        int bottom = insets.getSystemWindowInsetBottom();
        int right = insets.getSystemWindowInsetRight();
        int top = insets.getSystemWindowInsetTop();
        if (Build.VERSION.SDK_INT >= 28) {
            DisplayCutout cutout = insets.getDisplayCutout();
            if (cutout != null) {
                left = Math.max(left, cutout.getSafeInsetLeft());
                bottom = Math.max(bottom, cutout.getSafeInsetBottom());
                right = Math.max(right, cutout.getSafeInsetRight());
                top = Math.max(top, cutout.getSafeInsetTop());
            }
        }
        if (Build.VERSION.SDK_INT >= 29) {
            android.graphics.Insets gestures = insets.getSystemGestureInsets();
            left = Math.max(left, gestures.left);
            right = Math.max(right, gestures.right);
            bottom = Math.max(bottom, gestures.bottom);
        }
        final int l = left, b = bottom, r = right, t = top;
        boolean reduced = Build.VERSION.SDK_INT >= 26 && !ValueAnimator.areAnimatorsEnabled();
        runOnGLThread(() -> displayChanged(l, b, r, t, reduced));
    }

    @Override public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        if (getGLSurfaceView() != null) runOnGLThread(SpireActivity::trimTextures);
    }
}

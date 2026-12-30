package ct07;
import android.view.*;
// One detached root view. No native surface, panels or status/navigation bars.
@SuppressWarnings("deprecation")
final class Screen extends Window {
    View content;
    Screen(android.content.Context base) { super(base); }

    public void takeSurface(SurfaceHolder.Callback2 a0) {}
    public void takeInputQueue(InputQueue.Callback a0) {}
    public boolean isFloating() { return false; }
    public void setContentView(int a0) { throw new UnsupportedOperationException("XML layout"); }
    public void setContentView(View a0) { content = a0; }
    public void setContentView(View a0, ViewGroup.LayoutParams a1) { content = a0; }
    public void addContentView(View a0, ViewGroup.LayoutParams a1) {
        throw new UnsupportedOperationException("multiple roots");
    }
    public View getCurrentFocus() { return content; }
    public LayoutInflater getLayoutInflater() { return null; }
    public void setTitle(java.lang.CharSequence a0) {}
    public void setTitleColor(int a0) {}
    public void openPanel(int a0, KeyEvent a1) {}
    public void closePanel(int a0) {}
    public void togglePanel(int a0, KeyEvent a1) {}
    public void invalidatePanelMenu(int a0) {}
    public boolean performPanelShortcut(int a0, int a1, KeyEvent a2, int a3) { return false; }
    public boolean performPanelIdentifierAction(int a0, int a1, int a2) { return false; }
    public void closeAllPanels() {}
    public boolean performContextMenuIdentifierAction(int a0, int a1) { return false; }
    public void onConfigurationChanged(android.content.res.Configuration a0) {}
    public void setBackgroundDrawable(android.graphics.drawable.Drawable a0) {}
    public void setFeatureDrawableResource(int a0, int a1) {}
    public void setFeatureDrawableUri(int a0, android.net.Uri a1) {}
    public void setFeatureDrawable(int a0, android.graphics.drawable.Drawable a1) {}
    public void setFeatureDrawableAlpha(int a0, int a1) {}
    public void setFeatureInt(int a0, int a1) {}
    public void takeKeyEvents(boolean a0) {}
    public boolean superDispatchKeyEvent(KeyEvent a0) { return content.dispatchKeyEvent(a0); }
    public boolean superDispatchKeyShortcutEvent(KeyEvent a0) { return false; }
    public boolean superDispatchTouchEvent(MotionEvent a0) { return false; }
    public boolean superDispatchTrackballEvent(MotionEvent a0) { return false; }
    public boolean superDispatchGenericMotionEvent(MotionEvent a0) { return false; }
    public View getDecorView() { return content; }
    public View peekDecorView() { return content; }
    public android.os.Bundle saveHierarchyState() { return null; }
    public void restoreHierarchyState(android.os.Bundle a0) {}
    public void onActive() {}
    public void setChildDrawable(int a0, android.graphics.drawable.Drawable a1) {}
    public void setChildInt(int a0, int a1) {}
    public boolean isShortcutKey(int a0, KeyEvent a1) { return false; }
    public void setVolumeControlStream(int a0) {}
    public int getVolumeControlStream() { return 0; }
    public int getStatusBarColor() { return 0; }
    public void setStatusBarColor(int a0) {}
    public int getNavigationBarColor() { return 0; }
    public void setNavigationBarColor(int a0) {}
}

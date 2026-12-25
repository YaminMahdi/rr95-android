package io.github.yaminmahdi.rr95

import android.content.Context
import android.graphics.Rect
import android.os.Build
import android.view.MotionEvent
import android.view.View
import android.view.WindowInsets
import org.libsdl.app.SDLActivity
import org.libsdl.app.SDLSurface

/** SDL's surface, tuned for on-screen controls: touches arrive at once and thumbs may start at the edge. */
class GameSurface(context: Context) : SDLSurface(context) {
    override fun onApplyWindowInsets(v: View, insets: WindowInsets): WindowInsets {
        super.onApplyWindowInsets(v, insets)
        // SDL also keeps clear of the gesture areas, but the bars are hidden here and only a camera hole covers anything.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            val cutout = insets.displayCutout
            SDLActivity.onNativeInsetsChanged(
                cutout?.safeInsetLeft ?: 0,
                cutout?.safeInsetRight ?: 0,
                cutout?.safeInsetTop ?: 0,
                cutout?.safeInsetBottom ?: 0,
            )
        }
        return insets
    }

    override fun onTouch(v: View, event: MotionEvent): Boolean {
        // Without this, moves wait for the next display frame.
        if (event.actionMasked == MotionEvent.ACTION_DOWN) requestUnbufferedDispatch(event)
        return super.onTouch(v, event)
    }

    override fun onLayout(changed: Boolean, left: Int, top: Int, right: Int, bottom: Int) {
        super.onLayout(changed, left, top, right, bottom)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            systemGestureExclusionRects = listOf(Rect(0, 0, right - left, bottom - top))
        }
    }
}

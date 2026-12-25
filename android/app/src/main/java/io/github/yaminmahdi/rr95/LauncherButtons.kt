package io.github.yaminmahdi.rr95

import android.content.Context
import android.util.AttributeSet
import android.view.View
import android.widget.LinearLayout

/** Keep Play and Cancel reachable in split screen and with large system fonts. */
class LauncherButtons(context: Context, attrs: AttributeSet) : LinearLayout(context, attrs) {
    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val free = View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED)
        var needed = paddingLeft + paddingRight
        for (i in 0 until childCount) {
            val button = getChildAt(i)
            if (button.visibility == View.GONE) continue
            button.measure(free, free)
            val params = button.layoutParams as LayoutParams
            needed += button.measuredWidth + params.leftMargin + params.rightMargin
        }
        orientation = if (View.MeasureSpec.getMode(widthMeasureSpec) != View.MeasureSpec.UNSPECIFIED &&
            needed > View.MeasureSpec.getSize(widthMeasureSpec)
        ) VERTICAL else HORIZONTAL
        super.onMeasure(widthMeasureSpec, heightMeasureSpec)
    }
}

package com.dfdx047.odinhub.overlay

internal object OverlayVisibilityPolicy {
    fun canOpen(isGameForeground: Boolean): Boolean = isGameForeground

    fun showHandle(isGameForeground: Boolean, hideHandle: Boolean): Boolean =
        isGameForeground && !hideHandle
}

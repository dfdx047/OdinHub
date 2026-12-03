package com.dfdx047.odinhub.overlay

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class OverlayVisibilityPolicyTest {
    @Test
    fun `puxador oculto nao aparece mas permite abertura fisica`() {
        assertFalse(OverlayVisibilityPolicy.showHandle(true, true))
        assertTrue(OverlayVisibilityPolicy.canOpen(true))
    }

    @Test
    fun `fora de app valido nao mostra nem abre`() {
        assertFalse(OverlayVisibilityPolicy.showHandle(false, false))
        assertFalse(OverlayVisibilityPolicy.canOpen(false))
    }
}

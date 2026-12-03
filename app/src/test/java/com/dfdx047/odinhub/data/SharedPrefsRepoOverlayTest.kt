package com.dfdx047.odinhub.data

import androidx.test.core.app.ApplicationProvider
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [33])
class SharedPrefsRepoOverlayTest {
    private val context = ApplicationProvider.getApplicationContext<android.content.Context>()

    @Before
    fun clearPreferences() {
        context.getSharedPreferences(context.packageName + "_preferences", android.content.Context.MODE_PRIVATE)
            .edit().clear().commit()
    }

    @Test
    fun `preferencia do puxador fica desativada por padrao e persiste`() {
        val first = SharedPrefsRepo(context)
        assertFalse(first.hideSidebarHandle)

        first.hideSidebarHandle = true

        val second = SharedPrefsRepo(context)
        assertTrue(second.hideSidebarHandle)
        assertTrue(second.hideSidebarHandleFlow.value)
    }
}

package com.viettelex.android.ui

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * #215: đang ở tab Tính Năng, cuộn xuống ⇒ bar thu về icon-only, nút dời chỗ ⇒ pill
 * chọn trượt từ phải sang trái. Pill chỉ được trượt khi người dùng đổi tab.
 */
class TabPillAnimationTest {
    @Test fun barCollapseOrExpandSnaps() {
        // Cùng tab, vị trí đổi vì bar thu/bung: không trượt (cả hai chiều cuộn).
        assertFalse(pillShouldAnimate(AppTab.TinhNang, AppTab.TinhNang, switchInFlight = false))
        assertFalse(pillShouldAnimate(AppTab.KieuGo, AppTab.KieuGo, switchInFlight = false))
    }

    @Test fun tabSwitchAnimates() {
        assertTrue(pillShouldAnimate(AppTab.KieuGo, AppTab.TinhNang, switchInFlight = false))
        assertTrue(pillShouldAnimate(AppTab.GioiThieu, AppTab.MauCau, switchInFlight = false))
    }

    @Test fun layoutChangeDuringTabSwitchKeepsAnimating() {
        // Đổi tab xong trang mới bung bar giữa chừng cú trượt: trượt tiếp, không giật.
        assertTrue(pillShouldAnimate(AppTab.TinhNang, AppTab.TinhNang, switchInFlight = true))
    }

    @Test fun firstPlacementSnaps() {
        assertFalse(pillShouldAnimate(null, AppTab.KieuGo, switchInFlight = false))
        assertFalse(pillShouldAnimate(null, AppTab.TinhNang, switchInFlight = true))
    }
}

package com.viettelex.android.ui

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.ScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Snackbar
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.layout.boundsInWindow
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.nestedscroll.NestedScrollConnection
import androidx.compose.ui.input.nestedscroll.NestedScrollSource
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.unit.Velocity
import androidx.compose.ui.unit.dp
import androidx.activity.compose.BackHandler
import com.viettelex.android.plus.PlusController
import com.viettelex.keyboard.Keys
import com.viettelex.keyboard.tr

@Composable
fun RootScreen(
    ime: ImeStatus,
    openMauCau: Int,
    onOpenImeSettings: () -> Unit,
    onPickIme: () -> Unit,
    plus: PlusController,
) {
    val c = LocalVT.current
    // Onboarding người dùng mới (ONBOARDING-SPEC §2): phủ toàn màn hình thay nội dung app.
    val onboardingDone by rememberBoolPref(com.viettelex.keyboard.OnboardingFlow.DONE_KEY, true)
    val onboardingProfile by rememberStringPref(com.viettelex.keyboard.OnboardingFlow.PROFILE_KEY, "")
    val onboardingVni by rememberBoolPref(com.viettelex.keyboard.Keys.VNI_MODE, Prefs.D.vniMode)
    val onboarding = com.viettelex.keyboard.OnboardingFlow.screen(onboardingDone,
        com.viettelex.keyboard.OnboardingProfile.of(onboardingProfile), ime.enabled, onboardingVni)
    if (onboarding != null) {
        OnboardingOverlay(onboarding, ime, onPickIme)
        return
    }
    val density = LocalDensity.current
    val focus = LocalFocusManager.current
    var tab by rememberSaveable {
        mutableStateOf(NavMemory.pending?.tab?.let { n -> AppTab.entries.firstOrNull { it.name == n } } ?: AppTab.KieuGo)
    }
    // #190: nhớ chỗ đang đứng cho lần mở lại (NavMemory ghi lúc rời app).
    val kieuGoPage = KieuGoNav.page.value
    androidx.compose.runtime.SideEffect {
        val cur = NavMemory.current
        // Trang con Tính Năng mất khi đổi tab (TinhNangTab rời composition) ⇒ không nhớ theo.
        NavMemory.current = if (tab == AppTab.TinhNang) cur.copy(tab = tab.name, kieuGo = kieuGoPage?.name)
            else cur.copy(tab = tab.name, kieuGo = kieuGoPage?.name, feature = null, feedback = false)
    }
    LaunchedEffect(Unit) { NavMemory.pending = null }   // chỉ lần dựng màn đầu dùng chỗ cũ
    // Màn VietTelex Plus (mở từ tab Giới Thiệu) — thay nội dung tab, ◁ để quay lại.
    var showPlus by rememberSaveable { mutableStateOf(false) }
    /** Màn Plus vừa chạm một quyền lợi ⇒ tab Tính Năng mở trang đó. */
    var featureRequest by remember { mutableStateOf<FeaturePage?>(null) }
    /** Mở màn Plus từ một trang Tính Năng (Giao diện → Tuỳ chỉnh nâng cao) ⇒ ◁ quay về đúng trang đó. */
    var plusReturn by remember { mutableStateOf<FeaturePage?>(null) }
    fun closePlus() {
        showPlus = false
        plusReturn?.let { featureRequest = it; tab = AppTab.TinhNang }
        plusReturn = null
    }
    BackHandler(showPlus) { closePlus() }
    // "Gõ thử" (phản hồi 30/11/2026): nút nổi mở một ô gõ + bàn phím thật ngay trong app cài đặt,
    // để vừa chỉnh (giao diện, phím…) vừa thấy kết quả. Đang gõ thử ⇒ cuộn / chạm trang KHÔNG đóng
    // bàn phím (bàn phím tự nạp lại cài đặt khi đổi).
    var tryTyping by rememberSaveable { mutableStateOf(false) }
    var tryText by rememberSaveable { mutableStateOf("") }
    val tryFocus = remember { FocusRequester() }
    BackHandler(tryTyping && !showPlus) { tryTyping = false; focus.clearFocus() }
    var templatesEnabled by rememberBoolPref(Keys.TEMPLATES_ENABLED, Prefs.D.templatesEnabled)
    val tabs = if (templatesEnabled) AppTab.entries else AppTab.entries.filter { it != AppTab.MauCau }

    LaunchedEffect(openMauCau) { if (openMauCau > 0) tab = AppTab.MauCau }
    // Ô tìm cài đặt chọn một dòng của tab Kiểu Gõ (kiểu gõ, nhóm gõ lẫn tiếng Anh, trang Nâng cao)
    // ⇒ sang tab Kiểu Gõ (KieuGoTab nhận yêu cầu, mở đúng trang, cuộn tới dòng).
    val kieuGoRequest = KieuGoNav.request.value
    LaunchedEffect(kieuGoRequest) { if (kieuGoRequest != null) { tab = AppTab.KieuGo; showPlus = false; plusReturn = null } }
    LaunchedEffect(templatesEnabled) { if (!templatesEnabled && tab == AppTab.MauCau) tab = AppTab.TinhNang }

    // Mỗi tab một vị trí cuộn riêng; bar thu gọn khi cuộn xuống > 40dp.
    // Trang con tab Kiểu Gõ mở từ đầu trang (không kế thừa vị trí cuộn của trang chính).
    // #190: quay lại trang nào thì về đúng chỗ đã cuộn ở trang đó ([PageScroll]); trang mới mở từ đầu.
    val scrollKey = PageScroll.key(tab.name, showPlus, KieuGoNav.page.value?.name,
        if (tab == AppTab.TinhNang) PageScroll.feature.value else null)
    val scroll = remember(scrollKey) { ScrollState(PageScroll.get(scrollKey)) }
    /** Cho kéo-thả mẫu câu tự cuộn trang khi ngón tay tới gần mép ([LocalPageViewport]). */
    val viewport = remember(scroll) { PageViewport(scroll) }
    var barCollapsed by remember { mutableStateOf(false) }
    LaunchedEffect(scroll) {
        var last = scroll.value
        val thresh = with(density) { 3.dp.toPx() }
        val top = with(density) { 40.dp.toPx() }
        snapshotFlow { scroll.value }.collect { v ->
            PageScroll.record(scrollKey, v, scroll.isScrollInProgress)
            if (kotlin.math.abs(v - last) > thresh) {
                barCollapsed = v > last && v > top
                last = v
            }
        }
    }
    // Cuộn vừa dừng ⇒ ghi chỗ dừng cuối (giá trị cuối của quán tính có thể tới sau khi hết "đang cuộn").
    LaunchedEffect(scroll) {
        snapshotFlow { scroll.isScrollInProgress }.collect { moving -> if (!moving && scroll.value != PageScroll.get(scrollKey) && scroll.value < scroll.maxValue) PageScroll.set(scrollKey, scroll.value) }
    }
    // Cuộn tay ⇒ đóng bàn phím (scrollDismissesKeyboard(.immediately)) — CHỈ khi trang thật sự
    // cuộn ≥ [ScrollDismiss.THRESHOLD_DP] (báo lỗi 13/11/2026 "bàn phím hay bị ẩn, chỉ trong app cài
    // đặt"): trước đây MỌI onPreScroll do tay (kể cả cú kéo trong ô nhập nhiều dòng của Mẫu câu,
    // ngón trượt nhẹ khi chạm ô, kéo ở trang không cuộn được / mép trang) đều clearFocus ⇒ bàn phím
    // vừa hiện đã bị đóng.
    val tryTypingNow = androidx.compose.runtime.rememberUpdatedState(tryTyping)
    val dismissOnScroll = remember(focus, scroll) {
        val tracker = ScrollDismiss(with(density) { ScrollDismiss.THRESHOLD_DP.dp.toPx() })
        object : NestedScrollConnection {
            private var before = 0
            override fun onPreScroll(available: Offset, source: NestedScrollSource): Offset {
                before = scroll.value
                return Offset.Zero
            }
            override fun onPostScroll(consumed: Offset, available: Offset, source: NestedScrollSource): Offset {
                if (tracker.onScroll(source == NestedScrollSource.UserInput, (scroll.value - before).toFloat())
                    && TryTyping.dismissesKeyboard(tryTypingNow.value))
                    focus.clearFocus()
                return Offset.Zero
            }
            override suspend fun onPreFling(available: Velocity): Velocity { tracker.reset(); return Velocity.Zero }
        }
    }
    val keyboardShown = WindowInsets.ime.getBottom(density) > 0
    val title = if (showPlus) "VietTelex Plus" else if (tab == AppTab.KieuGo) "VietTelex" else tab.title
    val titlePx = with(density) { 52.dp.toPx() }

    Box(Modifier.fillMaxSize().background(c.groupedBg).imePadding()) {
        Column(
            Modifier.fillMaxSize()
                .pointerInput(Unit) { detectTapGestures { if (TryTyping.dismissesKeyboard(tryTypingNow.value)) focus.clearFocus() } }
                .nestedScroll(dismissOnScroll)
                // Mép vùng nhìn thấy (trước verticalScroll ⇒ khung cố định, không phải nội dung).
                .onGloballyPositioned { val b = it.boundsInWindow(); viewport.top = b.top; viewport.bottom = b.bottom }
                .verticalScroll(scroll)
                .statusBarsPadding(),
        ) {
            Text(title, style = VTType.largeTitle, color = c.label,
                modifier = Modifier.padding(start = 20.dp, top = 8.dp, bottom = 10.dp))
            if (showPlus) PlusScreen(plus, onBack = { closePlus() },
                onOpenFeature = { p -> plusReturn = null; featureRequest = p; showPlus = false; tab = AppTab.TinhNang })
            else when (tab) {
                AppTab.KieuGo -> KieuGoTab(ime, onOpenImeSettings, onPickIme)
                AppTab.TinhNang -> TinhNangTab(featureRequest, { featureRequest = null }) {
                    plusReturn = FeaturePage.GiaoDien; showPlus = true
                }
                AppTab.MauCau -> CompositionLocalProvider(LocalPageViewport provides viewport) { MauCauTab() }
                AppTab.GioiThieu -> GioiThieuTab(plus) { showPlus = true }
            }
            // Chừa lối cuộn cho bar nổi (contentMargins 72) + ô gõ thử.
            Spacer(Modifier.navigationBarsPadding().height(if (tryTyping) 132.dp else 72.dp))
        }

        // Tiêu đề inline hiện khi large title cuộn khuất (như navigation bar iOS).
        val showInline = scroll.value > titlePx
        AnimatedVisibility(showInline, enter = fadeIn(), exit = fadeOut(), modifier = Modifier.align(Alignment.TopCenter)) {
            Column(Modifier.fillMaxWidth().background(c.groupedBg.copy(alpha = 0.94f)).statusBarsPadding()) {
                Box(Modifier.fillMaxWidth().height(44.dp), contentAlignment = Alignment.Center) {
                    Text(title, style = VTType.headline, color = c.label)
                }
                Box(Modifier.fillMaxWidth().height(0.5.dp).background(c.separator))
            }
        }

        // Thanh báo (vd "Đã xoá mẫu câu · Hoàn tác") — nổi trên tab bar / bàn phím, và TRÊN lớp nổi sát đáy
        // (ô gõ thử / nút "Gõ thử"): trước đây cùng một mức nên nút "Gõ thử" đè lên chữ "Hoàn tác", không bấm
        // được (#232) — BottomOverlays.
        val dock = BottomOverlays.dock(tryTyping, keyboardShown, showPlus)
        var dockHeightPx by remember { mutableIntStateOf(0) }
        val baseBottom = BottomOverlays.baseBottomDp(keyboardShown).dp
        SnackbarHost(AppSnackbar.host, Modifier.align(Alignment.BottomCenter).navigationBarsPadding()
            .padding(bottom = BottomOverlays.snackbarBottomDp(keyboardShown, dock,
                with(density) { dockHeightPx.toDp().value }).dp)) { data ->
            Snackbar(data, containerColor = c.label, contentColor = c.groupedBg, actionColor = c.accent)
        }

        if (tryTyping) {
            // Ô gõ thử: nằm ngay trên bàn phím (hoặc trên tab bar khi bàn phím đang ẩn).
            val shape = RoundedCornerShape(22.dp)
            Row(Modifier.align(Alignment.BottomCenter).navigationBarsPadding()
                .padding(start = 12.dp, end = 12.dp, bottom = baseBottom)
                .fillMaxWidth()
                .onSizeChanged { dockHeightPx = it.height }
                .shadow(10.dp, shape, ambientColor = Color.Black.copy(0.5f), spotColor = Color.Black.copy(0.5f))
                .background(c.barFill, shape).padding(start = 16.dp, end = 6.dp),
                verticalAlignment = Alignment.CenterVertically) {
                VTTextField(tryText, { tryText = it }, tr("Gõ thử ở đây…"), maxLines = 3,
                    modifier = Modifier.weight(1f).padding(vertical = 12.dp).focusRequester(tryFocus))
                Text(tr("Xong"), style = VTType.headline, color = c.accent,
                    modifier = Modifier.clickable { tryTyping = false; focus.clearFocus() }.padding(horizontal = 12.dp, vertical = 12.dp))
            }
            LaunchedEffect(Unit) { tryFocus.requestFocus() }
        } else if (dock == BottomOverlays.Dock.PILL) {
            val shape = RoundedCornerShape(50)
            Row(Modifier.align(Alignment.BottomEnd).navigationBarsPadding().padding(end = 14.dp, bottom = baseBottom)
                .onSizeChanged { dockHeightPx = it.height }
                .shadow(8.dp, shape, ambientColor = Color.Black.copy(0.5f), spotColor = Color.Black.copy(0.5f))
                .background(c.barFill, shape)
                .clickable { tryText = ""; tryTyping = true }
                .padding(horizontal = 14.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically) {
                GlyphIcon(Glyph.Keyboard, c.accent, 20.dp)
                Text(tr("Gõ thử"), style = VTType.subheadline, color = c.accent, modifier = Modifier.padding(start = 6.dp))
            }
        }

        if (!keyboardShown) {
            Box(Modifier.align(Alignment.BottomCenter).navigationBarsPadding().padding(bottom = 8.dp)) {
                // Chạm tab ⇒ về trang chính của tab (Tính Năng tự về vì trạng thái nằm trong tab).
                FloatingTabBar(tab, tabs, barCollapsed) { tab = it; showPlus = false; plusReturn = null; KieuGoNav.page.value = null }
            }
        }
    }
}

/**
 * Cuộn trang đóng bàn phím (hàm thuần để test): chỉ cú kéo TAY làm trang dịch tổng cộng ≥
 * [thresholdPx] trong một lần kéo; [reset] khi nhả tay (onPreFling). Kéo không làm trang dịch
 * (ô nhập tự cuộn, trang ngắn, mép trang) không tính.
 */
class ScrollDismiss(private val thresholdPx: Float) {
    private var moved = 0f
    private var fired = false

    /** Một lượt cuộn; true = đóng bàn phím (một lần mỗi cú kéo). */
    fun onScroll(userInput: Boolean, pageDeltaPx: Float): Boolean {
        if (!userInput || pageDeltaPx == 0f || fired) return false
        moved += kotlin.math.abs(pageDeltaPx)
        if (moved < thresholdPx) return false
        fired = true
        return true
    }

    fun reset() { moved = 0f; fired = false }

    companion object { const val THRESHOLD_DP = 24f }
}

/**
 * Các lớp nổi sát đáy màn hình cài đặt (hàm thuần để test — BottomOverlaysTest): tab bar nổi, rồi ô gõ thử hoặc
 * nút "Gõ thử" ([Dock]) ngay trên nó, rồi thanh báo. Thanh báo luôn nằm TRÊN [Dock] — #232: cả hai từng cùng
 * cách đáy 76 dp, nút "Gõ thử" (vẽ sau) đè lên chữ "Hoàn tác" của "Đã xoá mẫu câu" nên không bấm hoàn tác được;
 * lúc đang gõ thử thì ô gõ che hẳn thanh báo.
 */
object BottomOverlays {
    /** Lớp nổi nằm sát đáy, bên dưới thanh báo. */
    enum class Dock { NONE, PILL, FIELD }

    /** Mép dưới của lớp sát đáy khi bàn phím ẩn: chừa tab bar nổi. */
    const val ABOVE_TAB_BAR_DP = 76
    /** … và khi bàn phím hiện (tab bar ẩn): sát bàn phím. */
    const val ABOVE_KEYBOARD_DP = 8
    /** Khe giữa thanh báo và lớp bên dưới. */
    const val GAP_DP = 8

    /** Đang gõ thử ⇒ ô gõ; không thì nút "Gõ thử" — nút ẩn khi bàn phím hiện hoặc ở trang Plus. */
    fun dock(tryTyping: Boolean, keyboardShown: Boolean, showPlus: Boolean): Dock = when {
        tryTyping -> Dock.FIELD
        !keyboardShown && !showPlus -> Dock.PILL
        else -> Dock.NONE
    }

    /** Mép dưới (dp, tính từ đáy vùng nội dung) của [Dock] — và của thanh báo khi không có [Dock]. */
    fun baseBottomDp(keyboardShown: Boolean): Int = if (keyboardShown) ABOVE_KEYBOARD_DP else ABOVE_TAB_BAR_DP

    /**
     * Mép dưới (dp) của thanh báo: trên [dock] (cao [dockHeightDp], đo lúc bố cục) một khe [GAP_DP]; không có
     * lớp nào bên dưới ⇒ [baseBottomDp].
     */
    fun snackbarBottomDp(keyboardShown: Boolean, dock: Dock, dockHeightDp: Float): Float {
        val base = baseBottomDp(keyboardShown).toFloat()
        return if (dock == Dock.NONE) base else base + maxOf(0f, dockHeightDp) + GAP_DP
    }
}

/** "Gõ thử": ô gõ nổi trong app cài đặt giữ bàn phím mở khi cuộn / chạm trang (hàm thuần để test). */
object TryTyping {
    /** Cuộn tay / chạm ra ngoài có đóng bàn phím không — KHÔNG khi đang gõ thử. */
    fun dismissesKeyboard(tryTyping: Boolean): Boolean = !tryTyping
}

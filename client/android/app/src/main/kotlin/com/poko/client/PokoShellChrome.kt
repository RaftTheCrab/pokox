package com.poko.client

import android.graphics.Rect
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.accessibility.AccessibilityNodeInfo
import androidx.compose.foundation.clickable
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.selection.toggleable
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView

/**
 * SHL-16/LOC-10: Compose chrome over the embedded SDL3/GLES game surface,
 * with virtual accessibility descendants for the native content.
 *
 * OD-2 D2: the status footer carries the Join control — text and
 * content-description are both "Join" so the device smoke's uiautomator
 * dump finds it by text — and renders the join state per the spec's table:
 * the step while Joining, `session=N slot=M` once Joined, the native error
 * when Failed.
 */
@Composable
fun PokoShellScreen(
    nativeHandle: Long,
    joinState: kotlinx.coroutines.flow.StateFlow<JoinState>,
    onJoin: (() -> Unit)? = null,
) {
    val state by joinState.collectAsState()
    var selectedTab by remember { mutableIntStateOf(0) }
    var classicTheme by remember { mutableStateOf(true) }
    var frameCount by remember { mutableLongStateOf(0L) }
    var inputCount by remember { mutableLongStateOf(0L) }
    val tabs = listOf("Library", "Store", "Social")

    val chromeBg = if (classicTheme) Color(0xFFECE9D8) else Color(0xFF1E2024)
    val chromeText = if (classicTheme) Color(0xFF121214) else Color(0xFFF0F2F5)
    val borderDark = if (classicTheme) Color(0xFF808078) else Color(0xFF484C56)
    val accent = if (classicTheme) Color(0xFF316AC5) else Color(0xFF4C8EF5)

    LaunchedEffect(nativeHandle) {
        var lastNanos = 0L
        var lastHudNanos = 0L
        val hudIntervalNanos = 250_000_000L
        while (nativeHandle != 0L) {
            withFrameNanos { nanos ->
                val dt = if (lastNanos == 0L) 0.016 else (nanos - lastNanos) / 1_000_000_000.0
                lastNanos = nanos
                PokoNativeBridge.nativeFrame(nativeHandle, dt)
                if (nanos - lastHudNanos >= hudIntervalNanos) {
                    lastHudNanos = nanos
                    frameCount = PokoNativeBridge.nativeFrameCount(nativeHandle)
                    inputCount = PokoNativeBridge.nativeInputCount(nativeHandle)
                }
            }
        }
    }

    Box(modifier = Modifier.fillMaxSize()) {
        // Bottom layer: embedded native game surface.
        AndroidView(
            modifier = Modifier.fillMaxSize(),
            factory = { ctx ->
                SurfaceView(ctx).apply {
                    holder.addCallback(object : SurfaceHolder.Callback {
                        override fun surfaceCreated(holder: SurfaceHolder) {
                            PokoNativeBridge.nativeSetSurface(nativeHandle, holder.surface)
                        }

                        override fun surfaceChanged(
                            holder: SurfaceHolder,
                            format: Int,
                            width: Int,
                            height: Int,
                        ) {
                            PokoNativeBridge.nativeSetSurface(nativeHandle, holder.surface)
                        }

                        override fun surfaceDestroyed(holder: SurfaceHolder) {
                            PokoNativeBridge.nativeSetSurface(nativeHandle, null)
                        }
                    })
                    setOnTouchListener { _, ev ->
                        val pressed = if (ev.actionMasked == MotionEvent.ACTION_UP) 0 else 1
                        PokoNativeBridge.nativeInput(
                            nativeHandle,
                            ev.actionMasked,
                            ev.x,
                            ev.y,
                            0,
                            pressed,
                        )
                        true
                    }

                    // Live native A11yTree feed mapped from studio/shared/ui_document
                    // via PokoNativeBridge.nativeAccessibilityTree; falls back to a
                    // minimal surface node only before a native handle is ready.
                    fun currentA11yNodes(): List<PokoAccessibilityNode> {
                        val nativeNodes = if (nativeHandle != 0L) {
                            PokoNativeBridge.decodeAccessibilityTree(
                                PokoNativeBridge.nativeAccessibilityTree(nativeHandle),
                            )
                        } else {
                            emptyList()
                        }
                        if (nativeNodes.isNotEmpty()) return nativeNodes
                        val surfaceBounds = Rect(
                            0,
                            0,
                            width.coerceAtLeast(1),
                            height.coerceAtLeast(1),
                        )
                        return listOf(
                            PokoAccessibilityNode(
                                virtualId = 0,
                                className = "android.widget.Button",
                                text = "Game surface",
                                contentDescription = "Activate the current game",
                                bounds = surfaceBounds,
                                focusable = true,
                                clickable = true,
                                actions = setOf(AccessibilityNodeInfo.ACTION_CLICK),
                            ),
                        )
                    }

                    accessibilityDelegate = PokoAccessibilityDelegate(
                        host = this,
                        nodeSource = ::currentA11yNodes,
                        actionSink = { virtualId, action, _ ->
                            if (action == AccessibilityNodeInfo.ACTION_CLICK) {
                                val target = currentA11yNodes().firstOrNull { it.virtualId == virtualId }
                                val cx = target?.bounds?.exactCenterX() ?: (width / 2f)
                                val cy = target?.bounds?.exactCenterY() ?: (height / 2f)
                                PokoNativeBridge.nativeInput(
                                    nativeHandle,
                                    MotionEvent.ACTION_UP,
                                    cx,
                                    cy,
                                    0,
                                    0,
                                ) == 0
                            } else {
                                true
                            }
                        },
                    )
                    importantForAccessibility = android.view.View.IMPORTANT_FOR_ACCESSIBILITY_YES
                }
            },
        )

        // Top layer: Jetpack Compose shell chrome.
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(top = 36.dp, start = 12.dp, end = 12.dp, bottom = 16.dp),
            verticalArrangement = Arrangement.SpaceBetween,
        ) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(chromeBg)
                    .border(1.dp, borderDark)
                    .padding(8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = "PokoX",
                    color = chromeText,
                    fontSize = 16.sp,
                    fontWeight = FontWeight.Bold,
                )
                Spacer(modifier = Modifier.width(12.dp))
                Row(modifier = Modifier.selectableGroup()) {
                    tabs.forEachIndexed { idx, title ->
                        val active = idx == selectedTab
                        Box(
                            modifier = Modifier
                                .padding(end = 6.dp)
                                .border(1.dp, if (active) accent else borderDark)
                                .background(if (active) accent else chromeBg)
                                .selectable(selected = active, role = Role.Tab) { selectedTab = idx }
                                .padding(horizontal = 10.dp, vertical = 6.dp),
                        ) {
                            Text(
                                text = title,
                                color = if (active) Color.White else chromeText,
                                fontSize = 13.sp,
                            )
                        }
                    }
                }
                Spacer(modifier = Modifier.weight(1f))
                Box(
                    modifier = Modifier
                        .border(1.dp, borderDark)
                        .semantics {
                            stateDescription = if (classicTheme) "Classic" else "Flat"
                        }
                        .toggleable(value = classicTheme, role = Role.Switch) {
                            classicTheme = !classicTheme
                        }
                        .padding(horizontal = 10.dp, vertical = 6.dp),
                ) {
                    Text(
                        text = if (classicTheme) "Classic" else "Flat",
                        color = chromeText,
                        fontSize = 13.sp,
                    )
                }
            }

            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(chromeBg.copy(alpha = 0.92f))
                    .border(1.dp, borderDark)
                    .padding(horizontal = 10.dp, vertical = 6.dp),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = "Tab: ${tabs[selectedTab]}",
                    modifier = Modifier.clearAndSetSemantics {
                        // Hide the raw native handle from TalkBack/release accessibility.
                    },
                    color = chromeText,
                    fontSize = 12.sp,
                )
                Text(
                    text = "Frames: $frameCount | Touch: $inputCount",
                    color = chromeText,
                    fontSize = 12.sp,
                )
                // OD-2: the Join control. Text and content-description are both
                // "Join" so the device smoke's uiautomator dump finds it by text.
                // States render per the spec's table; the button is live (the
                // single-flight guard inside JoinController ignores double taps).
                if (onJoin != null) {
                    Text(
                        text = when (val s = state) {
                            is JoinState.Idle -> "Join"
                            is JoinState.Joining -> when (s.step) {
                                "signing_in" -> "Signing in…"
                                "joining" -> "Joining…"
                                else -> "Connecting…"
                            }
                            is JoinState.Joined -> "session=${s.ticket.sessionId} slot=${s.ticket.slotId}"
                            is JoinState.Failed -> "Join failed: ${s.message}"
                        },
                        color = chromeText,
                        fontSize = 12.sp,
                        modifier = Modifier
                            .border(1.dp, borderDark)
                            .background(if (state is JoinState.Idle) accent else chromeBg)
                            .clickable(
                                enabled = state is JoinState.Idle || state is JoinState.Failed,
                                role = Role.Button,
                                onClickLabel = "Join",
                            ) { onJoin() }
                            .padding(horizontal = 10.dp, vertical = 6.dp)
                            .semantics { contentDescription = "Join" },
                    )
                }
            }
        }
    }
}

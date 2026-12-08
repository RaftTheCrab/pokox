package com.poko.client

import android.graphics.Rect
import android.view.Surface
import android.view.accessibility.AccessibilityNodeInfo
import java.nio.ByteBuffer
import java.nio.ByteOrder

interface PokoHost {
    fun onStateChanged(state: Int)
    fun onError(code: Int, message: String)
    fun onReplayReady(replayId: Long)
}

object PokoNativeBridge {
    const val ABI_VERSION: Int = 1

    init {
        System.loadLibrary("poko_client")
    }

    fun encodeConfig(width: Int, height: Int, dpiScale: Float): ByteArray {
        return ByteBuffer.allocate(16)
            .order(ByteOrder.LITTLE_ENDIAN)
            .putInt(ABI_VERSION)
            .putInt(width)
            .putInt(height)
            .putFloat(dpiScale)
            .array()
    }

    external fun nativeCreate(configBytes: ByteArray): Long
    external fun nativeLastError(): Int
    external fun nativeDestroy(handle: Long)
    external fun nativeIsValidHandle(handle: Long): Boolean
    external fun nativeSetSurface(handle: Long, surface: Surface?): Int
    external fun nativeFrame(handle: Long, dt: Double): Int
    external fun nativeInput(
        handle: Long,
        kind: Int,
        x: Float,
        y: Float,
        buttonOrKey: Int,
        pressed: Int,
    ): Int
    external fun nativeFrameCount(handle: Long): Long
    external fun nativeInputCount(handle: Long): Long
    external fun nativePause(handle: Long): Int
    external fun nativeResume(handle: Long): Int
    external fun nativeIsPaused(handle: Long): Boolean
    external fun nativeAccessibilityTree(handle: Long): ByteArray?

    fun decodeAccessibilityTree(bytes: ByteArray?): List<PokoAccessibilityNode> {
        if (bytes == null || bytes.size < 4) return emptyList()
        val buf = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val count = buf.int
        if (count <= 0) return emptyList()
        val nodes = ArrayList<PokoAccessibilityNode>(count)
        for (i in 0 until count) {
            if (buf.remaining() < 31) break
            val virtualId = buf.int
            val parentVirtualId = buf.int
            val bounds = Rect(buf.int, buf.int, buf.int, buf.int)
            val actionMask = buf.int
            val flags = buf.get().toInt() and 0xFF
            val childCount = buf.short.toInt() and 0xFFFF
            val children = ArrayList<Int>(childCount)
            for (c in 0 until childCount) {
                if (buf.remaining() < 4) break
                children.add(buf.int)
            }
            val className = readUtf8(buf)
            val text = readUtf8(buf)
            val contentDescription = readUtf8(buf)
            nodes.add(
                PokoAccessibilityNode(
                    virtualId = virtualId,
                    parentVirtualId = parentVirtualId,
                    className = className.ifEmpty { "android.view.View" },
                    text = text,
                    contentDescription = contentDescription,
                    bounds = bounds,
                    focusable = (flags and (1 shl 0)) != 0,
                    clickable = (flags and (1 shl 1)) != 0,
                    checkable = (flags and (1 shl 2)) != 0,
                    editable = (flags and (1 shl 3)) != 0,
                    scrollable = (flags and (1 shl 4)) != 0,
                    selected = (flags and (1 shl 5)) != 0,
                    enabled = (flags and (1 shl 7)) != 0,
                    actions = decodeActions(actionMask),
                    children = children,
                ),
            )
        }
        return nodes
    }

    private fun readUtf8(buf: ByteBuffer): String {
        if (buf.remaining() < 2) return ""
        val len = buf.short.toInt() and 0xFFFF
        if (len == 0 || buf.remaining() < len) return ""
        val bytes = ByteArray(len)
        buf.get(bytes)
        return String(bytes, Charsets.UTF_8)
    }

    private fun decodeActions(mask: Int): Set<Int> {
        val actions = HashSet<Int>()
        if ((mask and (1 shl 0)) != 0) actions.add(AccessibilityNodeInfo.ACTION_FOCUS)
        if ((mask and (1 shl 1)) != 0) actions.add(AccessibilityNodeInfo.ACTION_CLEAR_FOCUS)
        if ((mask and (1 shl 2)) != 0) actions.add(AccessibilityNodeInfo.ACTION_CLICK)
        if ((mask and (1 shl 3)) != 0) actions.add(AccessibilityNodeInfo.ACTION_SET_TEXT)
        if ((mask and (1 shl 5)) != 0) actions.add(AccessibilityNodeInfo.ACTION_SCROLL_FORWARD)
        if ((mask and (1 shl 6)) != 0) actions.add(AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD)
        if ((mask and (1 shl 7)) != 0) actions.add(AccessibilityNodeInfo.ACTION_EXPAND)
        if ((mask and (1 shl 8)) != 0) actions.add(AccessibilityNodeInfo.ACTION_COLLAPSE)
        if ((mask and (1 shl 9)) != 0) actions.add(AccessibilityNodeInfo.ACTION_SELECT)
        return actions
    }
}

package com.poko.client

import android.graphics.Rect
import android.os.Bundle
import android.view.View
import android.view.accessibility.AccessibilityEvent
import android.view.accessibility.AccessibilityNodeInfo
import android.view.accessibility.AccessibilityNodeProvider

/**
 * LOC-10: exposes the embedded native surface as virtual AccessibilityNodeInfo
 * descendants. Native code supplies the shared A11yTree as these records; the
 * delegate owns Android focus and forwards semantic actions to the engine.
 */
data class PokoAccessibilityNode(
    val virtualId: Int,
    val parentVirtualId: Int = HOST_VIEW_ID,
    val className: String = "android.view.View",
    val text: String = "",
    val contentDescription: String = "",
    val bounds: Rect = Rect(),
    val focusable: Boolean = false,
    val clickable: Boolean = false,
    val checkable: Boolean = false,
    val checked: Boolean = false,
    val editable: Boolean = false,
    val scrollable: Boolean = false,
    val selected: Boolean = false,
    val enabled: Boolean = true,
    val actions: Set<Int> = emptySet(),
    val children: List<Int> = emptyList(),
) {
    companion object {
        const val HOST_VIEW_ID: Int = -1
    }
}

class PokoAccessibilityDelegate(
    private val host: View,
    private val nodeSource: () -> List<PokoAccessibilityNode>,
    private val actionSink: (virtualId: Int, action: Int, arguments: Bundle?) -> Boolean,
) : View.AccessibilityDelegate() {
    private var accessibilityFocusId = PokoAccessibilityNode.HOST_VIEW_ID
    private var keyboardFocusId = PokoAccessibilityNode.HOST_VIEW_ID

    private val provider = object : AccessibilityNodeProvider() {
        override fun createAccessibilityNodeInfo(virtualViewId: Int): AccessibilityNodeInfo? {
            return if (virtualViewId == View.NO_ID ||
                virtualViewId == PokoAccessibilityNode.HOST_VIEW_ID
            ) {
                createHostNode()
            } else {
                createVirtualNode(virtualViewId)
            }
        }

        override fun performAction(
            virtualViewId: Int,
            action: Int,
            arguments: Bundle?,
        ): Boolean {
            if (virtualViewId == View.NO_ID ||
                virtualViewId == PokoAccessibilityNode.HOST_VIEW_ID
            ) {
                return false
            }
            val node = nodesById()[virtualViewId] ?: return false
            when (action) {
                AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS -> {
                    if (!node.focusable || accessibilityFocusId == virtualViewId) return false
                    val previous = accessibilityFocusId
                    accessibilityFocusId = virtualViewId
                    if (previous != PokoAccessibilityNode.HOST_VIEW_ID) {
                        sendEvent(previous, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED)
                    }
                    sendEvent(virtualViewId, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUSED)
                    host.invalidate()
                    return true
                }
                AccessibilityNodeInfo.ACTION_CLEAR_ACCESSIBILITY_FOCUS -> {
                    if (accessibilityFocusId != virtualViewId) return false
                    accessibilityFocusId = PokoAccessibilityNode.HOST_VIEW_ID
                    sendEvent(virtualViewId, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED)
                    host.invalidate()
                    return true
                }
                AccessibilityNodeInfo.ACTION_FOCUS -> {
                    if (!node.focusable) return false
                    keyboardFocusId = virtualViewId
                    sendEvent(virtualViewId, AccessibilityEvent.TYPE_VIEW_FOCUSED)
                    return actionSink(virtualViewId, action, arguments)
                }
                AccessibilityNodeInfo.ACTION_CLEAR_FOCUS -> {
                    if (keyboardFocusId != virtualViewId) return false
                    keyboardFocusId = PokoAccessibilityNode.HOST_VIEW_ID
                    return actionSink(virtualViewId, action, arguments)
                }
            }
            if (action !in node.actions) return false
            val handled = actionSink(virtualViewId, action, arguments)
            if (handled) sendEvent(virtualViewId, eventTypeFor(action))
            return handled
        }
    }

    override fun getAccessibilityNodeProvider(host: View): AccessibilityNodeProvider = provider

    private fun nodesById(): Map<Int, PokoAccessibilityNode> =
        nodeSource().associateBy(PokoAccessibilityNode::virtualId)

    private fun createHostNode(): AccessibilityNodeInfo {
        val info = AccessibilityNodeInfo.obtain(host)
        host.onInitializeAccessibilityNodeInfo(info)
        info.className = "android.view.ViewGroup"
        info.packageName = host.context.packageName
        val roots = nodesById().values
            .filter { it.parentVirtualId == PokoAccessibilityNode.HOST_VIEW_ID }
        if (roots.isEmpty()) {
            info.contentDescription = "PokoX game surface"
        } else {
            info.isImportantForAccessibility = false
            roots.forEach { info.addChild(host, it.virtualId) }
        }
        return info
    }

    private fun createVirtualNode(virtualId: Int): AccessibilityNodeInfo? {
        val nodes = nodesById()
        val node = nodes[virtualId] ?: return null
        val info = AccessibilityNodeInfo.obtain()
        info.packageName = host.context.packageName
        info.className = node.className
        info.setSource(host, node.virtualId)
        if (node.parentVirtualId == PokoAccessibilityNode.HOST_VIEW_ID) {
            info.setParent(host)
        } else {
            info.setParent(host, node.parentVirtualId)
        }
        val primaryLabel = node.text.ifEmpty { node.contentDescription }.ifEmpty { null }
        if (node.text.isNotEmpty()) {
            info.text = node.text
            if (node.contentDescription.isNotEmpty() && node.contentDescription != node.text) {
                info.hintText = node.contentDescription
            }
        } else {
            info.contentDescription = primaryLabel
        }
        info.setBoundsInParent(node.bounds)
        val screenBounds = Rect(node.bounds)
        val location = IntArray(2)
        host.getLocationOnScreen(location)
        screenBounds.offset(location[0], location[1])
        info.setBoundsInScreen(screenBounds)
        info.isVisibleToUser = node.enabled && host.visibility == View.VISIBLE
        info.isEnabled = node.enabled
        info.isFocusable = node.focusable
        info.isFocused = keyboardFocusId == virtualId
        info.isAccessibilityFocused = accessibilityFocusId == virtualId
        info.isClickable = node.clickable
        info.isCheckable = node.checkable
        info.isChecked = node.checked
        info.isEditable = node.editable
        info.isScrollable = node.scrollable
        info.isSelected = node.selected
        node.children.forEach { info.addChild(host, it) }
        node.actions.forEach { info.addAction(it) }
        if (node.focusable) {
            info.addAction(
                if (keyboardFocusId == virtualId) {
                    AccessibilityNodeInfo.ACTION_CLEAR_FOCUS
                } else {
                    AccessibilityNodeInfo.ACTION_FOCUS
                },
            )
            info.addAction(
                if (accessibilityFocusId == virtualId) {
                    AccessibilityNodeInfo.ACTION_CLEAR_ACCESSIBILITY_FOCUS
                } else {
                    AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS
                },
            )
        }
        return info
    }

    private fun sendEvent(virtualId: Int, eventType: Int) {
        val node = nodesById()[virtualId] ?: return
        val event = AccessibilityEvent.obtain(eventType)
        event.packageName = host.context.packageName
        event.className = node.className
        event.contentDescription = node.contentDescription.ifEmpty { null }
        if (node.text.isNotEmpty()) event.text.add(node.text)
        event.setSource(host, virtualId)
        host.parent?.requestSendAccessibilityEvent(host, event)
    }

    private fun eventTypeFor(action: Int): Int = when (action) {
        AccessibilityNodeInfo.ACTION_CLICK -> AccessibilityEvent.TYPE_VIEW_CLICKED
        AccessibilityNodeInfo.ACTION_SET_TEXT -> AccessibilityEvent.TYPE_VIEW_TEXT_CHANGED
        AccessibilityNodeInfo.ACTION_SCROLL_FORWARD,
        AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD,
        -> AccessibilityEvent.TYPE_VIEW_SCROLLED
        AccessibilityNodeInfo.ACTION_SELECT -> AccessibilityEvent.TYPE_VIEW_SELECTED
        else -> AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED
    }
}

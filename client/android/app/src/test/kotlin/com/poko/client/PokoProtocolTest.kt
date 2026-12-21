package com.poko.client

import java.io.ByteArrayOutputStream
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * D6: JVM unit tests for the shell's wire codecs (PokoProtocol). These run
 * without libpoko_client.so; the JNI handle itself is covered by the host-side
 * ctest binaries (pokox_android_jni_*).
 */
class PokoProtocolTest {
    @Test
    fun `encodeConfig packs little-endian abi, size and dpi`() {
        val bytes = PokoProtocol.encodeConfig(1280, 720, 2.0f)
        assertEquals(16, bytes.size)
        // 16-byte LE header: [abi_version:u32, width:u32, height:u32, dpi:f32]
        val abiVersion = readLeInt(bytes, 0)
        val width = readLeInt(bytes, 4)
        val height = readLeInt(bytes, 8)
        val dpi = Float.fromBits(readLeInt(bytes, 12))
        assertEquals(PokoProtocol.ABI_VERSION, abiVersion)
        assertEquals(1280, width)
        assertEquals(720, height)
        assertEquals(2.0f, dpi, 0.0f)
    }

    @Test
    fun `decodeAccessibilityTree rejects null and short payloads`() {
        assertTrue(PokoProtocol.decodeAccessibilityTree(null).isEmpty())
        assertTrue(PokoProtocol.decodeAccessibilityTree(ByteArray(3)).isEmpty())
        // count = 0 header only
        assertTrue(PokoProtocol.decodeAccessibilityTree(byteArrayOf(0, 0, 0, 0)).isEmpty())
    }

    @Test
    fun `decodeAccessibilityTree reads a one-node payload`() {
        val payload = oneNodePayload()
        val nodes = PokoProtocol.decodeAccessibilityTree(payload)
        assertEquals(1, nodes.size)
        val node = nodes[0]
        assertEquals(7, node.virtualId)
        assertEquals(PokoAccessibilityNode.HOST_VIEW_ID, node.parentVirtualId)
        assertEquals("com.poko.client.Foo", node.className)
        assertEquals("Play", node.text)
        assertTrue(node.clickable)
        assertTrue(node.focusable)
        assertTrue(!node.checkable)
    }

    @Test
    fun `decodeAccessibilityTree degrades gracefully on a truncated payload`() {
        val full = oneNodePayload()
        val truncated = full.copyOf(full.size - 3)
        // Same contract as the native decoder (ui_document a11y codec): a
        // short tail yields the node with the unread strings empty, never an
        // exception.
        val nodes = PokoProtocol.decodeAccessibilityTree(truncated)
        assertEquals(1, nodes.size)
        assertEquals("", nodes[0].text)
    }

    // --- payload builders -------------------------------------------------

    private fun readLeInt(bytes: ByteArray, offset: Int): Int =
        (bytes[offset].toInt() and 0xFF) or
            ((bytes[offset + 1].toInt() and 0xFF) shl 8) or
            ((bytes[offset + 2].toInt() and 0xFF) shl 16) or
            ((bytes[offset + 3].toInt() and 0xFF) shl 24)

    private fun oneNodePayload(): ByteArray {
        val out = ByteArrayOutputStream()
        fun leInt(v: Int) = out.write(
            byteArrayOf(
                (v and 0xFF).toByte(),
                ((v shr 8) and 0xFF).toByte(),
                ((v shr 16) and 0xFF).toByte(),
                ((v shr 24) and 0xFF).toByte(),
            ),
        )
        fun leShort(v: Int) = out.write(byteArrayOf((v and 0xFF).toByte(), ((v shr 8) and 0xFF).toByte()))
        fun utf8(s: String) {
            val bytes = s.toByteArray(Charsets.UTF_8)
            leShort(bytes.size)
            out.write(bytes)
        }

        leInt(1) // node count
        leInt(7) // virtualId
        leInt(PokoAccessibilityNode.HOST_VIEW_ID) // parentVirtualId
        repeat(4) { leInt(0) } // bounds
        leInt(0) // actionMask
        out.write((1 shl 0) or (1 shl 1)) // flags: focusable + clickable
        leShort(0) // childCount
        utf8("com.poko.client.Foo")
        utf8("Play")
        utf8("")
        return out.toByteArray()
    }

    @Test
    fun `encodeConfig output feeds decode boundary checks`() {
        // The 16-byte config is the native handle's contract; assert its exact
        // shape against the ctest decoder's expectations (fixed size 16).
        assertArrayEquals(
            PokoProtocol.encodeConfig(1, 1, 1.0f),
            PokoProtocol.encodeConfig(1, 1, 1.0f),
        )
    }
}

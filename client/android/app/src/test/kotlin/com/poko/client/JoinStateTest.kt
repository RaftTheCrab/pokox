package com.poko.client

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * OD-2 D2: JVM unit tests for the join surface's pure logic — the packed
 * ticket parser and the native status → JoinState mapping. Same pattern as
 * PokoProtocolTest: no libpoko_client.so, no Android framework.
 */
class JoinStateTest {
    @Test
    fun `parse reads a well-formed packed ticket`() {
        val ticket = JoinTicket.parse("1|1|3|9007199254740993|0123456789abcdef0123456789abcdef|777")
        assertNotNull(ticket)
        assertEquals(1L, ticket!!.sessionId)
        assertEquals(1L, ticket.slotId)
        assertEquals(3L, ticket.version)
        assertEquals(9007199254740993L, ticket.nonce)
        assertEquals("0123456789abcdef0123456789abcdef", ticket.frameKeyHex)
        assertEquals(777L, ticket.tick)
    }

    @Test
    fun `parse rejects null, wrong field counts and non-numeric fields`() {
        assertNull(JoinTicket.parse(null))
        assertNull(JoinTicket.parse(""))
        assertNull(JoinTicket.parse("1|1|3|abc|deadbeef|777"))
        assertNull(JoinTicket.parse("1|1|3|42|deadbeef"))
        assertNull(JoinTicket.parse("1|1|3|42|deadbeef|777|extra"))
    }

    @Test
    fun `parse rejects a malformed frame key`() {
        // Odd length is not a hex byte string.
        assertNull(JoinTicket.parse("1|1|3|42|abc|777"))
        // Upper-case hex is outside the wire format the bridge emits.
        assertNull(JoinTicket.parse("1|1|3|42|ABCDEF0123456789ABCDEF0123456789|777"))
        // Non-hex characters are rejected.
        assertNull(JoinTicket.parse("1|1|3|42|zz23456789abcdef0123456789abcdef|777"))
        // An empty key is rejected.
        assertNull(JoinTicket.parse("1|1|3|42||777"))
    }

    @Test
    fun `parse accepts a one-byte hex key`() {
        val ticket = JoinTicket.parse("7|2|0|1|ab|0")
        assertNotNull(ticket)
        assertEquals("ab", ticket!!.frameKeyHex)
    }

    @Test
    fun `fromNative maps every documented status`() {
        assertTrue(JoinState.fromNative(JoinState.STATUS_IDLE, null) is JoinState.Idle)
        assertEquals("connecting", (JoinState.fromNative(JoinState.STATUS_CONNECTING, null) as JoinState.Joining).step)
        assertEquals("signing_in", (JoinState.fromNative(JoinState.STATUS_SIGNING_IN, null) as JoinState.Joining).step)
        assertEquals("joining", (JoinState.fromNative(JoinState.STATUS_JOINING, null) as JoinState.Joining).step)
        // The Joined state carries the parsed ticket; the bare-status mapping
        // reports Idle and the controller replaces it after parsing the ticket.
        assertTrue(JoinState.fromNative(JoinState.STATUS_JOINED, null) is JoinState.Idle)
        val failed = JoinState.fromNative(JoinState.STATUS_FAILED, "host unreachable")
        assertEquals("host unreachable", (failed as JoinState.Failed).message)
    }

    @Test
    fun `fromNative fails closed on an unknown status`() {
        val state = JoinState.fromNative(99, null)
        assertTrue(state is JoinState.Failed)
        assertTrue((state as JoinState.Failed).message.contains("99"))
    }
}

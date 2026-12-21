package com.poko.client

import android.view.Surface
import java.nio.ByteOrder

/**
 * OD-2: the join flow's state, mapped 1:1 from the native status enum
 * (poko_jni_bridge.hpp kJoinStatus*). Sealed so the Compose chrome's `when`
 * is exhaustive and the smoke can assert each state by name.
 */
sealed interface JoinState {
    data object Idle : JoinState
    data class Joining(val step: String) : JoinState // "connecting" | "signing_in" | "joining"
    data class Joined(val ticket: JoinTicket) : JoinState
    data class Failed(val message: String) : JoinState

    companion object {
        // Native kJoinStatus* values, the wire format of nativeJoinStatus.
        const val STATUS_IDLE: Int = 0
        const val STATUS_CONNECTING: Int = 1
        const val STATUS_SIGNING_IN: Int = 2
        const val STATUS_JOINING: Int = 3
        const val STATUS_JOINED: Int = 4
        const val STATUS_FAILED: Int = 5

        /** Maps a nativeJoinStatus value to a JoinState; unknown ints are failures. */
        fun fromNative(status: Int, errorMessage: String?): JoinState = when (status) {
            STATUS_IDLE -> Idle
            STATUS_CONNECTING -> Joining("connecting")
            STATUS_SIGNING_IN -> Joining("signing_in")
            STATUS_JOINING -> Joining("joining")
            STATUS_JOINED -> Idle // caller replaces with Joined once the ticket parses
            else -> Failed(errorMessage ?: "unknown join status $status")
        }
    }
}

/**
 * OD-2: the packed nativeJoinTicket string "session|slot|version|nonce|key_hex|tick"
 * parsed into typed fields; null result means the string was malformed.
 */
data class JoinTicket(
    val sessionId: Long,
    val slotId: Long,
    val version: Long,
    val nonce: ULong,
    val frameKeyHex: String,
    val tick: ULong,
) {
    companion object {
        const val FIELD_COUNT: Int = 6

        /** Parses the packed ticket; null on any malformed input, never throws. */
        fun parse(packed: String?): JoinTicket? {
            if (packed == null) return null
            val fields = packed.split("|")
            if (fields.size != FIELD_COUNT) return null
            // Fields 0-3 and 5 are numbers; field 4 is the frame key's hex.
            val sessionId = fields[0].toLongOrNull() ?: return null
            val slotId = fields[1].toLongOrNull() ?: return null
            val version = fields[2].toLongOrNull() ?: return null
            // Nonce and tick are full-range u64 on the wire (captured host
            // replies carry values above Long.MAX_VALUE); parse unsigned.
            val nonce = fields[3].toULongOrNull() ?: return null
            val key = fields[4]
            if (key.isEmpty() || key.length % 2 != 0) return null
            if (key.any { c -> c !in '0'..'9' && c !in 'a'..'f' }) return null
            val tick = fields[5].toULongOrNull() ?: return null
            return JoinTicket(sessionId, slotId, version, nonce, key, tick)
        }
    }
}

interface PokoHost {
    fun onStateChanged(state: Int)
    fun onError(code: Int, message: String)
    fun onReplayReady(replayId: Long)

    /** OD-2: join-flow progress, surfaced to the Compose chrome's footer. */
    fun onJoinStateChanged(state: JoinState) {}
}

object PokoNativeBridge {
    const val ABI_VERSION: Int = PokoProtocol.ABI_VERSION

    /** Default socket timeout for the join flow, in milliseconds (spec: 5000). */
    const val JOIN_TIMEOUT_MS: Int = 5000

    init {
        System.loadLibrary("poko_client")
    }

    fun encodeConfig(width: Int, height: Int, dpiScale: Float): ByteArray {
        return PokoProtocol.encodeConfig(width, height, dpiScale)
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

    // --- OD-2: join surface — all synchronous, called from the Join thread only.
    // 0 = error (see nativeLastError); non-zero = join started or already joined.
    external fun nativeJoinStart(
        handle: Long,
        endpoint: String,
        idToken: String,
        requestId: String,
        timeoutMs: Int,
    ): Long
    // Enum as Int: 0 idle, 1 connecting, 2 signing_in, 3 joining, 4 joined, 5 failed.
    external fun nativeJoinStatus(handle: Long): Int
    // Packed "session|slot|version|nonce|key_hex|tick" once joined; null before.
    external fun nativeJoinTicket(handle: Long): String?
    external fun nativeJoinSendInput(handle: Long, fieldId: Int, value: Long): Boolean
    external fun nativeJoinClose(handle: Long)

    fun decodeAccessibilityTree(bytes: ByteArray?): List<PokoAccessibilityNode> {
        return PokoProtocol.decodeAccessibilityTree(bytes)
    }

    /** Parses the native packed ticket into a typed [JoinTicket]; null when malformed. */
    fun decodeJoinTicket(packed: String?): JoinTicket? {
        return JoinTicket.parse(packed)
    }
}

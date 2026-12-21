package com.poko.client

import android.util.Log
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.util.concurrent.atomic.AtomicBoolean

/**
 * OD-2 D2: runs the native join flow off the Compose main thread and reports
 * progress through the previously-unused [PokoHost] callback.
 *
 * Threading invariant (spec locked decision 6): every join call is serialized
 * on one `Dispatchers.IO` coroutine — [nativeJoinStatus] is the only
 * cross-thread read the bridge allows, and the bridge takes the registry
 * mutex internally for the state it shares. The controller never calls a
 * join function from the main thread.
 *
 * Milestones are logged under the `PokoNet` tag so the device smoke's
 * `logcat -d -s PokoX PokoNet` sweep can assert them (D4): connect, signin,
 * ticket, and "joined session=N".
 */
class JoinController(
    private val nativeHandle: Long,
    private val host: PokoHost,
    private val bridge: Bridge = PokoBridge,
) {
    /** Indirection over [PokoNativeBridge] so JVM tests can fake the natives. */
    interface Bridge {
        fun joinStart(handle: Long, endpoint: String, idToken: String, requestId: String, timeoutMs: Int): Long
        fun joinStatus(handle: Long): Int
        fun joinTicket(handle: Long): String?
        fun joinSendInput(handle: Long, fieldId: Int, value: Long): Boolean
        fun joinClose(handle: Long)
        fun lastError(): Int
    }

    private object PokoBridge : Bridge {
        override fun joinStart(handle: Long, endpoint: String, idToken: String, requestId: String, timeoutMs: Int) =
            PokoNativeBridge.nativeJoinStart(handle, endpoint, idToken, requestId, timeoutMs)
        override fun joinStatus(handle: Long) = PokoNativeBridge.nativeJoinStatus(handle)
        override fun joinTicket(handle: Long) = PokoNativeBridge.nativeJoinTicket(handle)
        override fun joinSendInput(handle: Long, fieldId: Int, value: Long) =
            PokoNativeBridge.nativeJoinSendInput(handle, fieldId, value)
        override fun joinClose(handle: Long) = PokoNativeBridge.nativeJoinClose(handle)
        override fun lastError() = PokoNativeBridge.nativeLastError()
    }

    private val inFlight = AtomicBoolean(false)

    /**
     * Runs the full join: start, wait for the terminal state, parse the
     * ticket, report every transition through [PokoHost.onJoinStateChanged].
     * A second join while one is in flight is ignored (the spec's
     * single-coroutine guard). Blocking — invoke from [Dispatchers.IO] only.
     */
    suspend fun join(endpoint: String, idToken: String, requestId: String): Unit =
        withContext(Dispatchers.IO) {
            if (!inFlight.compareAndSet(false, true)) {
                Log.i(TAG, "join already in flight; ignoring the second start")
                return@withContext
            }
            try {
                runJoin(endpoint, idToken, requestId)
            } finally {
                inFlight.set(false)
            }
        }

    private suspend fun runJoin(endpoint: String, idToken: String, requestId: String): Unit =
        withContext(Dispatchers.IO) {
            val started = bridge.joinStart(
                nativeHandle, endpoint, idToken, requestId, PokoNativeBridge.JOIN_TIMEOUT_MS,
            )
            if (started == 0L) {
                val message = "join start failed (code ${bridge.lastError()})"
                Log.e(TAG, message)
                host.onJoinStateChanged(JoinState.Failed(message))
                return@withContext
            }
            Log.i(TAG, "connect")
            host.onJoinStateChanged(JoinState.Joining("connecting"))

            var lastStatus = JoinState.STATUS_CONNECTING
            while (true) {
                val status = bridge.joinStatus(nativeHandle)
                if (status != lastStatus) {
                    lastStatus = status
                    when (status) {
                        JoinState.STATUS_SIGNING_IN -> {
                            Log.i(TAG, "signin")
                            host.onJoinStateChanged(JoinState.Joining("signing_in"))
                        }
                        JoinState.STATUS_JOINING -> {
                            host.onJoinStateChanged(JoinState.Joining("joining"))
                        }
                    }
                }
                if (status == JoinState.STATUS_JOINED || status == JoinState.STATUS_FAILED) break
                Thread.sleep(POLL_INTERVAL_MS)
            }

            if (lastStatus == JoinState.STATUS_FAILED) {
                val message = "join failed (code ${bridge.lastError()})"
                Log.e(TAG, message)
                host.onJoinStateChanged(JoinState.Failed(message))
                return@withContext
            }
            Log.i(TAG, "ticket")
            val ticket = JoinTicket.parse(bridge.joinTicket(nativeHandle))
            if (ticket == null) {
                val message = "joined but the ticket did not parse"
                Log.e(TAG, message)
                host.onJoinStateChanged(JoinState.Failed(message))
                return@withContext
            }
            Log.i(TAG, "joined session=${ticket.sessionId}")
            host.onJoinStateChanged(JoinState.Joined(ticket))
        }

    /** Full teardown: back to [JoinState.Idle]. Blocking; call off the main thread. */
    suspend fun close(): Unit = withContext(Dispatchers.IO) {
        bridge.joinClose(nativeHandle)
        host.onJoinStateChanged(JoinState.Idle)
    }

    /**
     * Sends one framed input on the joined session (the smoke's one-input
     * send). Returns false when not joined or the send failed. Call off the
     * main thread — the native side transacts on the socket.
     */
    fun sendInput(fieldId: Int, value: Long): Boolean =
        bridge.joinSendInput(nativeHandle, fieldId, value)

    companion object {
        private const val TAG = "PokoNet"
        private const val POLL_INTERVAL_MS = 50L
    }
}

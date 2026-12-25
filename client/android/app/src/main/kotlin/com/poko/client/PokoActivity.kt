package com.poko.client

import android.content.Intent
import android.os.Bundle
import android.util.Log
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.launch

/**
 * SHL-15/16/17: Main Android client Activity owning the opaque JNI engine
 * handle, Jetpack Compose chrome over the embedded game surface, and
 * pause/resume/destroy lifecycle mapping.
 *
 * OD-2: the smoke drives a join through intent extras — `--es poko_endpoint
 * ws://127.0.0.1:7778 --es poko_token <jwt>` — which auto-start a join in
 * onCreate; the Compose Join button drives the same JoinController by hand.
 */
class PokoActivity : ComponentActivity(), PokoHost {
    var nativeHandle: Long = 0L
        private set

    private val joinScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private var joinController: JoinController? = null

    // Thread-safe join state for the Compose footer: JoinController writes
    // from Dispatchers.IO, the chrome collects on the main thread.
    private val joinStateFlow = MutableStateFlow<JoinState>(JoinState.Idle)

    // Extras captured at onCreate so the footer's Join button can (re)start a
    // join without re-reading the intent; empty until the smoke provides them.
    private var storedEndpoint: String? = null
    private var storedToken: String? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val metrics = resources.displayMetrics
        val width = metrics.widthPixels.coerceAtLeast(1)
        val height = metrics.heightPixels.coerceAtLeast(1)
        val config = PokoNativeBridge.encodeConfig(width, height, metrics.density)
        nativeHandle = PokoNativeBridge.nativeCreate(config)
        check(nativeHandle != 0L && PokoNativeBridge.nativeIsValidHandle(nativeHandle)) {
            "Failed to create native Poko handle: error=${PokoNativeBridge.nativeLastError()}"
        }
        Log.i("PokoX", "onCreate handle=0x${nativeHandle.toString(16)}")
        joinController = JoinController(nativeHandle, this)
        setContent {
            PokoShellScreen(
                nativeHandle = nativeHandle,
                joinState = joinStateFlow,
                onJoin = ::onJoinTapped,
            )
        }
        maybeAutoJoin(intent)
    }

    /** The footer's Join tap: uses the captured smoke extras when present. */
    internal fun onJoinTapped() {
        val endpoint = storedEndpoint
        val token = storedToken
        if (endpoint.isNullOrEmpty() || token.isNullOrEmpty()) {
            Log.i("PokoX", "Join tapped without endpoint/token extras; nothing to join")
            return
        }
        startJoin(endpoint, token)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        maybeAutoJoin(intent)
    }

    /**
     * The smoke path: endpoint + token extras present → auto-join. Token
     * absent with endpoint present stays Idle (no crash, an info line in
     * logcat), per the spec's edge-case table.
     */
    private fun maybeAutoJoin(intent: Intent?) {
        val endpoint = intent?.getStringExtra(EXTRA_ENDPOINT)
        if (endpoint == null) return
        val token = intent.getStringExtra(EXTRA_TOKEN)
        if (token.isNullOrEmpty()) {
            Log.i("PokoX", "poko_endpoint present without poko_token; staying Idle")
            return
        }
        storedEndpoint = endpoint
        storedToken = token
        startJoin(endpoint, token)
    }

    private fun startJoin(endpoint: String, token: String) {
        val controller = joinController ?: return
        joinScope.launch { controller.join(endpoint, token, REQUEST_ID) }
    }

    internal fun requestJoin(endpoint: String, token: String) = startJoin(endpoint, token)

    override fun onPause() {
        if (nativeHandle != 0L) {
            PokoNativeBridge.nativePause(nativeHandle)
            Log.i("PokoX", "onPause paused=${PokoNativeBridge.nativeIsPaused(nativeHandle)}")
        }
        super.onPause()
    }

    override fun onResume() {
        super.onResume()
        if (nativeHandle != 0L) {
            PokoNativeBridge.nativeResume(nativeHandle)
            Log.i("PokoX", "onResume paused=${PokoNativeBridge.nativeIsPaused(nativeHandle)}")
        }
    }

    override fun onDestroy() {
        joinScope.cancel()
        if (nativeHandle != 0L) {
            Log.i("PokoX", "onDestroy handle=0x${nativeHandle.toString(16)}")
            PokoNativeBridge.nativeJoinClose(nativeHandle)
            PokoNativeBridge.nativeDestroy(nativeHandle)
            nativeHandle = 0L
        }
        super.onDestroy()
    }

    // --- PokoHost: join state surfaces into logcat here and Compose state in
    // the chrome (the shell passes `this` as the state holder).

    override fun onStateChanged(state: Int) {}

    override fun onError(code: Int, message: String) {
        Log.w("PokoX", "bridge error $code: $message")
    }

    override fun onReplayReady(replayId: Long) {}

    override fun onJoinStateChanged(state: JoinState) {
        when (state) {
            is JoinState.Failed -> Log.w("PokoX", "join failed: ${state.message}")
            is JoinState.Joined ->
                Log.i("PokoX", "join state joined session=${state.ticket.sessionId}")
            else -> {}
        }
    }

    companion object {
        const val EXTRA_ENDPOINT = "poko_endpoint"
        const val EXTRA_TOKEN = "poko_token"
        private const val REQUEST_ID = "od2-shell-join"
    }
}

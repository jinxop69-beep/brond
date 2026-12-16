package app.solochat

import android.Manifest
import android.annotation.SuppressLint
import android.app.Activity
import android.content.ActivityNotFoundException
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.net.Uri
import android.os.Bundle
import android.os.Build
import android.view.ViewGroup
import android.view.WindowInsets
import android.webkit.CookieManager
import android.webkit.JavascriptInterface
import android.webkit.PermissionRequest
import android.webkit.ValueCallback
import android.webkit.WebChromeClient
import android.webkit.WebResourceRequest
import android.webkit.WebSettings
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.Toast

class MainActivity : Activity() {
    private lateinit var web: WebView
    private var fileCallback: ValueCallback<Array<Uri>>? = null
    private var pendingPermission: PermissionRequest? = null
    private var lastToast = 0L

    private val script by lazy { assets.open("solochat.js").bufferedReader().use { it.readText() } }

    @SuppressLint("SetJavaScriptEnabled")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        web = WebView(this)
        web.layoutParams = ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT)
        setContentView(web)

        // Android 15 dibuja la app debajo de la barra de estado: dejar hueco arriba, abajo y para el teclado.
        web.setOnApplyWindowInsetsListener { v, insets ->
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                val i = insets.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.ime() or WindowInsets.Type.displayCutout())
                v.setPadding(i.left, i.top, i.right, i.bottom)
            } else {
                @Suppress("DEPRECATION")
                v.setPadding(insets.systemWindowInsetLeft, insets.systemWindowInsetTop, insets.systemWindowInsetRight, insets.systemWindowInsetBottom)
            }
            insets
        }

        CookieManager.getInstance().apply {
            setAcceptCookie(true)
            setAcceptThirdPartyCookies(web, true)
        }

        web.settings.apply {
            javaScriptEnabled = true
            domStorageEnabled = true
            mediaPlaybackRequiresUserGesture = true
            cacheMode = WebSettings.LOAD_DEFAULT
            // Que Instagram vea un Chrome normal y no la "vista web" de una app.
            userAgentString = userAgentString.replace("; wv", "").replace(Regex("Version/\\d+\\.\\d+ "), "")
        }

        web.addJavascriptInterface(Bridge(), "SoloChat")
        web.webViewClient = Client()
        web.webChromeClient = Chrome()

        if (savedInstanceState != null) web.restoreState(savedInstanceState) else web.loadUrl(UrlPolicy.INBOX)
    }

    private fun showBlocked() {
        val now = System.currentTimeMillis()
        if (now - lastToast < 2500) return
        lastToast = now
        Toast.makeText(this, R.string.blocked, Toast.LENGTH_SHORT).show()
    }

    private fun openOutside(url: String) {
        val target = Uri.parse(url).let { u ->
            // Enlaces de l.instagram.com llevan el destino real en ?u=
            if (u.host == "l.instagram.com") u.getQueryParameter("u")?.let(Uri::parse) ?: u else u
        }
        try {
            startActivity(Intent(Intent.ACTION_VIEW, target))
        } catch (_: ActivityNotFoundException) {
        }
    }

    /** Aplica la regla; devuelve true si la dirección NO debe cargarse aquí. */
    private fun intercept(url: String): Boolean = when (UrlPolicy.decide(url)) {
        UrlPolicy.Decision.ALLOW -> false
        UrlPolicy.Decision.HOME -> { web.loadUrl(UrlPolicy.INBOX); true }
        UrlPolicy.Decision.BLOCK -> { showBlocked(); true }
        UrlPolicy.Decision.EXTERNAL -> { openOutside(url); true }
    }

    inner class Client : WebViewClient() {
        override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean {
            if (!request.isForMainFrame) return false
            return intercept(request.url.toString())
        }

        override fun onPageStarted(view: WebView, url: String, favicon: Bitmap?) {
            when (UrlPolicy.decide(url)) {
                UrlPolicy.Decision.HOME -> { view.stopLoading(); view.loadUrl(UrlPolicy.INBOX) }
                UrlPolicy.Decision.BLOCK -> { view.stopLoading(); showBlocked(); view.loadUrl(UrlPolicy.INBOX) }
                else -> view.evaluateJavascript(script, null)
            }
        }

        override fun onPageCommitVisible(view: WebView, url: String) { view.evaluateJavascript(script, null) }
        override fun onPageFinished(view: WebView, url: String) {
            view.evaluateJavascript(script, null)
            CookieManager.getInstance().flush()
        }

        // Instagram cambia de "página" sin recargar: aquí se ve cada cambio de dirección.
        override fun doUpdateVisitedHistory(view: WebView, url: String, isReload: Boolean) {
            when (UrlPolicy.decide(url)) {
                UrlPolicy.Decision.HOME -> view.loadUrl(UrlPolicy.INBOX)
                UrlPolicy.Decision.BLOCK -> { showBlocked(); view.loadUrl(UrlPolicy.INBOX) }
                else -> {}
            }
        }
    }

    inner class Chrome : WebChromeClient() {
        override fun onShowFileChooser(view: WebView, callback: ValueCallback<Array<Uri>>, params: FileChooserParams): Boolean {
            fileCallback?.onReceiveValue(null)
            fileCallback = callback
            return try {
                startActivityForResult(params.createIntent(), REQ_FILE)
                true
            } catch (_: ActivityNotFoundException) {
                fileCallback = null
                false
            }
        }

        // Notas de voz: pide el micrófono solo cuando lo usas.
        override fun onPermissionRequest(request: PermissionRequest) {
            runOnUiThread {
                val wantsAudio = PermissionRequest.RESOURCE_AUDIO_CAPTURE in request.resources
                if (!wantsAudio) { request.deny(); return@runOnUiThread }
                if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) {
                    request.grant(arrayOf(PermissionRequest.RESOURCE_AUDIO_CAPTURE))
                } else {
                    pendingPermission = request
                    requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), REQ_MIC)
                }
            }
        }
    }

    inner class Bridge {
        @JavascriptInterface fun blocked() = runOnUiThread { showBlocked() }
    }

    @Deprecated("Activity API")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        if (requestCode == REQ_FILE) {
            fileCallback?.onReceiveValue(WebChromeClient.FileChooserParams.parseResult(resultCode, data))
            fileCallback = null
        } else super.onActivityResult(requestCode, resultCode, data)
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        if (requestCode == REQ_MIC) {
            val req = pendingPermission ?: return
            pendingPermission = null
            if (grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED)
                req.grant(arrayOf(PermissionRequest.RESOURCE_AUDIO_CAPTURE)) else req.deny()
        }
    }

    @Deprecated("Activity API")
    override fun onBackPressed() {
        if (web.canGoBack()) web.goBack() else super.onBackPressed()
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        web.saveState(outState)
    }

    override fun onPause() {
        super.onPause()
        CookieManager.getInstance().flush()
    }

    companion object {
        private const val REQ_FILE = 1
        private const val REQ_MIC = 2
    }
}

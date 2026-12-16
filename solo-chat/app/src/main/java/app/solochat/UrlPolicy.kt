package app.solochat

import java.net.URI

/** Decide qué hacer con cada dirección: solo se deja entrar a los mensajes (y al inicio de sesión). */
object UrlPolicy {
    const val INBOX = "https://www.instagram.com/direct/inbox/"

    enum class Decision { ALLOW, HOME, BLOCK, EXTERNAL }

    private val instagramHosts = setOf("instagram.com", "www.instagram.com", "m.instagram.com")

    /** Hosts que solo hacen falta para iniciar sesión o verificar la cuenta. */
    private val loginHosts = setOf(
        "accountscenter.instagram.com", "auth.instagram.com",
        "www.facebook.com", "m.facebook.com", "facebook.com", "accountscenter.facebook.com",
    )

    /** Rutas de Instagram permitidas: mensajes y lo necesario para entrar en la cuenta. */
    private val allowedPrefixes = listOf(
        "/direct", "/accounts", "/challenge", "/two_factor", "/auth_platform", "/consent", "/oauth",
    )

    fun decide(url: String): Decision {
        val uri = try { URI(url) } catch (_: Exception) { return Decision.BLOCK }
        val scheme = uri.scheme?.lowercase() ?: return Decision.BLOCK
        if (scheme == "about" || scheme == "blob" || scheme == "data") return Decision.ALLOW
        if (scheme != "http" && scheme != "https") return Decision.EXTERNAL
        val host = uri.host?.lowercase() ?: return Decision.BLOCK
        if (host in loginHosts) return Decision.ALLOW
        if (host == "l.instagram.com") return Decision.EXTERNAL // enlaces de fuera que te mandan por chat
        if (host !in instagramHosts) {
            return if (host.endsWith(".instagram.com") || host.endsWith(".cdninstagram.com") || host.endsWith(".fbcdn.net"))
                Decision.BLOCK else Decision.EXTERNAL
        }
        val path = (uri.path ?: "").ifEmpty { "/" }
        if (path == "/") return Decision.HOME
        val ok = allowedPrefixes.any { path == it || path.startsWith("$it/") }
        return if (ok) Decision.ALLOW else Decision.BLOCK
    }
}

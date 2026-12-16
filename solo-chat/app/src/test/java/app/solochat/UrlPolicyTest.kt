package app.solochat

import app.solochat.UrlPolicy.Decision.*
import org.junit.Assert.assertEquals
import org.junit.Test

class UrlPolicyTest {
    private fun d(u: String) = UrlPolicy.decide(u)

    @Test fun chatsAllowed() {
        assertEquals(ALLOW, d("https://www.instagram.com/direct/inbox/"))
        assertEquals(ALLOW, d("https://www.instagram.com/direct/t/1234567890/"))
        assertEquals(ALLOW, d("https://instagram.com/direct/requests/"))
    }

    @Test fun loginAllowed() {
        assertEquals(ALLOW, d("https://www.instagram.com/accounts/login/?next=%2Fdirect%2Finbox%2F"))
        assertEquals(ALLOW, d("https://www.instagram.com/challenge/abc/"))
        assertEquals(ALLOW, d("https://accountscenter.instagram.com/"))
    }

    @Test fun homeGoesToInbox() {
        assertEquals(HOME, d("https://www.instagram.com/"))
        assertEquals(HOME, d("https://www.instagram.com"))
    }

    @Test fun distractionsBlocked() {
        for (u in listOf(
            "https://www.instagram.com/reels/",
            "https://www.instagram.com/reel/C1abc/",
            "https://www.instagram.com/explore/",
            "https://www.instagram.com/stories/someone/123/",
            "https://www.instagram.com/p/C1abc/",
            "https://www.instagram.com/someone/",
            "https://www.instagram.com/directx/",
        )) assertEquals(u, BLOCK, d(u))
    }

    @Test fun outsideLinksOpenInBrowser() {
        assertEquals(EXTERNAL, d("https://l.instagram.com/?u=https%3A%2F%2Fexample.com"))
        assertEquals(EXTERNAL, d("https://example.com/"))
        assertEquals(EXTERNAL, d("mailto:a@b.c"))
    }
}

package com.mlab.road.rash

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.Timeout
import java.net.InetAddress
import java.net.ServerSocket
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

class OkplayHttpTest {
    @get:Rule
    val limit: Timeout = Timeout.seconds(20)

    private val server = ServerSocket(0, 5, InetAddress.getLoopbackAddress())
    private val url = "http://127.0.0.1:${server.localPort}/okplay.php"
    private val requests = LinkedBlockingQueue<String>()

    @After
    fun close() = server.close()

    /** Answers one connection per reply; null hangs up without a word. */
    private fun answer(vararg replies: String?) = thread(isDaemon = true) {
        for (reply in replies) {
            server.accept().use { socket ->
                val input = socket.getInputStream()
                val head = StringBuilder()
                while (!head.endsWith("\r\n\r\n")) {
                    val next = input.read()
                    if (next < 0) return@thread
                    head.append(next.toChar())
                }
                val length = Regex("(?i)content-length: (\\d+)").find(head)!!.groupValues[1].toInt()
                requests.add(head.toString() + String(input.readNBytes(length)))
                if (reply != null) socket.getOutputStream().write(reply.toByteArray())
            }
        }
    }

    private fun reply(status: String, body: String) =
        "HTTP/1.1 $status\r\nContent-Length: ${body.toByteArray().size}\r\nConnection: close\r\n\r\n$body"

    @Test
    fun postsTheFormAndReturnsStatusAndBody() {
        answer(reply("200 OK", "ok 1.2.3.4\nroom ä\n"))
        assertEquals("200\nok 1.2.3.4\nroom ä\n", String(OkplayHttp.post(url, "a=list&app=x".toByteArray())))
        val request = requests.poll(5, TimeUnit.SECONDS)!!
        assertTrue(request.startsWith("POST /okplay.php "))
        assertTrue(request.endsWith("\r\n\r\na=list&app=x"))
    }

    @Test
    fun keepsTheServersErrorText() {
        answer(reply("403 Forbidden", "error bad key\n"))
        assertEquals("403\nerror bad key\n", String(OkplayHttp.post(url, ByteArray(0))))
    }

    @Test
    fun reportsAServerThatIsNotThere() {
        server.close()
        assertTrue(String(OkplayHttp.post(url, ByteArray(0))).startsWith("0\n"))
    }

    @Test
    fun reportsAServerThatHangsUp() {
        answer(null, null, null, null, null, null)
        assertTrue(String(OkplayHttp.post(url, "a=list".toByteArray())).startsWith("0\n"))
    }
}

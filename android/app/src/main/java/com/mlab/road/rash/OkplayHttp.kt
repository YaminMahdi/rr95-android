package com.mlab.road.rash

import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL

/** One form POST to the online play room server, for src/online/oknative.cpp. After okplay's OkplayHttp.java (MIT). */
object OkplayHttp {
    private const val CONNECT_MS = 6000
    private const val READ_MS = 8000
    private const val MOST_BYTES = 1 shl 20
    private const val ATTEMPTS = 3

    /** "<status>\n<body>", or "0\n<reason>" without an answer. Never throws: native code calls this. */
    fun post(url: String, body: ByteArray): ByteArray {
        var reason: Exception? = null
        repeat(ATTEMPTS) { attempt ->
            try {
                return postOnce(url, body, fresh = attempt > 0)
            } catch (e: Exception) {
                reason = e
                // A kept-alive connection the server has closed fails at once and is worth another try. A server
                // that cannot be reached or is slow is not: the caller asks again soon anyway.
                if (e.javaClass != IOException::class.java && e !is java.io.EOFException) return failure(e)
            }
        }
        return failure(reason)
    }

    private fun failure(reason: Exception?) = "0\n$reason".toByteArray()

    private fun postOnce(url: String, body: ByteArray, fresh: Boolean): ByteArray {
        val connection = URL(url).openConnection() as HttpURLConnection
        try {
            connection.connectTimeout = CONNECT_MS
            connection.readTimeout = READ_MS
            connection.requestMethod = "POST"
            connection.doOutput = true
            connection.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
            connection.setRequestProperty("User-Agent", "oknative-Android")
            if (fresh) connection.setRequestProperty("Connection", "close")
            connection.setFixedLengthStreamingMode(body.size)
            connection.outputStream.use { it.write(body) }
            val status = connection.responseCode
            val stream = if (status < 400) connection.inputStream else connection.errorStream
            val text = stream?.use { input ->
                val out = java.io.ByteArrayOutputStream()
                val buffer = ByteArray(8192)
                while (out.size() < MOST_BYTES) {
                    val count = input.read(buffer)
                    if (count < 0) break
                    out.write(buffer, 0, count)
                }
                out.toByteArray()
            } ?: ByteArray(0)
            return "$status\n".toByteArray() + text
        } finally {
            connection.disconnect()
        }
    }
}

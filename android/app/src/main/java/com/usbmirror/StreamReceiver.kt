package com.usbmirror

import android.view.Surface
import org.json.JSONObject
import java.io.BufferedInputStream
import java.io.DataInputStream
import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.atomic.AtomicBoolean

/**
 * USBMirror v1 TCP receiver.
 * The PC connection is exposed to localhost by: adb reverse tcp:27183 tcp:27183
 */
class StreamReceiver(
    private val surface: Surface,
    private val onStatus: (String) -> Unit,
    private val onStopped: () -> Unit
) {
    private val running = AtomicBoolean(false)
    @Volatile private var socket: Socket? = null
    private var worker: Thread? = null

    fun start() {
        if (!running.compareAndSet(false, true)) return
        worker = Thread({ receiveLoop() }, "USBMirror-Receiver").also { it.start() }
    }

    fun stop() {
        running.set(false)
        try { socket?.close() } catch (_: Exception) {}
        worker?.interrupt()
        worker = null
    }

    private fun receiveLoop() {
        var decoder: H264Decoder? = null
        try {
            onStatus("กำลังเชื่อมต่อ 127.0.0.1:27183...")
            val s = Socket()
            socket = s
            s.tcpNoDelay = true
            s.connect(InetSocketAddress("127.0.0.1", 27183), 3000)
            val input = DataInputStream(BufferedInputStream(s.getInputStream()))
            onStatus("เชื่อมต่อแล้ว • รอข้อมูลภาพ")

            while (running.get()) {
                val magic = ByteArray(4)
                input.readFully(magic)
                if (!magic.contentEquals(byteArrayOf(0x55, 0x53, 0x4d, 0x52))) {
                    throw IllegalStateException("ข้อมูลโปรโตคอลไม่ถูกต้อง")
                }
                val version = input.readUnsignedByte()
                val type = input.readUnsignedByte()
                input.readUnsignedShort() // flags
                val length = input.readInt()
                if (version != 1 || length < 0 || length > 16 * 1024 * 1024) {
                    throw IllegalStateException("เวอร์ชันหรือขนาดแพ็กเก็ตไม่ถูกต้อง")
                }
                val payload = ByteArray(length)
                input.readFully(payload)

                when (type) {
                    1 -> {
                        val config = JSONObject(String(payload, Charsets.UTF_8))
                        if (!config.optString("codec").equals("h264", true)) {
                            throw IllegalStateException("รองรับเฉพาะ H.264")
                        }
                        val width = config.getInt("width")
                        val height = config.getInt("height")
                        if (width <= 0 || height <= 0 || width > 8192 || height > 8192) {
                            throw IllegalStateException("ขนาดภาพไม่ถูกต้อง")
                        }
                        decoder?.close()
                        decoder = H264Decoder(surface, width, height)
                        onStatus("รับสัญญาณแล้ว • ${width}×${height}")
                    }
                    2 -> {
                        val activeDecoder = decoder
                            ?: throw IllegalStateException("ยังไม่ได้รับค่าตั้งค่าวิดีโอ")
                        activeDecoder.decode(payload)
                    }
                    3 -> break
                    else -> throw IllegalStateException("ไม่รู้จักชนิดแพ็กเก็ต")
                }
            }
        } catch (e: Exception) {
            if (running.get()) onStatus("เชื่อมต่อไม่สำเร็จ: ${e.message ?: "ไม่ทราบสาเหตุ"}")
        } finally {
            running.set(false)
            try { decoder?.close() } catch (_: Exception) {}
            try { socket?.close() } catch (_: Exception) {}
            socket = null
            onStopped()
        }
    }
}

package com.usbmirror

import android.media.MediaCodec
import android.media.MediaFormat
import android.view.Surface
import java.nio.ByteBuffer

/** Low-latency H.264 Annex-B decoder rendered directly to a SurfaceView. */
class H264Decoder(
    surface: Surface,
    width: Int,
    height: Int
) {
    private val codec: MediaCodec

    init {
        val format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, width, height)
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            format.setInteger(MediaFormat.KEY_LOW_LATENCY, 1)
        }
        codec = MediaCodec.createDecoderByType(MediaFormat.MIMETYPE_VIDEO_AVC)
        codec.configure(format, surface, null, 0)
        codec.start()
    }

    fun decode(data: ByteArray) {
        val inputIndex = codec.dequeueInputBuffer(10_000)
        if (inputIndex >= 0) {
            val input: ByteBuffer = codec.getInputBuffer(inputIndex)
                ?: throw IllegalStateException("ไม่สามารถรับบัฟเฟอร์วิดีโอได้")
            input.clear()
            if (data.size > input.remaining()) {
                codec.queueInputBuffer(inputIndex, 0, 0, 0, MediaCodec.BUFFER_FLAG_CODEC_CONFIG)
                throw IllegalArgumentException("เฟรมวิดีโอมีขนาดใหญ่เกินบัฟเฟอร์")
            }
            input.put(data)
            codec.queueInputBuffer(inputIndex, 0, data.size, System.nanoTime() / 1000L, 0)
        }
        val info = MediaCodec.BufferInfo()
        var outputIndex = codec.dequeueOutputBuffer(info, 0)
        while (outputIndex >= 0) {
            codec.releaseOutputBuffer(outputIndex, true)
            outputIndex = codec.dequeueOutputBuffer(info, 0)
        }
    }

    fun close() {
        try { codec.stop() } catch (_: Exception) {}
        try { codec.release() } catch (_: Exception) {}
    }
}

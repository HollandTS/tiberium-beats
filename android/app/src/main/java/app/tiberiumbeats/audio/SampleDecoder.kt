// Tiberium Beats - decodes sound files (WAV, MP3, OGG, FLAC, M4A...) to float.
// SPDX-License-Identifier: GPL-3.0-or-later
package app.tiberiumbeats.audio

import android.media.AudioFormat
import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import java.io.File
import java.nio.ByteOrder

class DecodedSample(val left: FloatArray, val right: FloatArray?, val sampleRate: Float)

object SampleDecoder {
    private const val MAX_SECONDS = 30

    fun decode(file: File): DecodedSample = decodeWith(MAX_SECONDS.toFloat()) { it.setDataSource(file.absolutePath) }

    /** Decodes a file in the app's assets (stored uncompressed), keeping at most [maxSeconds]. */
    fun decodeAsset(assets: android.content.res.AssetManager, path: String, maxSeconds: Float): DecodedSample =
        assets.openFd(path).use { fd -> decodeWith(maxSeconds) { it.setDataSource(fd.fileDescriptor, fd.startOffset, fd.length) } }

    private fun decodeWith(maxSeconds: Float, source: (MediaExtractor) -> Unit): DecodedSample {
        val ex = MediaExtractor()
        try {
            source(ex)
            var track = -1
            var format: MediaFormat? = null
            for (i in 0 until ex.trackCount) {
                val f = ex.getTrackFormat(i)
                if (f.getString(MediaFormat.KEY_MIME)?.startsWith("audio/") == true) {
                    track = i; format = f; break
                }
            }
            require(track >= 0 && format != null) { "No audio found in this file" }
            ex.selectTrack(track)
            val mime = format.getString(MediaFormat.KEY_MIME)!!
            var sampleRate = format.getInteger(MediaFormat.KEY_SAMPLE_RATE)
            var channels = format.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
            var encoding = AudioFormat.ENCODING_PCM_16BIT

            val codec = MediaCodec.createDecoderByType(mime)
            codec.configure(format, null, null, 0)
            codec.start()
            val left = FloatList()
            val right = FloatList()
            val info = MediaCodec.BufferInfo()
            var inputDone = false
            var outputDone = false
            try {
                while (!outputDone) {
                    if (!inputDone) {
                        val inIdx = codec.dequeueInputBuffer(10_000)
                        if (inIdx >= 0) {
                            val buf = codec.getInputBuffer(inIdx)!!
                            val n = ex.readSampleData(buf, 0)
                            if (n < 0) {
                                codec.queueInputBuffer(inIdx, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                                inputDone = true
                            } else {
                                codec.queueInputBuffer(inIdx, 0, n, ex.sampleTime, 0)
                                ex.advance()
                            }
                        }
                    }
                    val outIdx = codec.dequeueOutputBuffer(info, 10_000)
                    when {
                        outIdx == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                            val of = codec.outputFormat
                            sampleRate = of.getInteger(MediaFormat.KEY_SAMPLE_RATE)
                            channels = of.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
                            if (of.containsKey(MediaFormat.KEY_PCM_ENCODING))
                                encoding = of.getInteger(MediaFormat.KEY_PCM_ENCODING)
                        }
                        outIdx >= 0 -> {
                            val buf = codec.getOutputBuffer(outIdx)!!.order(ByteOrder.LITTLE_ENDIAN)
                            buf.position(info.offset)
                            buf.limit(info.offset + info.size)
                            val ch = channels.coerceAtLeast(1)
                            if (encoding == AudioFormat.ENCODING_PCM_FLOAT) {
                                val fb = buf.asFloatBuffer()
                                while (fb.remaining() >= ch) {
                                    val l = fb.get()
                                    val r = if (ch > 1) fb.get() else l
                                    repeat(ch - 2) { fb.get() }
                                    left.add(l); right.add(r)
                                }
                            } else {
                                val sb = buf.asShortBuffer()
                                while (sb.remaining() >= ch) {
                                    val l = sb.get() / 32768f
                                    val r = if (ch > 1) sb.get() / 32768f else l
                                    repeat(ch - 2) { sb.get() }
                                    left.add(l); right.add(r)
                                }
                            }
                            codec.releaseOutputBuffer(outIdx, false)
                            if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) outputDone = true
                            if (left.size > maxSeconds * sampleRate) outputDone = true
                        }
                    }
                }
            } finally {
                codec.stop()
                codec.release()
            }
            require(left.size > 0) { "The file has no sound" }
            val l = left.toArray()
            val r = right.toArray()
            val mono = channels < 2 || l.contentEquals(r)
            return DecodedSample(l, if (mono) null else r, sampleRate.toFloat())
        } finally {
            ex.release()
        }
    }

    private class FloatList {
        private var data = FloatArray(1 shl 16)
        var size = 0
            private set
        fun add(v: Float) {
            if (size == data.size) data = data.copyOf(data.size * 2)
            data[size++] = v
        }
        fun toArray(): FloatArray = data.copyOf(size)
    }
}

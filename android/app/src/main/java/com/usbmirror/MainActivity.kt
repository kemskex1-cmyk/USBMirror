package com.usbmirror

import android.app.Activity
import android.os.Bundle
import android.view.Gravity
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

/**
 * USBMirror Android receiver bootstrap.
 *
 * The first milestone establishes the app shell and connection workflow.
 * H.264 MediaCodec decoding and full-screen rendering are implemented in a
 * subsequent milestone against protocol/STREAM_PROTOCOL.md.
 */
class MainActivity : Activity() {
    private lateinit var status: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val layout = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(32, 32, 32, 32)
        }

        val title = TextView(this).apply {
            text = "USBMirror"
            textSize = 28f
            gravity = Gravity.CENTER
        }
        status = TextView(this).apply {
            text = "พร้อมเชื่อมต่อผ่าน USB\nกรุณาเปิด USB debugging และตั้งค่า ADB reverse บนคอมพิวเตอร์"
            textSize = 16f
            gravity = Gravity.CENTER
            setPadding(0, 24, 0, 24)
        }
        val connect = Button(this).apply {
            text = "ตรวจสอบการเชื่อมต่อ"
            setOnClickListener { status.text = "แอปเริ่มต้นทำงานแล้ว\nรอ Windows Server ที่ 127.0.0.1:27183\nตัวรับส่งวิดีโอจะเพิ่มในขั้นตอนถัดไป" }
        }

        layout.addView(title)
        layout.addView(status)
        layout.addView(connect)
        setContentView(layout)
    }
}

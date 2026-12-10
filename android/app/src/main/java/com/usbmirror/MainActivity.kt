package com.usbmirror

import android.app.Activity
import android.graphics.Color
import android.os.Bundle
import android.view.Gravity
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

class MainActivity : Activity(), SurfaceHolder.Callback {
    private lateinit var status: TextView
    private lateinit var surfaceView: SurfaceView
    private lateinit var connectButton: Button
    private var receiver: StreamReceiver? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.statusBarColor = Color.BLACK
        window.navigationBarColor = Color.BLACK

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.BLACK)
        }
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(16, 10, 16, 10)
        }
        val title = TextView(this).apply {
            text = "USBMirror"
            textSize = 21f
            setTextColor(Color.WHITE)
        }
        status = TextView(this).apply {
            text = "ยังไม่ได้เชื่อมต่อ"
            textSize = 13f
            setTextColor(Color.LTGRAY)
            gravity = Gravity.END or Gravity.CENTER_VERTICAL
        }
        header.addView(title, LinearLayout.LayoutParams(0, 48, 1f))
        header.addView(status, LinearLayout.LayoutParams(0, 48, 1f))
        root.addView(header)

        surfaceView = SurfaceView(this).apply {
            setBackgroundColor(Color.rgb(12, 12, 12))
            holder.addCallback(this@MainActivity)
        }
        root.addView(surfaceView, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
        ))

        connectButton = Button(this).apply {
            text = "เชื่อมต่อ USB"
            setOnClickListener {
                if (receiver == null) connect() else disconnect()
            }
        }
        root.addView(connectButton, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, 56
        ).apply { setMargins(16, 8, 16, 16) })

        setContentView(root)
    }

    private fun connect() {
        val surface = surfaceView.holder.surface
        if (!surface.isValid) {
            status.text = "กำลังเตรียมหน้าจอ..."
            return
        }
        connectButton.isEnabled = false
        receiver = StreamReceiver(surface, { message ->
            runOnUiThread {
                status.text = message
                connectButton.isEnabled = true
                connectButton.text = if (receiver == null) "เชื่อมต่อ USB" else "ตัดการเชื่อมต่อ"
            }
        }, {
            runOnUiThread {
                receiver = null
                connectButton.isEnabled = true
                connectButton.text = "เชื่อมต่อ USB"
            }
        })
        receiver?.start()
    }

    private fun disconnect() {
        receiver?.stop()
        receiver = null
        connectButton.text = "เชื่อมต่อ USB"
        status.text = "ตัดการเชื่อมต่อแล้ว"
    }

    override fun surfaceCreated(holder: SurfaceHolder) {}
    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {}
    override fun surfaceDestroyed(holder: SurfaceHolder) { disconnect() }

    override fun onDestroy() {
        disconnect()
        super.onDestroy()
    }
}

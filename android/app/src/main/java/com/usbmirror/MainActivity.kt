package com.usbmirror

import android.app.Activity
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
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
            setPadding(0, 4, 0, 8)
        }

        // Keep the connection status on its own line so it cannot overlap
        // Android's system icons on wide landscape displays.
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(18, 8, 18, 10)
        }
        val title = TextView(this).apply {
            text = "USBMirror"
            textSize = 21f
            setTextColor(Color.WHITE)
            setGravity(Gravity.CENTER_VERTICAL)
        }
        status = TextView(this).apply {
            text = "ยังไม่ได้เชื่อมต่อ"
            textSize = 14f
            setTextColor(Color.LTGRAY)
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, 3, 0, 0)
        }
        header.addView(title, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        ))
        header.addView(status, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        ))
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
            textSize = 16f
            isAllCaps = false
            setTextColor(Color.WHITE)
            minHeight = (56 * resources.displayMetrics.density).toInt()
            setPadding(20, 8, 20, 8)
            background = GradientDrawable().apply {
                setColor(Color.rgb(21, 101, 192))
                cornerRadius = 12f * resources.displayMetrics.density
            }
            stateListAnimator = null
            setOnClickListener {
                if (receiver == null) connect() else disconnect()
            }
        }
        root.addView(connectButton, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            (56 * resources.displayMetrics.density).toInt()
        ).apply {
            setMargins(18, 8, 18, 8)
        })

        setContentView(root)
    }

    private fun connect() {
        val surface = surfaceView.holder.surface
        if (!surface.isValid) {
            status.text = "กำลังเตรียมหน้าจอ..."
            return
        }
        connectButton.isEnabled = false
        connectButton.text = "กำลังเชื่อมต่อ..."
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
        if (::connectButton.isInitialized) {
            connectButton.isEnabled = true
            connectButton.text = "เชื่อมต่อ USB"
        }
        if (::status.isInitialized) status.text = "ตัดการเชื่อมต่อแล้ว"
    }

    override fun surfaceCreated(holder: SurfaceHolder) {}
    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {}
    override fun surfaceDestroyed(holder: SurfaceHolder) { disconnect() }

    override fun onDestroy() {
        disconnect()
        super.onDestroy()
    }
}

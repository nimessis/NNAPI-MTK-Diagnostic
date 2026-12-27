package com.wolf.nnapi
import android.app.Activity
import android.os.Bundle
import android.view.Gravity
import android.widget.*
class MainActivity : Activity() {
    private lateinit var output: TextView
    private external fun queryNnapi(): String
    companion object { init { System.loadLibrary("nnapi_probe") } }
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val title = TextView(this).apply { text = "NNAPI / MediaTek diagnostic"; textSize = 22f; gravity = Gravity.CENTER; setPadding(16,24,16,16) }
        output = TextView(this).apply { textSize = 15f; setPadding(16,16,16,16); text = "Нажми «Проверить NNAPI»." }
        val button = Button(this).apply { text = "Проверить NNAPI"; setOnClickListener {
            output.text = try { queryNnapi() } catch (t: Throwable) { "Ошибка: ${t.javaClass.simpleName}: ${t.message}" }
        } }
        val col = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; addView(title); addView(button); addView(output) }
        setContentView(ScrollView(this).apply { addView(col) })
    }
}

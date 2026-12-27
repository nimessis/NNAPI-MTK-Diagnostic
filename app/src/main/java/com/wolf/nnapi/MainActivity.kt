package com.wolf.nnapi

import android.app.Activity
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.os.Bundle
import android.view.Gravity
import android.widget.*
import java.io.File

class MainActivity : Activity() {
    private lateinit var output: TextView
    private external fun queryNnapi(): String
    private external fun runNnapiBenchmark(): String

    companion object {
        init { System.loadLibrary("nnapi_probe") }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val title = TextView(this).apply {
            text = "NNAPI / MediaTek diagnostic"
            textSize = 22f
            gravity = Gravity.CENTER
            setPadding(16, 24, 16, 16)
        }

        output = TextView(this).apply {
            textSize = 14f
            setPadding(16, 16, 16, 16)
            text = "Выбери проверку."
        }

        val nnapiButton = Button(this).apply {
            text = "Проверить NNAPI"
            setOnClickListener {
                output.text = try {
                    queryNnapi()
                } catch (t: Throwable) {
                    "Ошибка NNAPI: ${t.javaClass.simpleName}: ${t.message}"
                }
            }
        }

        val halButton = Button(this).apply {
            text = "Проверить HAL и NeuroPilot"
            setOnClickListener {
                output.text = inspectVendorNeuralStack()
            }
        }

        val benchmarkButton = Button(this).apply {
            text = "Запустить тест реального инференса"
            setOnClickListener {
                isEnabled = false
                text = "Выполняется тест…"
                output.text = "Запуск NNAPI SOFTMAX FP32 [1,256].\nНе закрывай приложение до завершения."
                Thread {
                    val result = try {
                        runNnapiBenchmark()
                    } catch (t: Throwable) {
                        "Ошибка теста инференса: ${t.javaClass.simpleName}: ${t.message}"
                    }
                    runOnUiThread {
                        output.text = result
                        isEnabled = true
                        text = "Запустить тест реального инференса"
                    }
                }.start()
            }
        }

        val copyButton = Button(this).apply {
            text = "Скопировать весь результат"
            setOnClickListener {
                val clipboard = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                clipboard.setPrimaryClip(ClipData.newPlainText("NNAPI diagnostic", output.text.toString()))
                Toast.makeText(this@MainActivity, "Весь текст скопирован", Toast.LENGTH_SHORT).show()
            }
        }

        val col = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            addView(title)
            addView(nnapiButton)
            addView(halButton)
            addView(benchmarkButton)
            addView(copyButton)
            addView(output)
        }
        setContentView(ScrollView(this).apply { addView(col) })
    }

    private fun inspectVendorNeuralStack(): String {
        val out = StringBuilder()
        out.append("MediaTek HAL / NeuroPilot diagnostic\n\n")

        out.append("[Relevant system properties]\n")
        try {
            val process = ProcessBuilder("/system/bin/getprop").redirectErrorStream(true).start()
            val lines = process.inputStream.bufferedReader().use { it.readLines() }
            process.waitFor()
            val relevant = lines.filter {
                val s = it.lowercase()
                s.contains("nnapi") || s.contains("neural") ||
                    s.contains("neuron") || s.contains("apusys") ||
                    s.contains("mediatek") && (s.contains("apu") || s.contains("ai"))
            }
            if (relevant.isEmpty()) out.append("No matching properties visible to this app.\n")
            else relevant.forEach { out.append(it).append('\n') }
        } catch (t: Throwable) {
            out.append("getprop unavailable: ${t.javaClass.simpleName}: ${t.message}\n")
        }

        out.append("\n[VINTF manifest files]\n")
        val roots = listOf(
            File("/vendor/etc/vintf"),
            File("/odm/etc/vintf"),
            File("/system/etc/vintf")
        )
        var matched = 0
        for (root in roots) {
            if (!root.exists()) {
                out.append(root.path).append(": absent or not visible\n")
                continue
            }
            val candidates = mutableListOf<File>()
            if (root.isFile) candidates.add(root)
            else root.walkTopDown().maxDepth(3).filter {
                it.isFile && (it.name.endsWith(".xml") || it.name.contains("manifest"))
            }.forEach { candidates.add(it) }

            for (file in candidates) {
                try {
                    file.useLines { seq ->
                        seq.forEachIndexed { index, line ->
                            val s = line.lowercase()
                            if (s.contains("neuralnetworks") || s.contains("apuware") ||
                                s.contains("neuropilot") || s.contains("neuronservice")) {
                                out.append(file.path).append(":").append(index + 1)
                                    .append(": ").append(line.trim()).append('\n')
                                matched++
                            }
                        }
                    }
                } catch (_: Throwable) {
                    // Ignore unreadable vendor files; report directory visibility below.
                }
            }
        }
        if (matched == 0) out.append("No matching HAL declarations readable by this app.\n")

        out.append("\n[Vendor VINTF directory access]\n")
        for (path in listOf(
            "/vendor/etc/vintf/manifest.xml",
            "/vendor/etc/vintf/manifest",
            "/odm/etc/vintf/manifest.xml",
            "/vendor/etc/vintf/manifest"
        )) {
            val file = File(path)
            out.append(path).append(" exists=").append(file.exists())
                .append(" readable=").append(file.canRead())
                .append(" directory=").append(file.isDirectory).append('\n')
            if (file.isDirectory && file.canRead()) {
                try {
                    file.listFiles()?.take(40)?.forEach { child ->
                        out.append("  ").append(child.name)
                            .append(" readable=").append(child.canRead()).append('\n')
                    }
                } catch (_: Throwable) {}
            }
        }

        out.append("\n[Android service registry visibility]\n")
        for (command in listOf(
            listOf("/system/bin/service", "list"),
            listOf("/system/bin/dumpsys", "-l")
        )) {
            out.append("$ ").append(command.joinToString(" ")).append('\n')
            try {
                val process = ProcessBuilder(command).redirectErrorStream(true).start()
                val lines = process.inputStream.bufferedReader().use { it.readLines() }
                val exitCode = process.waitFor()
                val relevant = lines.filter {
                    val s = it.lowercase()
                    s.contains("neuron") || s.contains("apu") ||
                        s.contains("neural") || s.contains("mediatek")
                }
                out.append("exit=").append(exitCode).append('\n')
                if (relevant.isEmpty()) out.append("No matching service names visible (or command output restricted).\n")
                else relevant.take(80).forEach { out.append(it).append('\n') }
            } catch (t: Throwable) {
                out.append("Command unavailable: ").append(t.javaClass.simpleName)
                    .append(": ").append(t.message).append('\n')
            }
        }

        out.append("\n[Vendor library visibility]\n")
        val libs = listOf(
            "/vendor/lib64/libneuralnetworks_sl_driver_mtk_prebuilt.so",
            "/vendor/lib64/libapusys.so",
            "/vendor/lib64/libneuron_graph_delegate.mtk.so",
            "/vendor/lib64/mt6789/libneuron_runtime.so",
            "/vendor/lib64/vendor.mediatek.hardware.neuropilot.neuronservice-V1-ndk.so"
        )
        for (path in libs) {
            val file = File(path)
            out.append(path).append(" exists=").append(file.exists())
                .append(" readable=").append(file.canRead()).append('\n')
        }

        out.append("\nImportant: file presence does not mean the HAL is registered or usable by apps.")
        return out.toString()
    }
}

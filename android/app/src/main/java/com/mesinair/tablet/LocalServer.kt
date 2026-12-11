package com.mesinair.tablet

import android.util.Log
import fi.iki.elonen.NanoHTTPD
import org.json.JSONObject
import java.io.File
import java.io.FileInputStream

class LocalServer(private val machine: Machine, port: Int) : NanoHTTPD("127.0.0.1", port) {
    override fun serve(session: IHTTPSession): Response {
        return try {
            route(session)
        } catch (e: ApiException) {
            json(statusOf(e.status), JSONObject().put("error", e.message ?: "Gagal"))
        } catch (e: Exception) {
            Log.e(TAG, "api", e)
            json(Response.Status.INTERNAL_ERROR, JSONObject().put("error", "Gangguan aplikasi"))
        }
    }

    private fun route(session: IHTTPSession): Response {
        val path = session.uri.substringBefore("?").trimEnd('/').ifEmpty { "/" }
        val body = if (session.method == Method.POST) readBody(session) else JSONObject()
        if (!path.startsWith("/api/")) {
            if (session.method != Method.GET && session.method != Method.HEAD) {
                return json(Response.Status.BAD_REQUEST, JSONObject().put("error", "Metode tidak didukung"))
            }
            return file(if (path == "/") "/index.html" else path)
        }
        val parts = path.trim('/').split('/')
        val pin = body.optString("pin").ifBlank { session.headers["x-pin"] ?: "" }
        if (parts.size == 2 && parts[1] == "state" && session.method == Method.GET) {
            return json(Response.Status.OK, machine.state())
        }
        if (parts.size == 2 && parts[1] == "orders" && session.method == Method.POST) {
            return json(
                Response.Status.OK,
                machine.createOrder(body.optString("sku"), body.optInt("ml"), body.optString("pay", "qris")),
            )
        }
        if (parts.size == 2 && parts[1] == "login" && session.method == Method.POST) {
            return json(Response.Status.OK, machine.login(body.optString("email"), body.optString("password")))
        }
        if (parts.size == 2 && parts[1] == "logout" && session.method == Method.POST) {
            return json(Response.Status.OK, machine.logout())
        }
        if (parts.size == 2 && parts[1] == "config" && session.method == Method.POST) {
            return json(Response.Status.OK, machine.refreshConfig())
        }
        if (parts.size == 2 && parts[1] == "pin" && session.method == Method.POST) {
            machine.checkPin(pin)
            return json(Response.Status.OK, JSONObject().put("ok", true))
        }
        if (parts.size == 2 && parts[1] == "settings" && session.method == Method.GET) {
            machine.checkPin(session.headers["x-pin"] ?: "")
            return json(Response.Status.OK, machine.settings())
        }
        if (parts.size == 2 && parts[1] == "settings" && session.method == Method.POST) {
            return json(Response.Status.OK, machine.saveSettings(body))
        }
        if (parts.size == 2 && parts[1] == "refill" && session.method == Method.POST) {
            return json(Response.Status.OK, machine.refill(body.optInt("ml", -1), pin))
        }
        if (parts.size == 2 && parts[1] == "session" && session.method == Method.POST) {
            return json(Response.Status.OK, machine.ack())
        }
        if (parts.size == 3 && parts[1] == "session" && parts[2] == "ack" && session.method == Method.POST) {
            return json(Response.Status.OK, machine.ack())
        }
        if (parts.size == 3 && parts[1] == "wifi" && parts[2] == "connect" && session.method == Method.POST) {
            return json(Response.Status.OK, machine.connectWifi(pin))
        }
        if (parts.size == 3 && parts[1] == "ui" && parts[2] == "check" && session.method == Method.POST) {
            return json(Response.Status.OK, machine.checkUi(pin))
        }
        if (parts.size == 3 && parts[1] == "ui" && parts[2] == "install" && session.method == Method.POST) {
            return json(Response.Status.OK, machine.installUi(pin))
        }
        if (parts.size == 3 && parts[1] == "orders" && session.method == Method.GET) {
            return json(Response.Status.OK, machine.order(parts[2]))
        }
        if (parts.size == 4 && parts[1] == "orders" && session.method == Method.POST) {
            val id = parts[2]
            val result = when (parts[3]) {
                "simulate-pay" -> machine.simulatePay(id)
                "cash" -> machine.confirmCash(id, body.optBoolean("accepted", true))
                "cancel" -> machine.cancel(id)
                "dispense" -> machine.dispense(id)
                else -> null
            }
            if (result != null) return json(Response.Status.OK, result)
        }
        return json(Response.Status.NOT_FOUND, JSONObject().put("error", "Tidak ditemukan"))
    }

    private fun readBody(session: IHTTPSession): JSONObject {
        val map = HashMap<String, String>()
        return try {
            session.parseBody(map)
            val raw = map["postData"].orEmpty()
            if (raw.isBlank()) JSONObject() else JSONObject(raw)
        } catch (_: Exception) {
            JSONObject()
        }
    }

    private fun file(uri: String): Response {
        val rel = uri.substringBefore("?").trimStart('/').ifEmpty { "index.html" }
        val root = machine.wwwDir.canonicalFile
        val target = File(root, rel).canonicalFile
        val rootPath = root.path.trimEnd(File.separatorChar) + File.separator
        if (!target.path.startsWith(rootPath) && target != root) {
            return json(Response.Status.FORBIDDEN, JSONObject().put("error", "Dilarang"))
        }
        if (!target.isFile) {
            return json(Response.Status.NOT_FOUND, JSONObject().put("error", "Tidak ditemukan"))
        }
        val response = newFixedLengthResponse(Response.Status.OK, mimeOf(target.name), FileInputStream(target), target.length())
        response.addHeader("Cache-Control", "no-store")
        return response
    }

    private fun json(status: Response.Status, obj: JSONObject): Response {
        val response = newFixedLengthResponse(status, "application/json; charset=utf-8", obj.toString())
        response.addHeader("Cache-Control", "no-store")
        return response
    }

    private fun statusOf(code: Int): Response.Status = when (code) {
        400 -> Response.Status.BAD_REQUEST
        401 -> Response.Status.UNAUTHORIZED
        403 -> Response.Status.FORBIDDEN
        404 -> Response.Status.NOT_FOUND
        409 -> Response.Status.CONFLICT
        else -> Response.Status.INTERNAL_ERROR
    }

    private fun mimeOf(name: String): String = when (name.substringAfterLast('.').lowercase()) {
        "html" -> "text/html; charset=utf-8"
        "css" -> "text/css; charset=utf-8"
        "js" -> "text/javascript; charset=utf-8"
        "json" -> "application/json; charset=utf-8"
        "svg" -> "image/svg+xml"
        "png" -> "image/png"
        "txt" -> "text/plain; charset=utf-8"
        else -> "application/octet-stream"
    }

    companion object {
        private const val TAG = "MesinAir"
    }
}

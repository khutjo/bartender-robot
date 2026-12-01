package com.kristel.bartender

import android.Manifest
import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.content.SharedPreferences
import android.content.pm.PackageManager
import android.location.LocationManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.UUID

/**
 * BLE link to the robot's ESP32-C3 (BLE only, no Classic Bluetooth).
 * Uses the Nordic UART Service: the app writes text lines to RX and gets
 * replies as notifications on TX. Each command is sent as one line ending in "\n",
 * which the C3 forwards to the Mega's serial port.
 *
 * One shared instance for the whole app, so the main screen can send drinks later.
 */
@SuppressLint("MissingPermission") // permissions are checked in hasPermissions() before every call
object RobotBle {
    val SERVICE_UUID: UUID = UUID.fromString("6E400001-B5A3-F393-E0A9-E50E24DCCA9E")
    val RX_UUID: UUID = UUID.fromString("6E400002-B5A3-F393-E0A9-E50E24DCCA9E") // app -> robot
    val TX_UUID: UUID = UUID.fromString("6E400003-B5A3-F393-E0A9-E50E24DCCA9E") // robot -> app
    private val CCCD_UUID: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

    /** Devices whose name starts with this are listed first in the scan. */
    const val ROBOT_NAME_PREFIX = "Bartender"

    enum class State { Disconnected, Scanning, Connecting, Connected }

    data class FoundDevice(val name: String, val address: String, val rssi: Int, val device: BluetoothDevice)
    data class LogLine(val time: String, val dir: Char, val text: String) // dir: '>' sent, '<' received, '•' info

    private val _state = MutableStateFlow(State.Disconnected)
    val state: StateFlow<State> = _state.asStateFlow()
    private val _devices = MutableStateFlow<List<FoundDevice>>(emptyList())
    val devices: StateFlow<List<FoundDevice>> = _devices.asStateFlow()
    private val _log = MutableStateFlow<List<LogLine>>(emptyList())
    val log: StateFlow<List<LogLine>> = _log.asStateFlow()
    private val _connectedName = MutableStateFlow<String?>(null)
    val connectedName: StateFlow<String?> = _connectedName.asStateFlow()

    private lateinit var appContext: Context
    private val main = Handler(Looper.getMainLooper())
    private var gatt: BluetoothGatt? = null
    private var rx: BluetoothGattCharacteristic? = null
    private var mtuPayload = 20
    private val writeQueue = ArrayDeque<ByteArray>()
    private var writing = false
    private val rxBuffer = StringBuilder()
    private val timeFmt = SimpleDateFormat("HH:mm:ss", Locale.US)
    private lateinit var prefs: SharedPreferences

    /** True after the user pressed Disconnect: don't reconnect by ourselves until they connect again. */
    private var userDisconnected = false

    fun init(context: Context) {
        if (!::appContext.isInitialized) {
            appContext = context.applicationContext
            prefs = appContext.getSharedPreferences("ble", Context.MODE_PRIVATE)
        }
        StationConfig.init(appContext)
        PourConfig.init(appContext)
        CustomDrink.init(appContext)
    }

    // ---------- Auto-reconnect ----------
    // Kiosk use: the app reconnects to the last robot by itself, on launch and whenever the
    // link drops. autoConnect = true makes Android wait until the robot is in range.

    /** Connect to the robot used last time, if there is one and we aren't connected. */
    fun autoConnect() {
        if (!::appContext.isInitialized || userDisconnected) return
        if (!hasPermissions() || !isBluetoothOn()) return
        if (_state.value != State.Disconnected) return
        val address = prefs.getString("lastAddress", null) ?: return
        val device = (try { adapter?.getRemoteDevice(address) } catch (e: IllegalArgumentException) { null }) ?: return
        _state.value = State.Connecting
        _connectedName.value = prefs.getString("lastName", null) ?: "robot"
        info("Reconnecting to ${_connectedName.value}…")
        gatt = device.connectGatt(appContext, true, gattCallback, BluetoothDevice.TRANSPORT_LE)
    }

    private fun scheduleReconnect() {
        if (userDisconnected) return
        main.postDelayed({ autoConnect() }, 2_000)
    }

    val requiredPermissions = arrayOf(
        Manifest.permission.BLUETOOTH_SCAN,
        Manifest.permission.BLUETOOTH_CONNECT,
        Manifest.permission.ACCESS_FINE_LOCATION,
        Manifest.permission.ACCESS_COARSE_LOCATION,
    )

    fun hasPermissions(): Boolean = requiredPermissions.all {
        appContext.checkSelfPermission(it) == PackageManager.PERMISSION_GRANTED
    }

    private val adapter get() = appContext.getSystemService(BluetoothManager::class.java)?.adapter

    fun isBluetoothOn(): Boolean = adapter?.isEnabled == true

    // ---------- Scan ----------

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            val name = result.scanRecord?.deviceName ?: result.device.name ?: return // skip nameless devices
            val found = FoundDevice(name, result.device.address, result.rssi, result.device)
            _devices.update { list ->
                (list.filterNot { it.address == found.address } + found)
                    .sortedWith(compareByDescending<FoundDevice> { it.name.startsWith(ROBOT_NAME_PREFIX, true) }
                        .thenByDescending { it.rssi })
            }
        }

        override fun onScanFailed(errorCode: Int) {
            info("Scan failed (error $errorCode)")
            _state.value = State.Disconnected
        }
    }

    fun startScan() {
        if (!hasPermissions()) { info("Bluetooth permission not granted"); return }
        if (!isBluetoothOn()) { info("Bluetooth is off. Turn it on and try again."); return }
        if (appContext.getSystemService(LocationManager::class.java)?.isLocationEnabled == false) {
            info("Location is switched off. Some phones find no devices until it's on.")
        }
        if (_state.value == State.Connected || _state.value == State.Connecting) return
        _devices.value = emptyList()
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        adapter?.bluetoothLeScanner?.startScan(null, settings, scanCallback)
        _state.value = State.Scanning
        info("Scanning…")
        main.postDelayed({ if (_state.value == State.Scanning) stopScan() }, 10_000)
    }

    fun stopScan() {
        if (hasPermissions()) adapter?.bluetoothLeScanner?.stopScan(scanCallback)
        if (_state.value == State.Scanning) {
            _state.value = State.Disconnected
            info("Scan stopped, ${_devices.value.size} device(s) found")
        }
    }

    // ---------- Connect ----------

    fun connect(found: FoundDevice) {
        if (!hasPermissions()) return
        userDisconnected = false
        stopScan()
        disconnect(quiet = true)
        _state.value = State.Connecting
        info("Connecting to ${found.name}…")
        _connectedName.value = found.name
        gatt = found.device.connectGatt(appContext, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
    }

    fun disconnect(quiet: Boolean = false) {
        if (!quiet) userDisconnected = true
        gatt?.let {
            if (hasPermissions()) { it.disconnect(); it.close() }
            if (!quiet) info("Disconnected")
        }
        gatt = null
        rx = null
        writeQueue.clear()
        writing = false
        if (_state.value != State.Scanning) _state.value = State.Disconnected
        if (!quiet) _connectedName.value = null
        if (!quiet) RobotSession.onDisconnected()
    }

    private val gattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            main.post {
                if (newState == BluetoothProfile.STATE_CONNECTED) {
                    info("Linked, reading services…")
                    g.requestMtu(247) // bigger packets; services are discovered after the MTU reply
                } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                    if (gatt == g) {
                        info(if (status == BluetoothGatt.GATT_SUCCESS) "Robot disconnected" else "Connection lost (status $status)")
                        g.close(); gatt = null; rx = null
                        writeQueue.clear(); writing = false
                        _state.value = State.Disconnected
                        _connectedName.value = null
                        RobotSession.onDisconnected()
                        scheduleReconnect()
                    }
                }
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            main.post {
                if (status == BluetoothGatt.GATT_SUCCESS) mtuPayload = mtu - 3
                g.discoverServices()
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            main.post {
                val service = g.getService(SERVICE_UUID)
                val tx = service?.getCharacteristic(TX_UUID)
                rx = service?.getCharacteristic(RX_UUID)
                if (service == null || tx == null || rx == null) {
                    info("This device has no Bartender UART service")
                    disconnect()
                    return@post
                }
                g.setCharacteristicNotification(tx, true)
                val cccd = tx.getDescriptor(CCCD_UUID)
                if (cccd != null) {
                    val enable = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
                    if (Build.VERSION.SDK_INT >= 33) {
                        g.writeDescriptor(cccd, enable)
                    } else {
                        @Suppress("DEPRECATION")
                        cccd.value = enable
                        @Suppress("DEPRECATION")
                        g.writeDescriptor(cccd)
                    }
                } else {
                    onReady()
                }
            }
        }

        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) {
            main.post { onReady() }
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            main.post {
                writing = false
                if (status != BluetoothGatt.GATT_SUCCESS) info("Send failed (status $status)")
                pump()
            }
        }

        // Android 13+
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            if (c.uuid == TX_UUID) main.post { onBytes(value) }
        }

        // Android 12
        @Deprecated("Deprecated in Java")
        @Suppress("DEPRECATION")
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            if (Build.VERSION.SDK_INT < 33 && c.uuid == TX_UUID) {
                val v = c.value ?: return
                main.post { onBytes(v) }
            }
        }
    }

    private fun onReady() {
        if (_state.value == State.Connected) return
        _state.value = State.Connected
        info("Connected to ${_connectedName.value ?: "robot"}")
        // Remember it, so the app reconnects by itself next time
        gatt?.device?.let { d ->
            prefs.edit().putString("lastAddress", d.address).putString("lastName", _connectedName.value).apply()
        }
    }

    private fun onBytes(bytes: ByteArray) {
        rxBuffer.append(String(bytes, Charsets.UTF_8))
        while (true) {
            val i = rxBuffer.indexOf("\n")
            if (i < 0) break
            val line = rxBuffer.substring(0, i).trimEnd('\r')
            rxBuffer.delete(0, i + 1)
            if (line.isNotEmpty()) {
                add('<', line)
                RobotSession.onLine(line)
            }
        }
    }

    // ---------- Send ----------

    /** Send one command line, e.g. "ST" or "MK S1 T2". Returns false if not connected. */
    fun send(command: String): Boolean {
        val cmd = command.trim()
        if (cmd.isEmpty()) return false
        if (_state.value != State.Connected || rx == null) {
            info("Not connected. \"$cmd\" was not sent.")
            return false
        }
        add('>', cmd)
        val bytes = (cmd + "\n").toByteArray(Charsets.UTF_8)
        var i = 0
        while (i < bytes.size) {
            val end = minOf(i + mtuPayload, bytes.size)
            writeQueue.addLast(bytes.copyOfRange(i, end))
            i = end
        }
        pump()
        return true
    }

    private var writeRetries = 0

    private fun pump() {
        if (writing) return
        val g = gatt ?: return
        val c = rx ?: return
        val chunk = writeQueue.removeFirstOrNull() ?: return
        writing = true
        val type = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
        val started = if (Build.VERSION.SDK_INT >= 33) {
            g.writeCharacteristic(c, chunk, type) == BluetoothStatusCodes.SUCCESS
        } else {
            @Suppress("DEPRECATION")
            c.value = chunk
            c.writeType = type
            @Suppress("DEPRECATION")
            g.writeCharacteristic(c)
        }
        if (started) {
            writeRetries = 0
            return
        }
        // The phone's Bluetooth stack was busy. Without this the queue would stay stuck
        // and nothing else would ever be sent, so try again shortly, then give up.
        writing = false
        writeQueue.addFirst(chunk)
        if (++writeRetries > 20) {
            writeRetries = 0
            writeQueue.clear()
            info("Send failed: Bluetooth busy. Try again.")
            return
        }
        main.postDelayed({ pump() }, 50)
    }

    // ---------- Log ----------

    fun clearLog() { _log.value = emptyList() }

    private fun info(text: String) = add('•', text)

    private fun add(dir: Char, text: String) {
        val line = LogLine(timeFmt.format(Date()), dir, text)
        _log.update { (it + line).takeLast(300) }
    }
}

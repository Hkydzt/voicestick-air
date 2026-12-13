package com.voicestick.ota;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.Random;
import java.util.UUID;

public class MainActivity extends Activity {
    private static final UUID SERVICE = UUID.fromString("8f2f0b84-6e6f-4b23-88f7-3a3ceafc5100");
    private static final UUID OTA_RX = UUID.fromString("8f2f0b84-6e6f-4b23-88f7-3a3ceafc5104");
    private static final UUID OTA_TX = UUID.fromString("8f2f0b84-6e6f-4b23-88f7-3a3ceafc5105");
    private static final UUID AUTH = UUID.fromString("8f2f0b84-6e6f-4b23-88f7-3a3ceafc5108");
    private static final UUID CCCD = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    private static final int REQ_PERM = 100;
    private static final int REQ_FILE = 101;

    private final Handler main = new Handler(Looper.getMainLooper());
    private final Map<String, BluetoothDevice> found = new LinkedHashMap<>();
    private BluetoothAdapter adapter;
    private BluetoothLeScanner scanner;
    private BluetoothGatt gatt;
    private BluetoothDevice currentDevice;
    private BluetoothGattCharacteristic otaRx;
    private BluetoothGattCharacteristic otaTx;
    private BluetoothGattCharacteristic auth;
    private int mtu = 23;
    private boolean scanning;
    private boolean ready;
    private boolean sending;
    private boolean otaActive;
    private boolean writeBusy;
    private boolean fileSelected;
    private byte[] firmware;
    private int offset;
    private int transferId;
    private String fileSummary = "未选择固件";

    private TextView statusView;
    private TextView deviceView;
    private TextView fileView;
    private TextView progressView;
    private ProgressBar progressBar;
    private Button scanButton;
    private Button fileButton;
    private Button startButton;
    private Button cancelButton;

    private final Runnable scanTimeout = () -> {
        stopScan();
        if (found.isEmpty()) {
            setStatus("未发现设备。请按住副键 3 秒进入配对窗口后重试。");
        } else {
            showDeviceChooser();
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(buildUi());
        BluetoothManager bm = (BluetoothManager) getSystemService(BLUETOOTH_SERVICE);
        adapter = bm != null ? bm.getAdapter() : null;
        if (adapter == null || !adapter.isEnabled()) {
            setStatus("蓝牙不可用，请打开手机蓝牙。");
        }
        IntentFilter bondFilter = new IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED);
        if (Build.VERSION.SDK_INT >= 33) {
            registerReceiver(bondReceiver, bondFilter, Context.RECEIVER_NOT_EXPORTED);
        } else {
            registerReceiver(bondReceiver, bondFilter);
        }
        ensurePermissions();
    }

    private View buildUi() {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(20), dp(24), dp(20), dp(24));
        root.setBackgroundColor(Color.rgb(5, 7, 6));

        TextView title = new TextView(this);
        title.setText("VoiceStick OTA");
        title.setTextColor(Color.rgb(211, 255, 112));
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 28);
        title.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        root.addView(title);

        TextView sub = new TextView(this);
        sub.setText("Android BLE firmware updater · Protocol v1");
        sub.setTextColor(Color.rgb(127, 138, 117));
        sub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        sub.setPadding(0, dp(2), 0, dp(20));
        root.addView(sub);

        statusView = new TextView(this);
        statusView.setText("准备就绪");
        statusView.setTextColor(Color.rgb(239, 245, 230));
        statusView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        statusView.setPadding(0, 0, 0, dp(14));
        root.addView(statusView);

        deviceView = new TextView(this);
        deviceView.setText("设备：未连接");
        deviceView.setTextColor(Color.rgb(168, 180, 157));
        deviceView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        root.addView(deviceView);

        fileView = new TextView(this);
        fileView.setText("固件：未选择");
        fileView.setTextColor(Color.rgb(168, 180, 157));
        fileView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        fileView.setPadding(0, dp(6), 0, dp(16));
        root.addView(fileView);

        progressBar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progressBar.setMax(100);
        progressBar.setProgress(0);
        progressBar.setProgressTintMode(android.graphics.PorterDuff.Mode.SRC_IN);
        progressBar.setProgressTintList(android.content.res.ColorStateList.valueOf(Color.rgb(211, 255, 112)));
        root.addView(progressBar, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(8)));

        progressView = new TextView(this);
        progressView.setText("0%");
        progressView.setTextColor(Color.rgb(127, 138, 117));
        progressView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        progressView.setPadding(0, dp(4), 0, dp(16));
        root.addView(progressView);

        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER);
        row.setPadding(0, dp(4), 0, dp(8));

        scanButton = makeButton("扫描设备");
        fileButton = makeButton("选择固件");
        scanButton.setOnClickListener(v -> startScan());
        fileButton.setOnClickListener(v -> pickFile());
        row.addView(scanButton, buttonParams());
        row.addView(fileButton, buttonParams());
        root.addView(row);

        startButton = makeButton("开始 OTA");
        startButton.setEnabled(false);
        startButton.setOnClickListener(v -> startOta());
        root.addView(startButton, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(52)));

        cancelButton = makeButton("取消并发送 abort");
        cancelButton.setEnabled(false);
        cancelButton.setOnClickListener(v -> abortOta());
        LinearLayout.LayoutParams cp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(44));
        cp.topMargin = dp(8);
        root.addView(cancelButton, cp);

        TextView hint = new TextView(this);
        hint.setText("首次连接：按住设备副键 3 秒进入配对窗口。\n选择 app-slot 的 voice_stick.bin（不是 merged 整包）。");
        hint.setTextColor(Color.rgb(94, 107, 84));
        hint.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        hint.setPadding(0, dp(18), 0, 0);
        root.addView(hint);

        scroll.addView(root);
        return scroll;
    }

    private Button makeButton(String label) {
        Button b = new Button(this);
        b.setText(label);
        b.setTextColor(Color.rgb(211, 255, 112));
        b.setBackgroundColor(Color.rgb(16, 21, 16));
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        return b;
    }

    private LinearLayout.LayoutParams buttonParams() {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, dp(46), 1f);
        p.setMargins(dp(4), 0, dp(4), 0);
        return p;
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }

    private void setStatus(String s) {
        runOnUiThread(() -> statusView.setText(s));
    }

    private void setOtaProgress(int p) {
        runOnUiThread(() -> {
            progressBar.setProgress(p);
            progressView.setText(p + "%");
        });
    }

    private boolean hasBtPermissions() {
        if (Build.VERSION.SDK_INT >= 31) {
            return checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) == PackageManager.PERMISSION_GRANTED
                    && checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED;
        }
        return checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED;
    }

    private void ensurePermissions() {
        if (Build.VERSION.SDK_INT < 23) return;
        String[] perms;
        if (Build.VERSION.SDK_INT >= 31) {
            perms = new String[]{Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT};
        } else {
            perms = new String[]{Manifest.permission.ACCESS_FINE_LOCATION};
        }
        if (!hasBtPermissions()) requestPermissions(perms, REQ_PERM);
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(requestCode, permissions, results);
        if (requestCode == REQ_PERM && !hasBtPermissions()) {
            setStatus("缺少蓝牙权限，无法扫描/OTA。");
        }
    }

    private void startScan() {
        if (!hasBtPermissions()) {
            ensurePermissions();
            return;
        }
        if (adapter == null || !adapter.isEnabled()) {
            setStatus("蓝牙未打开。");
            return;
        }
        found.clear();
        stopScan();
        scanner = adapter.getBluetoothLeScanner();
        if (scanner == null) {
            setStatus("扫描器不可用。");
            return;
        }
        ScanSettings settings = new ScanSettings.Builder()
                .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build();
        try {
            scanner.startScan(null, settings, scanCallback);
            scanning = true;
            setStatus("扫描中… 请按住副键 3 秒进入配对窗口");
            main.postDelayed(scanTimeout, 6000);
        } catch (SecurityException e) {
            setStatus("扫描权限被拒绝。");
        }
    }

    private void stopScan() {
        main.removeCallbacks(scanTimeout);
        if (scanner != null && scanning) {
            try { scanner.stopScan(scanCallback); } catch (SecurityException ignored) {}
        }
        scanning = false;
    }

    private final ScanCallback scanCallback = new ScanCallback() {
        @Override public void onScanResult(int callbackType, ScanResult result) {
            if (result == null || result.getDevice() == null) return;
            String name;
            try { name = result.getDevice().getName(); } catch (SecurityException e) { return; }
            if (name == null || !name.startsWith("VS-")) return;
            String addr;
            try { addr = result.getDevice().getAddress(); } catch (SecurityException e) { return; }
            if (!found.containsKey(addr)) {
                found.put(addr, result.getDevice());
                setStatus("发现 " + name);
            }
            if (found.size() == 1) {
                main.postDelayed(() -> { stopScan(); showDeviceChooser(); }, 700);
            }
        }
        @Override public void onScanFailed(int errorCode) {
            scanning = false;
            setStatus("扫描失败，错误码 " + errorCode);
        }
    };

    private void showDeviceChooser() {
        if (found.isEmpty()) return;
        String[] names = new String[found.size()];
        int i = 0;
        for (BluetoothDevice d : found.values()) {
            String n;
            try { n = d.getName(); } catch (SecurityException e) { n = "VS-?"; }
            names[i++] = n + "\n" + d.getAddress();
        }
        new AlertDialog.Builder(this)
                .setTitle("选择 VoiceStick")
                .setItems(names, (dialog, which) -> {
                    BluetoothDevice d = found.values().toArray(new BluetoothDevice[0])[which];
                    connect(d);
                })
                .setNegativeButton("取消", null)
                .show();
    }

    private void connect(BluetoothDevice device) {
        try {
            if (gatt != null) gatt.close();
            currentDevice = device;
            gatt = device.connectGatt(this, false, gattCallback, BluetoothDevice.TRANSPORT_LE);
            setStatus("连接中…");
            deviceView.setText("设备：" + device.getName() + " / " + device.getAddress());
        } catch (SecurityException e) {
            setStatus("没有连接权限。");
        }
    }

    private void requestBondIfNeeded(BluetoothGatt g) {
        if (currentDevice == null) return;
        try {
            if (currentDevice.getBondState() == BluetoothDevice.BOND_BONDED) {
                if (auth != null && g != null) {
                    try { g.readCharacteristic(auth); } catch (SecurityException ignored) {}
                } else {
                    setReady();
                }
                return;
            }
            if (currentDevice.getBondState() != BluetoothDevice.BOND_BONDING) {
                setStatus("设备在配对模式：请在系统弹窗点“配对”，完成后会自动继续。");
                if (!currentDevice.createBond()) {
                    setStatus("无法发起系统配对：请按住副键 3 秒，重新扫描连接。");
                }
            }
        } catch (SecurityException e) {
            setStatus("没有系统配对权限。");
        }
    }

    private final BroadcastReceiver bondReceiver = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            if (!BluetoothDevice.ACTION_BOND_STATE_CHANGED.equals(intent.getAction())) return;
            BluetoothDevice d = intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE);
            if (d == null || currentDevice == null || !d.getAddress().equals(currentDevice.getAddress())) return;
            int state = intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.BOND_NONE);
            if (state == BluetoothDevice.BOND_BONDED) {
                setStatus("系统配对成功，正在验证授权…");
                if (gatt != null) {
                    main.postDelayed(() -> {
                        try {
                            if (auth != null) gatt.readCharacteristic(auth);
                            else setReady();
                        } catch (SecurityException e) { setStatus("读取授权失败。"); }
                    }, 350);
                }
            } else if (state == BluetoothDevice.BOND_NONE) {
                ready = false;
                setStatus("系统配对已取消；请按住副键 3 秒后重新连接。");
                updateButtons();
            }
        }
    };

    private final BluetoothGattCallback gattCallback = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(BluetoothGatt g, int status, int newState) {
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                setStatus("已连接，发现 GATT 服务…");
                try {
                    // Android caches GATT tables per device. Ask the stack to refresh
                    // before discovery; if the hidden API is unavailable this is a no-op.
                    try {
                        java.lang.reflect.Method refresh = BluetoothGatt.class.getMethod("refresh");
                        refresh.invoke(g);
                    } catch (Exception ignored) {}
                    final BluetoothGatt gg = g;
                    main.postDelayed(() -> {
                        try { gg.discoverServices(); }
                        catch (SecurityException e) { setStatus("服务发现失败。"); }
                    }, 250);
                } catch (SecurityException e) { setStatus("服务发现失败。"); }
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                ready = false;
                otaActive = false;
                sending = false;
                setStatus("设备已断开。");
            }
        }

        @Override public void onServicesDiscovered(BluetoothGatt g, int status) {
            if (status != BluetoothGatt.GATT_SUCCESS) {
                setStatus("GATT 服务发现失败：" + status);
                return;
            }
            BluetoothGattService svc = g.getService(SERVICE);
            if (svc == null) {
                // Some Android stacks return a stale/renamed service table after a
                // firmware update. Fall back to locating the OTA characteristics in
                // any discovered service, then report the actual service list.
                for (BluetoothGattService candidate : g.getServices()) {
                    if (candidate.getCharacteristic(OTA_RX) != null &&
                        candidate.getCharacteristic(OTA_TX) != null) {
                        svc = candidate;
                        break;
                    }
                }
            }
            if (svc == null) {
                StringBuilder uuids = new StringBuilder();
                for (BluetoothGattService s : g.getServices()) {
                    if (uuids.length() > 0) uuids.append(", ");
                    uuids.append(s.getUuid().toString());
                }
                setStatus("找不到 VoiceStick OTA 服务。发现服务: " +
                        (uuids.length() == 0 ? "无（请先在系统蓝牙里忘记 VS-FC30，再按住副键3秒重配）" : uuids));
                return;
            }
            otaRx = svc.getCharacteristic(OTA_RX);
            otaTx = svc.getCharacteristic(OTA_TX);
            auth = svc.getCharacteristic(AUTH);
            if (otaRx == null || otaTx == null) {
                setStatus("OTA 特征缺失。");
                return;
            }
            try {
                if (!g.setCharacteristicNotification(otaTx, true)) {
                    setStatus("订阅 OTA 通知失败。");
                    return;
                }
                BluetoothGattDescriptor d = otaTx.getDescriptor(CCCD);
                if (d != null) {
                    d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
                    g.writeDescriptor(d);
                }
                g.requestMtu(247);
                setStatus("已找到 OTA 服务，正在准备系统配对…");
                requestBondIfNeeded(g);
            } catch (SecurityException e) {
                setStatus("启用通知权限失败。");
            }
        }

        @Override public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor descriptor, int status) {
            if (!CCCD.equals(descriptor.getUuid())) return;
            if (status != BluetoothGatt.GATT_SUCCESS) {
                setStatus("订阅 OTA 通知失败：" + status);
                return;
            }
            if (auth != null) {
                try { g.readCharacteristic(auth); } catch (SecurityException e) { setReady(); }
            } else {
                setReady();
            }
        }

        @Override public void onCharacteristicRead(BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            if (AUTH.equals(c.getUuid())) {
                byte[] v = c.getValue();
                if (status == BluetoothGatt.GATT_SUCCESS && v != null && v.length > 0 && v[0] == 1) {
                    setReady();
                } else if (status == BluetoothGatt.GATT_INSUFFICIENT_AUTHENTICATION ||
                           status == BluetoothGatt.GATT_INSUFFICIENT_ENCRYPTION) {
                    ready = false;
                    setStatus("需要系统配对，正在重新发起…");
                    requestBondIfNeeded(g);
                    updateButtons();
                } else {
                    /* Old firmware may not expose the auth characteristic value;
                     * keep the connection usable and let OTA writes decide. */
                    setStatus("未读到授权值，仍可尝试 OTA；若失败请重新配对。");
                }
            }
        }

        @Override public void onMtuChanged(BluetoothGatt g, int newMtu, int status) {
            mtu = Math.max(23, newMtu);
            setStatus("已就绪，MTU=" + mtu);
        }

        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) {
            if (!OTA_TX.equals(c.getUuid())) return;
            byte[] raw = c.getValue();
            if (raw == null || raw.length < 4) return;
            /* OTA state frame: version(1), type(0x30), payload_len(le16), JSON. */
            int payloadLen = (raw[2] & 0xff) | ((raw[3] & 0xff) << 8);
            int start = 4;
            if (payloadLen <= 0 || start + payloadLen > raw.length) {
                payloadLen = raw.length - start;
            }
            String json = new String(raw, start, payloadLen, StandardCharsets.UTF_8);
            try {
                JSONObject o = new JSONObject(json);
                String event = o.optString("event");
                if ("ready".equals(event)) {
                    if (!sending && otaActive) {
                        sending = true;
                        offset = 0;
                        setStatus("设备已准备，开始传输…");
                        pump();
                    }
                } else if ("progress".equals(event)) {
                    int written = o.optInt("written", 0);
                    int size = o.optInt("size", firmware != null ? firmware.length : 0);
                    if (size > 0) setOtaProgress(Math.min(100, written * 100 / size));
                } else if ("done".equals(event)) {
                    otaActive = false;
                    sending = false;
                    setOtaProgress(100);
                    setStatus("OTA 完成，设备正在重启。请等待 5 秒后重新连接确认版本。");
                    cancelButton.setEnabled(false);
                } else if ("error".equals(event)) {
                    otaActive = false;
                    sending = false;
                    setStatus("OTA 失败：" + o.optString("code", json));
                    cancelButton.setEnabled(false);
                } else if ("aborted".equals(event)) {
                    otaActive = false;
                    sending = false;
                    setStatus("OTA 已取消。");
                }
            } catch (Exception e) {
                setStatus("OTA 状态解析失败：" + json);
            }
        }

        @Override public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            if (!OTA_RX.equals(c.getUuid())) return;
            synchronized (MainActivity.this) { writeBusy = false; }
            if (status != BluetoothGatt.GATT_SUCCESS) {
                otaActive = false;
                sending = false;
                setStatus("写入失败：" + status);
                return;
            }
            if (sending) pump();
        }
    };

    private void setReady() {
        ready = true;
        setStatus("设备已连接，可开始 OTA；若写入失败请重新配对。");
        updateButtons();
    }

    private void updateButtons() {
        runOnUiThread(() -> {
            /* Always clickable: the click handler explains exactly what is
             * missing instead of leaving the user with a dead button. */
            startButton.setEnabled(!otaActive);
            cancelButton.setEnabled(otaActive);
            scanButton.setEnabled(!otaActive);
            fileButton.setEnabled(!otaActive);
        });
    }

    private void pickFile() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        startActivityForResult(i, REQ_FILE);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_FILE || resultCode != RESULT_OK || data == null) return;
        Uri uri = data.getData();
        if (uri == null) return;
        try (InputStream in = getContentResolver().openInputStream(uri);
             ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            if (in == null) throw new Exception("无法打开文件");
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
                if (out.size() > 4 * 1024 * 1024) throw new Exception("固件超过 4MB");
            }
            firmware = out.toByteArray();
            if (firmware.length < 1024) throw new Exception("文件过小，不是固件");
            fileSelected = true;
            fileSummary = (uri.getLastPathSegment() != null ? uri.getLastPathSegment() : "firmware.bin")
                    + " · " + firmware.length + " bytes · SHA256 "
                    + sha256(firmware).substring(0, 12) + "…";
            fileView.setText("固件：" + fileSummary);
            setStatus("固件已选择，可开始 OTA。");
            updateButtons();
        } catch (Exception e) {
            firmware = null;
            fileSelected = false;
            fileView.setText("固件：未选择");
            setStatus("读取固件失败：" + e.getMessage());
            updateButtons();
        }
    }

    private String sha256(byte[] data) {
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            byte[] d = md.digest(data);
            StringBuilder sb = new StringBuilder();
            for (byte b : d) sb.append(String.format("%02x", b & 0xff));
            return sb.toString();
        } catch (Exception e) {
            return "?";
        }
    }

    private void startOta() {
        if (gatt == null || otaRx == null) {
            setStatus("OTA 服务尚未就绪：请先扫描连接 VS-XXXX。");
            return;
        }
        if (firmware == null) {
            setStatus("还没有选择固件：请点“选择固件”选择 VoiceStick-0.6.44.bin。");
            return;
        }
        try {
            if (currentDevice != null && currentDevice.getBondState() != BluetoothDevice.BOND_BONDED) {
                setStatus("还没有系统配对：请在弹出的配对请求点“配对”，然后重试。");
                requestBondIfNeeded(gatt);
                return;
            }
        } catch (SecurityException e) {
            setStatus("没有读取配对状态的权限。");
            return;
        }
        if (!ready) {
            /* Old firmware may not expose the auth value; still try OTA. */
            setStatus("授权未确认，先尝试 OTA；若设备拒绝请重新配对。");
        }
        transferId = new Random().nextInt(Integer.MAX_VALUE - 1) + 1;
        otaActive = true;
        sending = false;
        offset = 0;
        setOtaProgress(0);
        setStatus("发送 begin（" + firmware.length + " bytes）…");
        updateButtons();
        ByteBuffer b = ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN);
        b.put((byte) 1).put((byte) 0x20).putShort((short) 12).putInt(firmware.length).putInt(transferId);
        if (!writeOta(b.array())) {
            main.postDelayed(() -> {
                if (otaActive && !sending && offset == 0) {
                    writeOta(b.array());
                }
            }, 60);
        }
    }

    private int chunkSize() {
        return Math.max(8, mtu - 3 - 12);
    }

    private void pump() {
        if (!sending || gatt == null || otaRx == null || firmware == null) return;
        if (offset >= firmware.length) {
            sendEnd();
            return;
        }
        int n = Math.min(chunkSize(), firmware.length - offset);
        ByteBuffer b = ByteBuffer.allocate(12 + n).order(ByteOrder.LITTLE_ENDIAN);
        b.put((byte) 1).put((byte) 0x21).putShort((short) 12).putInt(transferId).putInt(offset);
        b.put(firmware, offset, n);
        offset += n;
        if (!writeOta(b.array())) {
            /* A previous GATT operation is still in flight. Let its callback
             * resume us instead of aborting the whole OTA. */
            offset -= n;
            main.postDelayed(this::pump, 30);
            return;
        }
        setOtaProgress(offset * 100 / firmware.length);
    }

    private void sendEnd() {
        sending = false;
        setStatus("传输完成，等待设备校验…");
        ByteBuffer b = ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN);
        b.put((byte) 1).put((byte) 0x22).putShort((short) 12).putInt(transferId).putInt(firmware.length);
        writeOta(b.array());
    }

    private synchronized boolean writeOta(byte[] data) {
        if (otaRx == null || gatt == null) return false;
        if (writeBusy) return false;
        try {
            otaRx.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
            otaRx.setValue(data);
            writeBusy = true;
            if (!gatt.writeCharacteristic(otaRx)) {
                writeBusy = false;
                return false;
            }
            return true;
        } catch (SecurityException e) {
            writeBusy = false;
            setStatus("没有 OTA 写入权限。");
            return false;
        }
    }

    private void abortOta() {
        if (!otaActive || gatt == null || otaRx == null) return;
        ByteBuffer b = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN);
        b.put((byte) 1).put((byte) 0x23).putShort((short) 8).putInt(transferId);
        otaActive = false;
        sending = false;
        writeOta(b.array());
        setStatus("已发送 abort。");
        updateButtons();
    }

    @Override
    protected void onDestroy() {
        try { unregisterReceiver(bondReceiver); } catch (Exception ignored) {}
        stopScan();
        if (gatt != null) {
            try { gatt.close(); } catch (Exception ignored) {}
            gatt = null;
        }
        super.onDestroy();
    }
}

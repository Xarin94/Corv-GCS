// UsbSerial.java - serial ports over the Android USB host API, for the telemetry radios and
// the flight controllers plugged into a phone or tablet (QtSerialPort has no access to them:
// Android gives an application no /dev/tty of a USB device).
//
// Drivers: CDC-ACM (ArduPilot / PX4 boards on their own USB, most modems), FTDI (FT232R,
// FT231X, FT230X: RFD900, SiK radios), Silicon Labs CP210x (SiK radios), WCH CH340 / CH341.
// The C++ side (libs/link/AndroidUsbSerial.cpp) lists, opens and writes through the static
// methods; the bytes read come back on a thread of this class through nativeData().
package com.corvsystems.gcs;

import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.hardware.usb.UsbConstants;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbEndpoint;
import android.hardware.usb.UsbInterface;
import android.hardware.usb.UsbManager;
import android.os.Build;

import java.util.ArrayList;

public class UsbSerial {
    private static native void nativeData(long handle, byte[] data, int length);
    private static native void nativeClosed(long handle, String reason);

    private static final int CDC = 0, FTDI = 1, CP210X = 2, CH34X = 3;
    private static final String ACTION_PERMISSION = "com.corvsystems.gcs.USB_PERMISSION";
    public static String lastError = "";

    private final long handle;
    private final UsbManager manager;
    private final UsbDevice device;
    private final UsbDeviceConnection conn;
    private final UsbInterface dataIf;
    private UsbInterface controlIf;
    private final UsbEndpoint in, out;
    private final int type;
    private volatile boolean running = true;
    private Thread reader;

    private static int typeOf(UsbDevice d) {
        switch (d.getVendorId()) {
        case 0x0403: return FTDI;
        case 0x10C4: return CP210X;
        case 0x1A86: return CH34X;
        default: return CDC;
        }
    }

    private static String driverName(int t) {
        return t == FTDI ? "FTDI" : t == CP210X ? "CP210x" : t == CH34X ? "CH34x" : "CDC";
    }

    /** The interface carrying the data: CDC data class, else the first with a bulk IN and OUT. */
    private static UsbInterface dataInterface(UsbDevice d) {
        UsbInterface fallback = null;
        for (int i = 0; i < d.getInterfaceCount(); ++i) {
            UsbInterface f = d.getInterface(i);
            if (bulk(f, UsbConstants.USB_DIR_IN) == null || bulk(f, UsbConstants.USB_DIR_OUT) == null) continue;
            if (f.getInterfaceClass() == UsbConstants.USB_CLASS_CDC_DATA) return f;
            if (fallback == null) fallback = f;
        }
        return fallback;
    }

    private static UsbEndpoint bulk(UsbInterface f, int dir) {
        for (int e = 0; e < f.getEndpointCount(); ++e) {
            UsbEndpoint ep = f.getEndpoint(e);
            if (ep.getType() == UsbConstants.USB_ENDPOINT_XFER_BULK && ep.getDirection() == dir) return ep;
        }
        return null;
    }

    private static UsbManager usb(Context ctx) { return (UsbManager) ctx.getSystemService(Context.USB_SERVICE); }

    /** One line per usable device: name, vid, pid (hex), product, manufacturer, serial, driver; tab separated. */
    public static String[] list(Context ctx) {
        ArrayList<String> out = new ArrayList<>();
        UsbManager m = usb(ctx);
        if (m == null) return new String[0];
        for (UsbDevice d : m.getDeviceList().values()) {
            if (dataInterface(d) == null) continue;
            String serial = "";
            try {
                if (m.hasPermission(d) && d.getSerialNumber() != null) serial = d.getSerialNumber();
            } catch (SecurityException e) { /* serial numbers need the permission */ }
            out.add(d.getDeviceName() + "\t" + String.format("%04x", d.getVendorId()) + "\t" + String.format("%04x", d.getProductId())
                    + "\t" + nz(d.getProductName()) + "\t" + nz(d.getManufacturerName()) + "\t" + serial + "\t" + driverName(typeOf(d)));
        }
        return out.toArray(new String[0]);
    }

    private static String nz(String s) { return s == null ? "" : s; }

    private static UsbDevice find(UsbManager m, String name) {
        return m == null ? null : m.getDeviceList().get(name);
    }

    public static boolean hasPermission(Context ctx, String name) {
        UsbManager m = usb(ctx);
        UsbDevice d = find(m, name);
        return d != null && m.hasPermission(d);
    }

    /** Asks the operator (a system dialog); the answer is read back with hasPermission(). */
    public static void requestPermission(Context ctx, String name) {
        UsbManager m = usb(ctx);
        UsbDevice d = find(m, name);
        if (d == null || m.hasPermission(d)) return;
        Intent intent = new Intent(ACTION_PERMISSION);
        intent.setPackage(ctx.getPackageName());   // explicit: Android 14 refuses a mutable implicit one
        int flags = Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0;
        m.requestPermission(d, PendingIntent.getBroadcast(ctx, 0, intent, flags));
    }

    /** Opens and configures the port (8N1 at baud), null with lastError set on failure. */
    public static UsbSerial open(Context ctx, String name, int baud, long handle) {
        UsbManager m = usb(ctx);
        UsbDevice d = find(m, name);
        if (d == null) { lastError = "device not found (unplugged?)"; return null; }
        if (!m.hasPermission(d)) { lastError = "no permission for the USB device"; return null; }
        try {
            UsbSerial s = new UsbSerial(m, d, baud, handle);
            s.start();
            return s;
        } catch (Exception e) {
            lastError = e.getMessage() != null ? e.getMessage() : e.toString();
            return null;
        }
    }

    private UsbSerial(UsbManager m, UsbDevice d, int baud, long handle) throws Exception {
        this.handle = handle;
        this.manager = m;
        this.device = d;
        this.type = typeOf(d);
        dataIf = dataInterface(d);
        in = bulk(dataIf, UsbConstants.USB_DIR_IN);
        out = bulk(dataIf, UsbConstants.USB_DIR_OUT);
        conn = m.openDevice(d);
        if (conn == null) throw new Exception("cannot open the USB device");
        if (type == CDC) {
            // The communication interface of the same function, for the line coding
            for (int i = 0; i < d.getInterfaceCount(); ++i) {
                UsbInterface f = d.getInterface(i);
                if (f.getInterfaceClass() == UsbConstants.USB_CLASS_COMM) { controlIf = f; break; }
            }
            if (controlIf != null) conn.claimInterface(controlIf, true);
        }
        if (!conn.claimInterface(dataIf, true)) {
            conn.close();
            throw new Exception("cannot claim the USB interface");
        }
        try {
            configure(baud);
        } catch (Exception e) {
            conn.close();
            throw e;
        }
    }

    private int ctrlOut(int requestType, int request, int value, int index, byte[] data) throws Exception {
        int n = conn.controlTransfer(requestType, request, value, index, data, data == null ? 0 : data.length, 1000);
        if (n < 0) throw new Exception(driverName(type) + " setup failed (request 0x" + Integer.toHexString(request) + ")");
        return n;
    }

    private int ctrlIn(int request, int value, int index, int length) {
        byte[] b = new byte[length];
        return conn.controlTransfer(0xC0, request, value, index, b, length, 1000);
    }

    private void configure(int baud) throws Exception {
        switch (type) {
        case FTDI: {
            int port = dataIf.getId() + 1;   // FTDI numbers the ports from 1
            ctrlOut(0x40, 0, 0, port, null);              // SIO_RESET
            ctrlOut(0x40, 2, 0, port, null);              // no flow control
            ctrlOut(0x40, 4, 8, port, null);              // 8N1
            int[] div = ftdiDivisor(baud);
            // A single-port chip takes the divisor's high bits as the index, a multi-port one with its port
            ctrlOut(0x40, 3, div[0], device.getInterfaceCount() > 1 ? (div[1] << 8) | port : div[1], null);
            ctrlOut(0x40, 9, 2, port, null);              // latency timer 2 ms (16 by default)
            ctrlOut(0x40, 1, 0x0300, port, null);         // DTR and RTS low, as on the desktop
            break;
        }
        case CP210X: {
            int i = dataIf.getId();
            ctrlOut(0x41, 0x00, 1, i, null);              // IFC_ENABLE
            ctrlOut(0x41, 0x1E, 0, i, new byte[]{(byte) baud, (byte) (baud >> 8), (byte) (baud >> 16), (byte) (baud >> 24)});
            ctrlOut(0x41, 0x03, 0x0800, i, null);         // SET_LINE_CTL: 8 bits, no parity, 1 stop
            ctrlOut(0x41, 0x07, 0x0300, i, null);         // SET_MHS: DTR and RTS low
            break;
        }
        case CH34X: {
            ctrlIn(0x5F, 0, 0, 2);                        // chip version
            ctrlOut(0x40, 0xA1, 0, 0, null);              // serial init
            ch34xBaud(baud);
            ctrlIn(0x95, 0x2518, 0, 2);
            ctrlOut(0x40, 0x9A, 0x2518, 0xC3, null);      // LCR: RX, TX, 8 bits, no parity, 1 stop
            ctrlIn(0x95, 0x0706, 0, 2);
            ctrlOut(0x40, 0xA1, 0x501F, 0xD90A, null);
            ch34xBaud(baud);
            ctrlOut(0x40, 0xA4, 0xFF, 0, null);           // modem lines: DTR and RTS low (active low bits)
            break;
        }
        default: {
            if (controlIf != null) {
                int i = controlIf.getId();
                byte[] coding = {(byte) baud, (byte) (baud >> 8), (byte) (baud >> 16), (byte) (baud >> 24), 0, 0, 8};
                // Boards on their own USB ignore the line coding; some answer with a stall
                conn.controlTransfer(0x21, 0x20, 0, i, coding, coding.length, 1000);   // SET_LINE_CODING
                conn.controlTransfer(0x21, 0x22, 0, i, null, 0, 1000);                 // SET_CONTROL_LINE_STATE: DTR, RTS low
            }
            break;
        }
        }
    }

    /** {value, index} of SIO_SET_BAUD_RATE for the 3 MHz clock of the FT232R / FT23xX / FT2232 in BM mode. */
    private static int[] ftdiDivisor(int baud) {
        if (baud >= 2_000_000) return new int[]{baud >= 3_000_000 ? 0 : 1, 0};
        int div8 = Math.round(3_000_000f * 8 / baud);
        int whole = div8 >> 3, frac = div8 & 7;
        final int[] code = {0, 3, 2, 4, 1, 5, 6, 7};   // eighths -> the chip's sub-integer code
        int c = code[frac];
        return new int[]{(whole & 0x3FFF) | ((c & 3) << 14), c >> 2};
    }

    private void ch34xBaud(int baud) throws Exception {
        long factor;
        int divisor;
        if (baud == 921600) {
            divisor = 7;
            factor = 0xF300;
        } else {
            factor = 1532620800L / baud;
            divisor = 3;
            while (factor > 0xFFF0 && divisor > 0) { factor >>= 3; --divisor; }
            if (factor > 0xFFF0) throw new Exception("CH34x: unsupported baud rate " + baud);
            factor = 0x10000 - factor;
        }
        divisor |= 0x0080;   // else a CH341A holds the bytes until its buffer is full
        ctrlOut(0x40, 0x9A, 0x1312, (int) ((factor & 0xFF00) | divisor), null);
        ctrlOut(0x40, 0x9A, 0x0F2C, (int) (factor & 0xFF), null);
    }

    private void start() {
        reader = new Thread(this::readLoop, "UsbSerial " + device.getDeviceName());
        reader.setPriority(Thread.MAX_PRIORITY);
        reader.start();
    }

    private void readLoop() {
        final int packet = Math.max(64, in.getMaxPacketSize());
        final byte[] buf = new byte[packet * 16];
        final byte[] clean = new byte[buf.length];
        long failingSince = 0;
        while (running) {
            int n = conn.bulkTransfer(in, buf, buf.length, 100);
            if (!running) break;
            if (n > 0) {
                failingSince = 0;
                if (type == FTDI) {
                    // Every packet starts with two modem status bytes
                    int m = 0;
                    for (int p = 0; p < n; p += packet) {
                        int len = Math.min(packet, n - p) - 2;
                        if (len > 0) { System.arraycopy(buf, p + 2, clean, m, len); m += len; }
                    }
                    if (m > 0) nativeData(handle, clean, m);
                } else {
                    nativeData(handle, buf, n);
                }
            } else {
                // -1 is a timeout as well as an error: unplugged once the device is gone
                long now = System.currentTimeMillis();
                if (failingSince == 0) failingSince = now;
                else if (now - failingSince > 1000) {
                    failingSince = now;
                    if (!manager.getDeviceList().containsKey(device.getDeviceName())) {
                        running = false;
                        nativeClosed(handle, "device unplugged");
                        break;
                    }
                }
            }
        }
    }

    /** Bytes written, -1 on failure. */
    public int write(byte[] data) {
        if (!running) return -1;
        int done = 0;
        while (done < data.length) {
            int len = Math.min(16384, data.length - done);
            byte[] chunk = done == 0 && len == data.length ? data : java.util.Arrays.copyOfRange(data, done, done + len);
            int n = conn.bulkTransfer(out, chunk, len, 1000);
            if (n < 0) return done > 0 ? done : -1;
            done += n;
        }
        return done;
    }

    public void close() {
        running = false;
        try {
            if (reader != null) reader.join(500);
        } catch (InterruptedException e) { /* closing anyway */ }
        try {
            conn.releaseInterface(dataIf);
            if (controlIf != null) conn.releaseInterface(controlIf);
        } catch (Exception e) { /* gone already */ }
        conn.close();
    }
}

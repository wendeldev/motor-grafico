package com.motorgrafico.export;

import java.io.ByteArrayOutputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.zip.CRC32;
import java.util.zip.Deflater;

/**
 * Escritor de ZIP com alinhamento de entradas não comprimidas (como o zipalign):
 * o Android exige resources.arsc alinhado em 4 bytes e bibliotecas .so em página.
 * O campo extra 0xd935 informa o alinhamento ao assinador (apksig), que o preserva.
 */
public final class ZipWriter implements AutoCloseable {
    private static final int ALIGN_EXTRA_ID = 0xd935;

    private final OutputStream out;
    private long offset;
    private final List<byte[]> central = new ArrayList<>();
    private final ByteBuffer tmp = ByteBuffer.allocate(64).order(ByteOrder.LITTLE_ENDIAN);

    public ZipWriter(String path) throws IOException {
        out = new FileOutputStream(path);
    }

    public void add(String name, byte[] content, boolean compress) throws IOException {
        byte[] nameBytes = name.getBytes(StandardCharsets.UTF_8);
        CRC32 crc = new CRC32();
        crc.update(content);
        byte[] stored = content;
        int method = 0;
        if (compress) {
            Deflater d = new Deflater(Deflater.BEST_COMPRESSION, true);
            d.setInput(content);
            d.finish();
            ByteArrayOutputStream bo = new ByteArrayOutputStream(content.length / 2 + 64);
            byte[] b = new byte[65536];
            while (!d.finished()) bo.write(b, 0, d.deflate(b));
            d.end();
            if (bo.size() < content.length) {
                stored = bo.toByteArray();
                method = 8;
            }
        }
        byte[] extra = new byte[0];
        if (method == 0) {
            int align = name.endsWith(".so") ? 16384 : 4;
            long dataStart = offset + 30 + nameBytes.length;
            int pad = (int) ((align - ((dataStart + 6) % align)) % align);
            extra = new byte[6 + pad];
            ByteBuffer e = ByteBuffer.wrap(extra).order(ByteOrder.LITTLE_ENDIAN);
            e.putShort((short) ALIGN_EXTRA_ID).putShort((short) (2 + pad)).putShort((short) align);
        }
        long localOffset = offset;
        int dosTime = 0x00210000;  // 1980-01-01: saída reprodutível
        writeLocal(nameBytes, extra, method, (int) crc.getValue(), stored.length, content.length, dosTime);
        out.write(stored);
        offset += stored.length;

        ByteBuffer c = ByteBuffer.allocate(46 + nameBytes.length).order(ByteOrder.LITTLE_ENDIAN);
        c.putInt(0x02014b50).putShort((short) 20).putShort((short) 20).putShort((short) 0x0800).putShort((short) method)
                .putInt(dosTime).putInt((int) crc.getValue()).putInt(stored.length).putInt(content.length)
                .putShort((short) nameBytes.length).putShort((short) 0).putShort((short) 0).putShort((short) 0)
                .putShort((short) 0).putInt(0).putInt((int) localOffset).put(nameBytes);
        central.add(c.array());
    }

    private void writeLocal(byte[] name, byte[] extra, int method, int crc, int csize, int usize, int time) throws IOException {
        ByteBuffer h = ByteBuffer.allocate(30).order(ByteOrder.LITTLE_ENDIAN);
        h.putInt(0x04034b50).putShort((short) 20).putShort((short) 0x0800).putShort((short) method).putInt(time)
                .putInt(crc).putInt(csize).putInt(usize).putShort((short) name.length).putShort((short) extra.length);
        out.write(h.array());
        out.write(name);
        out.write(extra);
        offset += 30 + name.length + extra.length;
    }

    @Override
    public void close() throws IOException {
        long cdStart = offset;
        long cdSize = 0;
        for (byte[] c : central) {
            out.write(c);
            cdSize += c.length;
        }
        ByteBuffer e = ByteBuffer.allocate(22).order(ByteOrder.LITTLE_ENDIAN);
        e.putInt(0x06054b50).putShort((short) 0).putShort((short) 0).putShort((short) central.size())
                .putShort((short) central.size()).putInt((int) cdSize).putInt((int) cdStart).putShort((short) 0);
        out.write(e.array());
        out.close();
        tmp.clear();
    }
}

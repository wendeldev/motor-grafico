package com.motorgrafico.export;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Leitura e alteração mínima do AndroidManifest.xml binário (formato AXML do aapt2), sem
 * dependências do Android. Usado pelo exportador para trocar o identificador do pacote, o nome
 * do app e a versão do APK modelo.
 *
 * Estratégia segura: o APK modelo é gerado com textos "reserva" longos; os novos textos são
 * gravados no mesmo espaço (nunca maiores), então nenhum deslocamento do arquivo muda.
 */
public final class BinaryXml {
    private static final int RES_STRING_POOL_TYPE = 0x0001;
    private static final int RES_XML_TYPE = 0x0003;
    private static final int RES_XML_START_ELEMENT_TYPE = 0x0102;
    private static final int UTF8_FLAG = 1 << 8;
    private static final int TYPE_STRING = 0x03;
    private static final int TYPE_INT_DEC = 0x10;

    private final byte[] data;
    private final ByteBuffer buf;
    private int poolStart, stringCount, stringsStart;
    private boolean utf8;

    public BinaryXml(byte[] axml) {
        data = axml.clone();
        buf = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
        if ((buf.getShort(0) & 0xFFFF) != RES_XML_TYPE) throw new IllegalArgumentException("não é XML binário do Android");
        int headerSize = buf.getShort(2) & 0xFFFF;
        int pos = headerSize;
        while (pos < data.length) {
            int type = buf.getShort(pos) & 0xFFFF;
            int size = buf.getInt(pos + 4);
            if (type == RES_STRING_POOL_TYPE) {
                poolStart = pos;
                stringCount = buf.getInt(pos + 8);
                int flags = buf.getInt(pos + 16);
                stringsStart = pos + buf.getInt(pos + 20);
                utf8 = (flags & UTF8_FLAG) != 0;
                return;
            }
            if (size <= 0) break;
            pos += size;
        }
        throw new IllegalArgumentException("string pool não encontrado");
    }

    public byte[] bytes() {
        return data.clone();
    }

    public int stringCount() {
        return stringCount;
    }

    private int stringOffset(int i) {
        int headerSize = buf.getShort(poolStart + 2) & 0xFFFF;
        return stringsStart + buf.getInt(poolStart + headerSize + 4 * i);
    }

    /** Lê o texto i do string pool. */
    public String string(int i) {
        int p = stringOffset(i);
        if (utf8) {
            int[] r = utf8Len(p);          // pula o comprimento em caracteres
            int[] b = utf8Len(r[1]);       // comprimento em bytes
            return new String(data, b[1], b[0], StandardCharsets.UTF_8);
        }
        int len = buf.getShort(p) & 0xFFFF;
        int q = p + 2;
        if ((len & 0x8000) != 0) {
            len = ((len & 0x7FFF) << 16) | (buf.getShort(p + 2) & 0xFFFF);
            q = p + 4;
        }
        char[] cs = new char[len];
        for (int k = 0; k < len; k++) cs[k] = (char) (buf.getShort(q + 2 * k) & 0xFFFF);
        return new String(cs);
    }

    /** {valor, posição depois do campo} de um comprimento UTF-8 (1 ou 2 bytes). */
    private int[] utf8Len(int p) {
        int v = data[p] & 0xFF;
        if ((v & 0x80) != 0) return new int[]{((v & 0x7F) << 8) | (data[p + 1] & 0xFF), p + 2};
        return new int[]{v, p + 1};
    }

    /** Capacidade (em caracteres UTF-16, ou bytes no pool UTF-8) do texto i. */
    private int capacity(int i) {
        int p = stringOffset(i);
        if (utf8) {
            int[] r = utf8Len(p);
            return utf8Len(r[1])[0];
        }
        int len = buf.getShort(p) & 0xFFFF;
        return (len & 0x8000) != 0 ? -1 : len;
    }

    /** Grava um texto no lugar do texto i. O novo texto não pode ser maior que o antigo. */
    public void setString(int i, String value) {
        int p = stringOffset(i);
        int cap = capacity(i);
        if (utf8) {
            byte[] b = value.getBytes(StandardCharsets.UTF_8);
            int chars = value.length();
            if (b.length > cap || cap >= 0x80 || chars >= 0x80)
                throw new IllegalArgumentException("texto longo demais: \"" + value + "\" (máx. " + Math.min(cap, 127) + " bytes)");
            data[p] = (byte) chars;
            data[p + 1] = (byte) b.length;
            System.arraycopy(b, 0, data, p + 2, b.length);
            for (int k = p + 2 + b.length; k <= p + 2 + cap; k++) data[k] = 0;
        } else {
            if (cap < 0 || value.length() > cap)
                throw new IllegalArgumentException("texto longo demais: \"" + value + "\" (máx. " + cap + " caracteres)");
            buf.putShort(p, (short) value.length());
            for (int k = 0; k < cap + 1; k++) buf.putShort(p + 2 + 2 * k, k < value.length() ? (short) value.charAt(k) : 0);
        }
    }

    public int indexOf(String s) {
        for (int i = 0; i < stringCount; i++) if (string(i).equals(s)) return i;
        return -1;
    }

    /**
     * Substitui o trecho {@code placeholder} em todos os textos que o contêm.
     * Retorna quantos textos foram alterados.
     */
    public int replaceInStrings(String placeholder, String replacement) {
        int n = 0;
        for (int i = 0; i < stringCount; i++) {
            String s = string(i);
            if (s.contains(placeholder)) {
                setString(i, s.replace(placeholder, replacement));
                n++;
            }
        }
        return n;
    }

    /** Atributos de um elemento: posições no arquivo para leitura/alteração. */
    private List<int[]> attributes(String element) {
        List<int[]> out = new ArrayList<>();
        int pos = buf.getShort(2) & 0xFFFF;
        while (pos + 8 <= data.length) {
            int type = buf.getShort(pos) & 0xFFFF;
            int headerSize = buf.getShort(pos + 2) & 0xFFFF;
            int size = buf.getInt(pos + 4);
            if (size <= 0) break;
            if (type == RES_XML_START_ELEMENT_TYPE) {
                int ext = pos + headerSize;
                int name = buf.getInt(ext + 4);
                int attrStart = buf.getShort(ext + 8) & 0xFFFF;
                int attrSize = buf.getShort(ext + 10) & 0xFFFF;
                int attrCount = buf.getShort(ext + 12) & 0xFFFF;
                if (name >= 0 && string(name).equals(element)) {
                    for (int a = 0; a < attrCount; a++) {
                        int ap = ext + attrStart + a * attrSize;
                        out.add(new int[]{ap, buf.getInt(ap + 4)});  // posição, índice do nome
                    }
                    return out;
                }
            }
            pos += size;
        }
        return out;
    }

    /** Valor inteiro de um atributo (ex.: manifest/versionCode), ou null. */
    public Integer intAttribute(String element, String attr) {
        for (int[] a : attributes(element)) {
            if (!string(a[1]).equals(attr)) continue;
            int dataType = data[a[0] + 15] & 0xFF;
            if (dataType >= TYPE_INT_DEC) return buf.getInt(a[0] + 16);
        }
        return null;
    }

    public void setIntAttribute(String element, String attr, int value) {
        for (int[] a : attributes(element)) {
            if (!string(a[1]).equals(attr)) continue;
            buf.putInt(a[0] + 8, -1);          // sem valor bruto em texto
            data[a[0] + 15] = (byte) TYPE_INT_DEC;
            buf.putInt(a[0] + 16, value);
            return;
        }
        throw new IllegalArgumentException("atributo não encontrado: " + element + "/" + attr);
    }

    /** Valor de texto de um atributo (ex.: manifest/package), ou null. */
    public String stringAttribute(String element, String attr) {
        for (int[] a : attributes(element)) {
            if (!string(a[1]).equals(attr)) continue;
            int raw = buf.getInt(a[0] + 8);
            if (raw >= 0) return string(raw);
            if ((data[a[0] + 15] & 0xFF) == TYPE_STRING) return string(buf.getInt(a[0] + 16));
        }
        return null;
    }
}

package com.motorgrafico.export;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.math.BigInteger;
import java.nio.charset.StandardCharsets;
import java.security.KeyPair;
import java.security.PrivateKey;
import java.security.Signature;
import java.security.cert.CertificateFactory;
import java.security.cert.X509Certificate;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.TimeZone;

/**
 * Gera um certificado X.509 autoassinado (DER) sem bibliotecas externas — o Android não traz
 * um gerador de certificados público. É o "documento" da chave que assina os jogos exportados.
 */
public final class SelfSignedCert {
    private SelfSignedCert() {}

    // OIDs
    private static final int[] SHA256_RSA = {1, 2, 840, 113549, 1, 1, 11};
    private static final int[] CN = {2, 5, 4, 3};

    public static X509Certificate create(KeyPair kp, String commonName, int validYears) throws Exception {
        long now = System.currentTimeMillis();
        Date from = new Date(now - 24L * 3600 * 1000);
        Date to = new Date(now + validYears * 365L * 24 * 3600 * 1000);
        byte[] algId = seq(oid(SHA256_RSA), new byte[]{0x05, 0x00});
        byte[] name = seq(set(seq(oid(CN), tlv(0x0C, commonName.getBytes(StandardCharsets.UTF_8)))));
        byte[] tbs = seq(
                tlv(0xA0, integer(BigInteger.valueOf(2))),                 // v3
                integer(new BigInteger(63, new java.security.SecureRandom()).add(BigInteger.ONE)),
                algId,
                name,
                seq(time(from), time(to)),
                name,
                kp.getPublic().getEncoded());                              // SubjectPublicKeyInfo
        Signature s = Signature.getInstance("SHA256withRSA");
        s.initSign(kp.getPrivate());
        s.update(tbs);
        byte[] sig = s.sign();
        byte[] bitString = new byte[sig.length + 1];
        System.arraycopy(sig, 0, bitString, 1, sig.length);
        byte[] cert = seq(tbs, algId, tlv(0x03, bitString));
        return (X509Certificate) CertificateFactory.getInstance("X.509").generateCertificate(new ByteArrayInputStream(cert));
    }

    public static boolean matches(X509Certificate c, PrivateKey k) {
        try {
            Signature s = Signature.getInstance("SHA256withRSA");
            s.initSign(k);
            s.update(new byte[]{1, 2, 3});
            byte[] sig = s.sign();
            s.initVerify(c.getPublicKey());
            s.update(new byte[]{1, 2, 3});
            return s.verify(sig);
        } catch (Exception e) {
            return false;
        }
    }

    // ---- DER
    private static byte[] tlv(int tag, byte[] value) {
        ByteArrayOutputStream o = new ByteArrayOutputStream();
        o.write(tag);
        int n = value.length;
        if (n < 0x80) {
            o.write(n);
        } else {
            int bytes = n > 0xFFFFFF ? 4 : n > 0xFFFF ? 3 : n > 0xFF ? 2 : 1;
            o.write(0x80 | bytes);
            for (int i = bytes - 1; i >= 0; i--) o.write((n >> (8 * i)) & 0xFF);
        }
        o.write(value, 0, value.length);
        return o.toByteArray();
    }

    private static byte[] concat(byte[]... parts) {
        ByteArrayOutputStream o = new ByteArrayOutputStream();
        for (byte[] p : parts) o.write(p, 0, p.length);
        return o.toByteArray();
    }

    private static byte[] seq(byte[]... parts) {
        return tlv(0x30, concat(parts));
    }

    private static byte[] set(byte[]... parts) {
        return tlv(0x31, concat(parts));
    }

    private static byte[] integer(BigInteger v) {
        return tlv(0x02, v.toByteArray());
    }

    private static byte[] oid(int[] arcs) {
        ByteArrayOutputStream o = new ByteArrayOutputStream();
        o.write(arcs[0] * 40 + arcs[1]);
        for (int i = 2; i < arcs.length; i++) {
            int v = arcs[i];
            int len = 0;
            byte[] tmp = new byte[5];
            do {
                tmp[len++] = (byte) (v & 0x7F);
                v >>>= 7;
            } while (v != 0);
            for (int k = len - 1; k >= 0; k--) o.write(tmp[k] | (k > 0 ? 0x80 : 0));
        }
        return tlv(0x06, o.toByteArray());
    }

    private static byte[] time(Date d) {
        // UTCTime até 2049, GeneralizedTime depois (regra do X.509).
        SimpleDateFormat utc = new SimpleDateFormat("yyMMddHHmmss'Z'", Locale.US);
        utc.setTimeZone(TimeZone.getTimeZone("UTC"));
        SimpleDateFormat gen = new SimpleDateFormat("yyyyMMddHHmmss'Z'", Locale.US);
        gen.setTimeZone(TimeZone.getTimeZone("UTC"));
        int year = Integer.parseInt(gen.format(d).substring(0, 4));
        if (year < 2050) return tlv(0x17, utc.format(d).getBytes(StandardCharsets.US_ASCII));
        return tlv(0x18, gen.format(d).getBytes(StandardCharsets.US_ASCII));
    }
}

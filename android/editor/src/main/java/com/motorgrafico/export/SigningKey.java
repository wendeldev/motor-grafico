package com.motorgrafico.export;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.security.KeyFactory;
import java.security.KeyPair;
import java.security.KeyPairGenerator;
import java.security.PrivateKey;
import java.security.cert.CertificateFactory;
import java.security.cert.X509Certificate;
import java.security.spec.PKCS8EncodedKeySpec;

/**
 * Chave que assina os jogos exportados. Fica em dois arquivos (chave.pk8 e chave.cer) na pasta
 * do editor. Atualizações de um jogo instalado só são aceitas pelo Android se forem assinadas
 * com a MESMA chave — por isso ela deve entrar no backup.
 */
public final class SigningKey {
    public final PrivateKey privateKey;
    public final X509Certificate certificate;

    private SigningKey(PrivateKey k, X509Certificate c) {
        privateKey = k;
        certificate = c;
    }

    public static File keyFile(File dir) {
        return new File(dir, "chave.pk8");
    }

    public static File certFile(File dir) {
        return new File(dir, "chave.cer");
    }

    public static boolean exists(File dir) {
        return keyFile(dir).exists() && certFile(dir).exists();
    }

    public static SigningKey loadOrCreate(File dir) throws Exception {
        if (exists(dir)) return load(dir);
        return create(dir);
    }

    public static SigningKey load(File dir) throws Exception {
        byte[] k = ApkExporter.readFile(keyFile(dir));
        byte[] c = ApkExporter.readFile(certFile(dir));
        PrivateKey pk = KeyFactory.getInstance("RSA").generatePrivate(new PKCS8EncodedKeySpec(k));
        X509Certificate cert = (X509Certificate) CertificateFactory.getInstance("X.509")
                .generateCertificate(new ByteArrayInputStream(c));
        if (!SelfSignedCert.matches(cert, pk)) throw new IOException("chave e certificado não combinam");
        return new SigningKey(pk, cert);
    }

    public static SigningKey create(File dir) throws Exception {
        KeyPairGenerator g = KeyPairGenerator.getInstance("RSA");
        g.initialize(2048);
        KeyPair kp = g.generateKeyPair();
        X509Certificate cert = SelfSignedCert.create(kp, "Motor Grafico - jogos exportados", 30);
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        write(keyFile(dir), kp.getPrivate().getEncoded());
        write(certFile(dir), cert.getEncoded());
        return new SigningKey(kp.getPrivate(), cert);
    }

    private static void write(File f, byte[] data) throws IOException {
        try (OutputStream o = new FileOutputStream(f)) {
            o.write(data);
        }
    }
}

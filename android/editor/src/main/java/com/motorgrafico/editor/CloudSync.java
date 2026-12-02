package com.motorgrafico.editor;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.UnsupportedEncodingException;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.charset.Charset;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Troca de projetos com o Claude pelo GitHub (API de conteúdo do repositório).
 *
 * O Claude publica cada projeto como projetos/&lt;nome&gt;.zip no repositório; o editor lista esses .zip, baixa e
 * importa. No sentido contrário, envia o projeto do tablet como projetos/&lt;nome&gt;.zip (precisa de token com
 * permissão de escrita). Java puro (sem Android) para poder ser testado no computador.
 */
public final class CloudSync {
    public static final String FOLDER = "projetos";
    private static final Charset UTF8 = Charset.forName("UTF-8");

    public String api = "https://api.github.com";
    public final String repo;     // "dono/repositorio"
    public final String branch;   // vazio = ramo principal do repositório
    public final String token;    // vazio = sem token (só repositório público)

    public CloudSync(String repo, String branch, String token) {
        this.repo = repo == null ? "" : repo.trim();
        this.branch = branch == null ? "" : branch.trim();
        this.token = token == null ? "" : token.trim();
    }

    /** Um projeto publicado (projetos/x.zip). */
    public static final class Remote {
        public String name;   // "meu-jogo" (sem .zip)
        public String path;   // "projetos/meu-jogo.zip"
        public String sha;    // muda a cada nova versão
        public long size;
    }

    public static final class SyncException extends IOException {
        public final int status;

        SyncException(int status, String msg) {
            super(msg);
            this.status = status;
        }
    }

    /** Lista os .zip da pasta projetos/. */
    public List<Remote> list() throws IOException {
        Object body = MiniJson.parse(new String(request("GET", contentsUrl(FOLDER), null, "application/vnd.github+json"), UTF8));
        List<Remote> out = new ArrayList<Remote>();
        if (!(body instanceof List)) throw new SyncException(0, "Resposta inesperada do GitHub (projetos/ não é uma pasta).");
        for (Object o : (List<?>) body) {
            if (!(o instanceof Map)) continue;
            Map<?, ?> m = (Map<?, ?>) o;
            String name = String.valueOf(m.get("name"));
            if (!"file".equals(m.get("type")) || !name.endsWith(".zip")) continue;
            Remote r = new Remote();
            r.name = name.substring(0, name.length() - 4);
            r.path = String.valueOf(m.get("path"));
            r.sha = String.valueOf(m.get("sha"));
            Object size = m.get("size");
            r.size = size instanceof Number ? ((Number) size).longValue() : 0;
            out.add(r);
        }
        return out;
    }

    /** Baixa o conteúdo bruto de um arquivo do repositório. */
    public void download(String path, OutputStream out) throws IOException {
        out.write(request("GET", contentsUrl(path), null, "application/vnd.github.raw"));
    }

    /** Envia (cria ou substitui) um arquivo. Retorna o sha novo. */
    public String upload(String path, byte[] data, String message) throws IOException {
        String sha = null;
        try {
            Object cur = MiniJson.parse(new String(request("GET", contentsUrl(path), null, "application/vnd.github+json"), UTF8));
            if (cur instanceof Map) sha = (String) ((Map<?, ?>) cur).get("sha");
        } catch (SyncException e) {
            if (e.status != 404) throw e;   // 404 = arquivo novo
        }
        StringBuilder b = new StringBuilder();
        b.append("{\"message\":").append(MiniJson.quote(message));
        b.append(",\"content\":\"").append(Base64Enc.encode(data)).append('"');
        if (!branch.isEmpty()) b.append(",\"branch\":").append(MiniJson.quote(branch));
        if (sha != null) b.append(",\"sha\":").append(MiniJson.quote(sha));
        b.append('}');
        Object resp = MiniJson.parse(new String(request("PUT", contentsUrl(path).replaceAll("\\?ref=.*$", ""),
                b.toString().getBytes(UTF8), "application/vnd.github+json"), UTF8));
        if (resp instanceof Map) {
            Object content = ((Map<?, ?>) resp).get("content");
            if (content instanceof Map) return String.valueOf(((Map<?, ?>) content).get("sha"));
        }
        return "";
    }

    private String contentsUrl(String path) throws UnsupportedEncodingException {
        if (!repo.matches("[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+")) throw new IllegalArgumentException("Repositório inválido: use dono/nome");
        StringBuilder p = new StringBuilder();
        for (String part : path.split("/")) {
            if (part.isEmpty()) continue;
            p.append('/').append(URLEncoder.encode(part, "UTF-8").replace("+", "%20"));
        }
        String url = api + "/repos/" + repo + "/contents" + p;
        if (!branch.isEmpty()) url += "?ref=" + URLEncoder.encode(branch, "UTF-8");
        return url;
    }

    private byte[] request(String method, String url, byte[] body, String accept) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setRequestMethod(method);
        c.setConnectTimeout(20000);
        c.setReadTimeout(120000);
        c.setRequestProperty("Accept", accept);
        c.setRequestProperty("X-GitHub-Api-Version", "2022-11-28");
        c.setRequestProperty("User-Agent", "MotorGrafico-Editor");
        if (!token.isEmpty()) c.setRequestProperty("Authorization", "Bearer " + token);
        if (body != null) {
            c.setDoOutput(true);
            c.setRequestProperty("Content-Type", "application/json; charset=utf-8");
            c.setFixedLengthStreamingMode(body.length);
            OutputStream os = c.getOutputStream();
            os.write(body);
            os.close();
        }
        int status = c.getResponseCode();
        InputStream in = status >= 400 ? c.getErrorStream() : c.getInputStream();
        byte[] data = readAll(in);
        c.disconnect();
        if (status >= 400) throw new SyncException(status, explain(status, new String(data, UTF8)));
        return data;
    }

    private String explain(int status, String body) {
        String msg = "";
        try {
            Object o = MiniJson.parse(body);
            if (o instanceof Map && ((Map<?, ?>) o).get("message") != null) msg = " (" + ((Map<?, ?>) o).get("message") + ")";
        } catch (RuntimeException ignored) {
            // corpo não é JSON
        }
        switch (status) {
            case 401:
                return "Token recusado pelo GitHub: confira se foi copiado inteiro e se não expirou." + msg;
            case 403:
                return "Sem permissão: o token precisa de acesso a \"Contents\" deste repositório "
                        + "(leitura para baixar, leitura e escrita para enviar)." + msg;
            case 404:
                return "Não encontrado. Repositório privado precisa de token; confira também o nome do repositório e o ramo "
                        + (branch.isEmpty() ? "(vazio = principal)" : "\"" + branch + "\"") + "." + msg;
            case 409:
            case 422:
                return "O GitHub recusou o envio (o arquivo mudou no meio do caminho?). Tente de novo." + msg;
            default:
                return "Erro " + status + " do GitHub." + msg;
        }
    }

    static byte[] readAll(InputStream in) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        if (in == null) return out.toByteArray();
        byte[] buf = new byte[64 * 1024];
        int n;
        while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        in.close();
        return out.toByteArray();
    }

    /** Nome de arquivo seguro para projetos/&lt;nome&gt;.zip a partir do nome da pasta ("Meu Jogo 2" -> "meu-jogo-2"). */
    public static String slug(String s) {
        StringBuilder b = new StringBuilder();
        for (char ch : s.toLowerCase().toCharArray()) {
            if (Character.isLetterOrDigit(ch)) b.append(ch);
            else if (b.length() > 0 && b.charAt(b.length() - 1) != '-') b.append('-');
        }
        while (b.length() > 0 && b.charAt(b.length() - 1) == '-') b.setLength(b.length() - 1);
        return b.length() == 0 ? "projeto" : b.toString();
    }

    /** Base64 padrão (java.util.Base64 só existe a partir do Android 8). */
    static final class Base64Enc {
        private static final char[] T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/".toCharArray();

        static String encode(byte[] d) {
            StringBuilder b = new StringBuilder((d.length + 2) / 3 * 4);
            int i = 0;
            for (; i + 2 < d.length; i += 3) {
                int v = (d[i] & 0xff) << 16 | (d[i + 1] & 0xff) << 8 | (d[i + 2] & 0xff);
                b.append(T[v >> 18]).append(T[(v >> 12) & 63]).append(T[(v >> 6) & 63]).append(T[v & 63]);
            }
            if (i + 1 == d.length) {
                int v = (d[i] & 0xff) << 16;
                b.append(T[v >> 18]).append(T[(v >> 12) & 63]).append("==");
            } else if (i + 2 == d.length) {
                int v = (d[i] & 0xff) << 16 | (d[i + 1] & 0xff) << 8;
                b.append(T[v >> 18]).append(T[(v >> 12) & 63]).append(T[(v >> 6) & 63]).append('=');
            }
            return b.toString();
        }
    }

    /** JSON mínimo (o org.json do Android não existe no computador, onde isto é testado). */
    static final class MiniJson {
        private final String s;
        private int i;

        private MiniJson(String s) {
            this.s = s;
        }

        static Object parse(String text) {
            MiniJson p = new MiniJson(text);
            p.ws();
            Object v = p.value();
            p.ws();
            if (p.i != p.s.length()) throw new IllegalArgumentException("JSON com sobra na posição " + p.i);
            return v;
        }

        static String quote(String v) {
            StringBuilder b = new StringBuilder("\"");
            for (char ch : v.toCharArray()) {
                if (ch == '"' || ch == '\\') b.append('\\').append(ch);
                else if (ch < 0x20) b.append(String.format("\\u%04x", (int) ch));
                else b.append(ch);
            }
            return b.append('"').toString();
        }

        private void ws() {
            while (i < s.length() && Character.isWhitespace(s.charAt(i))) i++;
        }

        private char peek() {
            if (i >= s.length()) throw new IllegalArgumentException("JSON incompleto");
            return s.charAt(i);
        }

        private Object value() {
            char c = peek();
            if (c == '{') {
                Map<String, Object> m = new LinkedHashMap<String, Object>();
                i++;
                ws();
                if (peek() == '}') { i++; return m; }
                while (true) {
                    ws();
                    String k = string();
                    ws();
                    if (peek() != ':') throw new IllegalArgumentException("esperava ':'");
                    i++;
                    ws();
                    m.put(k, value());
                    ws();
                    char d = peek();
                    i++;
                    if (d == '}') return m;
                    if (d != ',') throw new IllegalArgumentException("esperava ','");
                }
            }
            if (c == '[') {
                List<Object> l = new ArrayList<Object>();
                i++;
                ws();
                if (peek() == ']') { i++; return l; }
                while (true) {
                    ws();
                    l.add(value());
                    ws();
                    char d = peek();
                    i++;
                    if (d == ']') return l;
                    if (d != ',') throw new IllegalArgumentException("esperava ','");
                }
            }
            if (c == '"') return string();
            if (s.startsWith("true", i)) { i += 4; return Boolean.TRUE; }
            if (s.startsWith("false", i)) { i += 5; return Boolean.FALSE; }
            if (s.startsWith("null", i)) { i += 4; return null; }
            int st = i;
            while (i < s.length() && "+-0123456789.eE".indexOf(s.charAt(i)) >= 0) i++;
            if (st == i) throw new IllegalArgumentException("valor inválido na posição " + st);
            return Double.parseDouble(s.substring(st, i));
        }

        private String string() {
            if (peek() != '"') throw new IllegalArgumentException("esperava texto");
            i++;
            StringBuilder b = new StringBuilder();
            while (true) {
                char c = peek();
                i++;
                if (c == '"') return b.toString();
                if (c != '\\') { b.append(c); continue; }
                char e = peek();
                i++;
                switch (e) {
                    case 'n': b.append('\n'); break;
                    case 't': b.append('\t'); break;
                    case 'r': b.append('\r'); break;
                    case 'b': b.append('\b'); break;
                    case 'f': b.append('\f'); break;
                    case 'u': b.append((char) Integer.parseInt(s.substring(i, i + 4), 16)); i += 4; break;
                    default: b.append(e);
                }
            }
        }
    }
}

import com.motorgrafico.editor.CloudSync;
import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpServer;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.net.InetSocketAddress;
import java.net.URLDecoder;
import java.nio.charset.StandardCharsets;
import java.util.Base64;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Random;

/** "Baixar do Claude"/"Enviar ao Claude" contra um GitHub falso (API de conteúdo) rodando no próprio teste. */
public class CloudSyncTest {
    static int fails = 0;
    static final Map<String, byte[]> files = new HashMap<>();   // caminho -> conteúdo
    static final Map<String, String> shas = new HashMap<>();
    static String lastAuth = "", lastAccept = "", lastRef = "", lastPutBody = "";
    static int shaCounter = 0;

    static void check(boolean ok, String what) {
        System.out.println((ok ? "[ok]    " : "[FALHA] ") + what);
        if (!ok) fails++;
    }

    static void send(HttpExchange ex, int status, byte[] body) throws java.io.IOException {
        ex.sendResponseHeaders(status, body.length == 0 ? -1 : body.length);
        if (body.length > 0) ex.getResponseBody().write(body);
        ex.close();
    }

    static byte[] readAll(InputStream in) throws java.io.IOException {
        ByteArrayOutputStream o = new ByteArrayOutputStream();
        byte[] b = new byte[8192];
        int n;
        while ((n = in.read(b)) > 0) o.write(b, 0, n);
        return o.toByteArray();
    }

    public static void main(String[] args) throws Exception {
        HttpServer srv = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
        srv.createContext("/", ex -> {
            String raw = ex.getRequestURI().getRawPath();
            String q = ex.getRequestURI().getRawQuery();
            lastAuth = String.valueOf(ex.getRequestHeaders().getFirst("Authorization"));
            lastAccept = String.valueOf(ex.getRequestHeaders().getFirst("Accept"));
            lastRef = q == null ? "" : URLDecoder.decode(q, "UTF-8");
            String prefix = "/repos/dono/repo/contents/";
            if (!raw.startsWith(prefix)) { send(ex, 404, "{\"message\":\"Not Found\"}".getBytes()); return; }
            if (!"Bearer segredo".equals(lastAuth)) { send(ex, 404, "{\"message\":\"Not Found\"}".getBytes()); return; }
            String path = URLDecoder.decode(raw.substring(prefix.length()), "UTF-8");
            String m = ex.getRequestMethod();
            if (m.equals("GET") && path.equals("projetos")) {
                StringBuilder b = new StringBuilder("[");
                for (String p : files.keySet()) {
                    if (b.length() > 1) b.append(',');
                    b.append("{\"name\":\"").append(p.substring(p.indexOf('/') + 1)).append("\",\"path\":\"").append(p)
                     .append("\",\"sha\":\"").append(shas.get(p)).append("\",\"size\":").append(files.get(p).length)
                     .append(",\"type\":\"file\",\"_links\":{\"self\":\"x\"}}");
                }
                b.append(",{\"name\":\"LEIA-ME.md\",\"path\":\"projetos/LEIA-ME.md\",\"sha\":\"z\",\"size\":3,\"type\":\"file\"}");
                b.append(",{\"name\":\"jogo\",\"path\":\"projetos/jogo\",\"sha\":\"d\",\"size\":0,\"type\":\"dir\"}]");
                send(ex, 200, b.toString().getBytes(StandardCharsets.UTF_8));
            } else if (m.equals("GET")) {
                byte[] d = files.get(path);
                if (d == null) { send(ex, 404, "{\"message\":\"Not Found\"}".getBytes()); return; }
                if (lastAccept.equals("application/vnd.github.raw")) send(ex, 200, d);
                else send(ex, 200, ("{\"sha\":\"" + shas.get(path) + "\",\"path\":\"" + path + "\"}").getBytes(StandardCharsets.UTF_8));
            } else if (m.equals("PUT")) {
                lastPutBody = new String(readAll(ex.getRequestBody()), StandardCharsets.UTF_8);
                boolean exists = files.containsKey(path);
                boolean hasSha = lastPutBody.contains("\"sha\":\"" + shas.get(path) + "\"");
                if (exists && !hasSha) { send(ex, 409, "{\"message\":\"sha wasn't supplied\"}".getBytes()); return; }
                int a = lastPutBody.indexOf("\"content\":\"") + 11;
                files.put(path, Base64.getDecoder().decode(lastPutBody.substring(a, lastPutBody.indexOf('"', a))));
                String sha = "sha" + (++shaCounter);
                shas.put(path, sha);
                send(ex, exists ? 200 : 201, ("{\"content\":{\"sha\":\"" + sha + "\"},\"commit\":{}}").getBytes());
            } else {
                send(ex, 405, new byte[0]);
            }
        });
        srv.start();
        String api = "http://127.0.0.1:" + srv.getAddress().getPort();

        byte[] zip = new byte[300000];
        new Random(5).nextBytes(zip);
        files.put("projetos/aventura-çã.zip", zip);
        shas.put("projetos/aventura-çã.zip", "sha0");

        CloudSync cs = new CloudSync("dono/repo", "meu-ramo", "segredo");
        cs.api = api;
        List<CloudSync.Remote> l = cs.list();
        check(l.size() == 1 && l.get(0).name.equals("aventura-çã") && l.get(0).sha.equals("sha0") && l.get(0).size == zip.length
              && lastRef.equals("ref=meu-ramo") && lastAuth.equals("Bearer segredo"),
              "lista só os .zip de projetos/ (nome com acento, ramo e token enviados)");
        ByteArrayOutputStream got = new ByteArrayOutputStream();
        cs.download(l.get(0).path, got);
        check(java.util.Arrays.equals(got.toByteArray(), zip) && lastAccept.equals("application/vnd.github.raw"), "baixa o .zip bruto");

        byte[] mine = "projeto do tablet ✓".getBytes(StandardCharsets.UTF_8);
        String sha = cs.upload("projetos/novo.zip", mine, "Enviado \"do tablet\"");
        check(sha.equals("sha1") && java.util.Arrays.equals(files.get("projetos/novo.zip"), mine) && !lastPutBody.contains("\"sha\"")
              && lastPutBody.contains("\"branch\":\"meu-ramo\"") && lastPutBody.contains("\\\"do tablet\\\""),
              "envia arquivo novo (sem sha, com ramo e mensagem escapada)");
        String sha2 = cs.upload("projetos/novo.zip", zip, "de novo");
        check(sha2.equals("sha2") && java.util.Arrays.equals(files.get("projetos/novo.zip"), zip), "substitui arquivo existente (manda o sha atual)");

        CloudSync semToken = new CloudSync("dono/repo", "", "");
        semToken.api = api;
        try {
            semToken.list();
            check(false, "sem token: erro explicado");
        } catch (CloudSync.SyncException e) {
            check(e.status == 404 && e.getMessage().contains("privado precisa de token"), "sem token: erro explicado (" + e.getMessage() + ")");
        }
        try {
            new CloudSync("isso não é repo", "", "").list();
            check(false, "repositório inválido recusado");
        } catch (IllegalArgumentException e) {
            check(true, "repositório inválido recusado");
        }
        check(CloudSync.slug("Meu Jogo 2!").equals("meu-jogo-2") && CloudSync.slug("Ação").equals("ação"), "nome do .zip a partir da pasta");
        srv.stop(0);
        System.out.println("CloudSync: " + fails + " falhas");
        System.exit(fails == 0 ? 0 : 1);
    }
}

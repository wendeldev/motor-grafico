package com.motorgrafico.editor;

import android.content.Context;
import android.content.SharedPreferences;

import com.motorgrafico.runtime.NativeBridge;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Iterator;
import java.util.Locale;

/**
 * Geração na nuvem (opcional) para o Estúdio de Criação.
 *
 * Regras de economia:
 *  - Nada é pago sem confirmação: o custo estimado aparece antes e o núcleo (studioCheckBudget) só libera com o
 *    "sim" do usuário e dentro dos limites (por geração e por mês) que ele mesmo define.
 *  - A chave é do usuário: fica só no armazenamento privado do app neste aparelho (nunca no APK nem no projeto).
 *  - Provedores vêm de JSON (padrão do núcleo ou um arquivo studio_providers.json trocado pelo usuário): mudar de
 *    provedor não exige reconstruir o aplicativo.
 *  - O Estúdio funciona inteiro sem nuvem (gerador local).
 */
final class StudioCloud {
    private static final String PREFS = "estudio_nuvem";
    static final String PROVIDERS_FILE = "studio_providers.json";

    private StudioCloud() {}

    static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    static String key(Context c, String provider) {
        return prefs(c).getString("chave_" + provider, "");
    }

    static void setKey(Context c, String provider, String key) {
        prefs(c).edit().putString("chave_" + provider, key.trim()).apply();
    }

    static String month() {
        return new SimpleDateFormat("yyyy-MM", Locale.US).format(new Date());
    }

    /** Registro de gastos e limites (guardado só no aparelho). */
    static JSONObject ledger(Context c) {
        try {
            JSONObject l = new JSONObject(prefs(c).getString("registro", "{}"));
            if (!l.has("limiteMes")) l.put("limiteMes", 100);
            if (!l.has("limiteGeracao")) l.put("limiteGeracao", 40);
            if (!l.has("bloqueado")) l.put("bloqueado", true);   // começa desligado: o usuário liga se quiser
            return l;
        } catch (Exception e) {
            return new JSONObject();
        }
    }

    static void saveLedger(Context c, JSONObject l) {
        prefs(c).edit().putString("registro", l.toString()).apply();
    }

    /** Provedores: arquivo do usuário (se houver) ou os do núcleo. */
    static JSONArray providers(Context c) {
        File f = new File(c.getFilesDir(), PROVIDERS_FILE);
        if (f.exists()) {
            try (InputStream in = new java.io.FileInputStream(f)) {
                JSONObject o = new JSONObject(readAll(in));
                JSONArray a = o.optJSONArray("provedores");
                if (a != null && a.length() > 0) return a;
            } catch (Exception ignored) {
            }
        }
        try {
            return new JSONObject(NativeBridge.studio("{\"acao\":\"provedores\"}")).optJSONArray("provedores");
        } catch (Exception e) {
            return new JSONArray();
        }
    }

    static JSONObject cloudProvider(Context c) {
        JSONArray a = providers(c);
        for (int i = 0; i < a.length(); i++) if (a.optJSONObject(i).optBoolean("nuvem")) return a.optJSONObject(i);
        return null;
    }

    static String readAll(InputStream in) throws Exception {
        ByteArrayOutputStream bo = new ByteArrayOutputStream();
        byte[] buf = new byte[16384];
        int n;
        while ((n = in.read(buf)) > 0) bo.write(buf, 0, n);
        return bo.toString("UTF-8");
    }

    /** Valor por caminho "a.b.c" num JSON. */
    static Object at(JSONObject o, String path) {
        Object cur = o;
        for (String part : path.split("\\.")) {
            if (!(cur instanceof JSONObject)) return null;
            cur = ((JSONObject) cur).opt(part);
        }
        return cur;
    }

    /** Copia o modelo de corpo trocando {prompt}, {arquivo}, {tarefa}, {animacao}. */
    static Object fill(Object tpl, JSONObject vars) throws Exception {
        if (tpl instanceof String) {
            String s = (String) tpl;
            Iterator<String> it = vars.keys();
            while (it.hasNext()) {
                String k = it.next();
                s = s.replace("{" + k + "}", vars.optString(k));
            }
            return s;
        }
        if (tpl instanceof JSONObject) {
            JSONObject in = (JSONObject) tpl, out = new JSONObject();
            Iterator<String> it = in.keys();
            while (it.hasNext()) {
                String k = it.next();
                out.put(k, fill(in.get(k), vars));
            }
            return out;
        }
        if (tpl instanceof JSONArray) {
            JSONArray in = (JSONArray) tpl, out = new JSONArray();
            for (int i = 0; i < in.length(); i++) out.put(fill(in.get(i), vars));
            return out;
        }
        return tpl;
    }

    private static HttpURLConnection open(JSONObject prov, String key, String url, String method) throws Exception {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setRequestMethod(method);
        c.setConnectTimeout(20000);
        c.setReadTimeout(60000);
        c.setRequestProperty(prov.optString("cabecalhoChave", "Authorization"), prov.optString("prefixoChave", "Bearer ") + key);
        c.setRequestProperty("Content-Type", "application/json");
        return c;
    }

    interface Progress {
        void on(String msg);
    }

    /**
     * Executa uma operação paga (chame fora da thread da interface, DEPOIS da confirmação do usuário).
     * Retorna o caminho do .glb baixado em outDir.
     */
    static File run(Context ctx, JSONObject prov, String operation, JSONObject vars, File outDir, Progress progress) throws Exception {
        String key = key(ctx, prov.optString("id"));
        if (key.isEmpty()) throw new Exception("Falta a sua chave de " + prov.optString("nome") + " (Configurar nuvem).");
        JSONObject body = (JSONObject) fill(prov.getJSONObject("corpos").getJSONObject(operation), vars);
        String base = prov.optString("base");
        JSONObject criar = prov.getJSONObject("criar"), cons = prov.getJSONObject("consultar");
        HttpURLConnection c = open(prov, key, base + criar.optString("caminho"), criar.optString("metodo", "POST"));
        c.setDoOutput(true);
        try (OutputStream os = c.getOutputStream()) {
            os.write(body.toString().getBytes("UTF-8"));
        }
        int code = c.getResponseCode();
        String resp = readAll(code >= 400 ? c.getErrorStream() : c.getInputStream());
        if (code >= 400) throw new Exception("O provedor recusou (" + code + "): " + resp);
        Object id = at(new JSONObject(resp), prov.optString("idTarefa", "data.task_id"));
        if (id == null) throw new Exception("Resposta sem número da tarefa: " + resp);
        String fileUrl = null;
        for (int tries = 0; tries < 120 && fileUrl == null; tries++) {
            Thread.sleep(tries == 0 ? 3000 : 5000);
            HttpURLConnection q = open(prov, key, base + cons.optString("caminho").replace("{id}", id.toString()), cons.optString("metodo", "GET"));
            String r = readAll(q.getResponseCode() >= 400 ? q.getErrorStream() : q.getInputStream());
            JSONObject rj = new JSONObject(r);
            String status = String.valueOf(at(rj, cons.optString("status", "data.status")));
            JSONArray fails = cons.optJSONArray("falhou");
            if (fails != null) for (int i = 0; i < fails.length(); i++)
                if (fails.optString(i).equals(status)) throw new Exception("A geração na nuvem falhou (" + status + ").");
            if (status.equals(cons.optString("pronto", "success"))) {
                JSONArray paths = cons.optJSONArray("arquivo");
                for (int i = 0; paths != null && i < paths.length() && fileUrl == null; i++) {
                    Object u = at(rj, paths.optString(i));
                    if (u instanceof String && ((String) u).startsWith("http")) fileUrl = (String) u;
                }
                if (fileUrl == null) throw new Exception("Pronto, mas sem endereço do arquivo: " + r);
            } else if (progress != null) {
                progress.on("Na nuvem: " + status + "…");
            }
        }
        if (fileUrl == null) throw new Exception("Demorou demais; tente de novo mais tarde.");
        //noinspection ResultOfMethodCallIgnored
        outDir.mkdirs();
        File out = new File(outDir, "nuvem_" + System.currentTimeMillis() + ".glb");
        HttpURLConnection d = (HttpURLConnection) new URL(fileUrl).openConnection();
        try (InputStream in = d.getInputStream(); OutputStream os = new FileOutputStream(out)) {
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) os.write(buf, 0, n);
        }
        return out;
    }
}

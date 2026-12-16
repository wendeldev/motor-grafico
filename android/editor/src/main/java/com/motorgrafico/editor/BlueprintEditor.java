package com.motorgrafico.editor;

import android.app.Dialog;
import android.content.Context;
import android.graphics.Typeface;
import android.util.TypedValue;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.motorgrafico.runtime.NativeBridge;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Deque;
import java.util.List;

/**
 * Editor de um blueprint em tela cheia: a área dos blocos (BlueprintView) e, ao lado, as opções do bloco escolhido.
 * Cada mudança é conferida pelo núcleo (blueprintCheck): blocos com erro ficam com borda vermelha e a barra de baixo
 * diz o que falta. "↶" desfaz as últimas mudanças.
 */
public class BlueprintEditor implements BlueprintView.Listener {
    private final Context ctx;
    private final JSONObject project, bp;
    private final Runnable onClose;
    private Dialog dialog;
    private BlueprintView view;
    private LinearLayout side;
    private TextView status;
    private JSONArray problems = new JSONArray();
    private final Deque<String> undo = new ArrayDeque<>();
    private String lastSnapshot;

    public BlueprintEditor(Context ctx, JSONObject project, JSONObject bp, Runnable onClose) {
        this.ctx = ctx;
        this.project = project;
        this.bp = bp;
        this.onClose = onClose;
    }

    public void show() {
        dialog = new Dialog(ctx, android.R.style.Theme_DeviceDefault_NoActionBar);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        LinearLayout root = Ui.vbox(ctx);
        root.setBackgroundColor(Ui.BG);
        int p = Ui.dp(ctx, 6);

        LinearLayout top = Ui.hbox(ctx);
        top.setBackgroundColor(Ui.PANEL);
        top.setPadding(p, p, p, p);
        TextView t = new TextView(ctx);
        t.setText("🧩 " + bp.optString("name"));
        t.setTextColor(Ui.TEXT);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        top.addView(t, Ui.weight(1));
        Button add = Ui.button(ctx, "＋ Bloco", new Runnable() {
            @Override
            public void run() {
                float[] c = view.viewCenter();
                onAddAt(c[0], c[1]);
            }
        });
        Ui.setActive(add, true);
        top.addView(add);
        top.addView(Ui.button(ctx, "↶ Desfazer", new Runnable() {
            @Override
            public void run() {
                undoLast();
            }
        }));
        top.addView(Ui.button(ctx, "✔ Conferir", new Runnable() {
            @Override
            public void run() {
                showProblems();
            }
        }));
        top.addView(Ui.button(ctx, "🔧 Consertar", new Runnable() {
            @Override
            public void run() {
                repair();
            }
        }));
        top.addView(Ui.button(ctx, "❓", new Runnable() {
            @Override
            public void run() {
                Ui.explain(ctx, "Como usar os blocos",
                        "• ⚡ Eventos começam tudo (\"Quando a fase começar\", \"Quando A tocar em B\", botões...).\n"
                        + "• A linha branca ▶ é a ordem: ligue a saída ▶ de um bloco na entrada ▶ do próximo.\n"
                        + "• As bolinhas coloridas são dados: verde = número, vermelho = sim/não, rosa = texto, "
                        + "azul = objeto, cinza = qualquer (listas e variáveis locais; liga em todas). "
                        + "Ligue uma saída numa entrada da mesma cor.\n"
                        + "• Arraste de uma bolinha até outra para ligar. Puxe uma entrada já ligada para soltar. "
                        + "Segure o dedo numa bolinha para apagar as ligações dela.\n"
                        + "• Arraste o fundo para andar; use dois dedos para aproximar e afastar.\n"
                        + "• Segure o dedo num espaço vazio para colocar um bloco ali.\n"
                        + "• Toque num bloco para ver as opções dele ao lado (duplicar, apagar, valores).\n"
                        + "• Borda vermelha = erro; amarela = aviso. Toque em ✔ Conferir para ler.\n"
                        + "Os blocos usam os mesmos sistemas das regras: tudo o que uma regra faz, um bloco faz.");
            }
        }));
        top.addView(Ui.button(ctx, "Fechar", new Runnable() {
            @Override
            public void run() {
                dialog.dismiss();
            }
        }));
        root.addView(top);

        LinearLayout body = Ui.hbox(ctx);
        view = new BlueprintView(ctx);
        body.addView(view, new LinearLayout.LayoutParams(0, -1, 1));
        ScrollView ss = new ScrollView(ctx);
        ss.setBackgroundColor(Ui.PANEL);
        side = Ui.vbox(ctx);
        side.setPadding(Ui.dp(ctx, 10), p, Ui.dp(ctx, 10), Ui.dp(ctx, 120));
        ss.addView(side);
        body.addView(ss, new LinearLayout.LayoutParams(Ui.dp(ctx, 290), -1));
        root.addView(body, new LinearLayout.LayoutParams(-1, 0, 1));

        status = new TextView(ctx);
        status.setPadding(Ui.dp(ctx, 10), p, Ui.dp(ctx, 10), p);
        status.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        status.setBackgroundColor(Ui.PANEL);
        status.setOnClickListener(new android.view.View.OnClickListener() {
            @Override
            public void onClick(android.view.View v) {
                showProblems();
            }
        });
        root.addView(status);

        dialog.setContentView(root);
        dialog.setOnDismissListener(new android.content.DialogInterface.OnDismissListener() {
            @Override
            public void onDismiss(android.content.DialogInterface d) {
                if (onClose != null) onClose.run();
            }
        });
        dialog.show();
        if (dialog.getWindow() != null)
            dialog.getWindow().setLayout(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
        view.set(bp, this);
        lastSnapshot = bp.toString();
        check();
        buildSide();
        if (Ui.firstTime(ctx, "blueprint_tour"))
            Ui.explain(ctx, "Blueprint: lógica com blocos",
                    "Ligue blocos para dizer o que acontece no jogo, sem escrever código.\n\n"
                    + "Ex.: ⚡ Quando A tocar em B ▶ Mudar variável (pontos +1) ▶ Remover objeto (o outro).\n\n"
                    + "Toque em ❓ a qualquer momento para ver como ligar, mover e apagar.");
    }

    // ------------------------------------------------------------------ mudanças, desfazer e conferência
    private void snapshot() {
        if (lastSnapshot != null) {
            undo.push(lastSnapshot);
            while (undo.size() > 60) undo.removeLast();
        }
        lastSnapshot = bp.toString();
    }

    private void undoLast() {
        if (undo.isEmpty()) {
            Ui.toast(ctx, "Nada para desfazer.");
            return;
        }
        try {
            JSONObject old = new JSONObject(undo.pop());
            Proj.put(bp, "nodes", old.optJSONArray("nodes"));
            Proj.put(bp, "links", old.optJSONArray("links"));
        } catch (Exception ignored) {
        }
        lastSnapshot = bp.toString();
        view.setSelected(null);
        check();
        buildSide();
    }

    private void check() {
        JSONArray all = Proj.list(project, "blueprints");
        try {
            problems = new JSONArray(NativeBridge.blueprintCheck(bp.toString(), all.toString()));
        } catch (Throwable e) {
            problems = new JSONArray();
        }
        view.setProblems(problems);
        int errs = 0, warns = 0;
        for (int i = 0; i < problems.length(); i++)
            if ("erro".equals(problems.optJSONObject(i).optString("level"))) errs++; else warns++;
        if (errs == 0 && warns == 0) {
            status.setText("✔ Tudo certo: " + view.nodes().length() + " blocos, " + view.links().length() + " ligações.");
            status.setTextColor(0xFF8FE08F);
        } else {
            String first = problems.optJSONObject(0).optString("message");
            status.setText((errs > 0 ? "⛔ " + errs + " erro(s)" : "") + (errs > 0 && warns > 0 ? ", " : "")
                    + (warns > 0 ? "⚠ " + warns + " aviso(s)" : "") + " — " + first + "  (toque para ver)");
            status.setTextColor(errs > 0 ? 0xFFFF7A7A : 0xFFE0C060);
        }
    }

    /** O núcleo conserta o que dá (ligações quebradas, blocos desconhecidos, círculos...) e diz o que fez. */
    private void repair() {
        try {
            JSONObject r = new JSONObject(NativeBridge.blueprintRepair(bp.toString()));
            JSONArray fixes = r.optJSONArray("fixes");
            if (fixes == null || fixes.length() == 0) {
                Ui.explain(ctx, "Consertar", problems.length() == 0 ? "Nada para consertar."
                        : "Não achei nada que dê para consertar sozinho. Toque em ✔ Conferir para ver o que falta escolher.");
                return;
            }
            JSONObject fixed = r.optJSONObject("blueprint");
            Proj.put(bp, "nodes", fixed.optJSONArray("nodes"));
            Proj.put(bp, "links", fixed.optJSONArray("links"));
            view.setSelected(null);
            onChanged();
            buildSide();
            StringBuilder sb = new StringBuilder();
            for (int i = 0; i < fixes.length(); i++) sb.append("• ").append(fixes.optString(i)).append('\n');
            Ui.explain(ctx, "Consertado", sb.toString() + "\n(↶ Desfazer volta como estava.)");
        } catch (Exception e) {
            Ui.error(ctx, "Não deu para consertar: " + e.getMessage());
        }
    }

    private void showProblems() {
        if (problems.length() == 0) {
            Ui.explain(ctx, "Conferir", "Nenhum problema encontrado. Toque em ▶ Jogar para testar.");
            return;
        }
        final List<String> labels = new ArrayList<>();
        for (int i = 0; i < problems.length(); i++) {
            JSONObject e = problems.optJSONObject(i);
            labels.add(("erro".equals(e.optString("level")) ? "⛔ " : "⚠ ") + e.optString("message"));
        }
        Ui.pick(ctx, "Toque para ir ao bloco", labels, null, new Ui.Callback<Integer>() {
            @Override
            public void on(Integer i) {
                String node = problems.optJSONObject(i).optString("node");
                if (node.isEmpty()) return;
                view.setSelected(node);
                view.focus(node);
                buildSide();
            }
        });
    }

    @Override
    public void onChanged() {
        snapshot();
        check();
    }

    @Override
    public void onSelect(String nodeId) {
        buildSide();
    }

    // ------------------------------------------------------------------ colocar blocos
    @Override
    public void onAddAt(final float wx, final float wy) {
        JSONObject cat = BlueprintView.catalog();
        final JSONArray cats = cat.optJSONArray("categories");
        final JSONArray nodes = cat.optJSONArray("nodes");
        if (cats == null || nodes == null) return;
        List<String> labels = new ArrayList<>();
        for (int i = 0; i < cats.length(); i++)
            labels.add(cats.optJSONObject(i).optString("icon") + "  " + cats.optJSONObject(i).optString("label"));
        Ui.pick(ctx, "Que tipo de bloco?", labels, null, new Ui.Callback<Integer>() {
            @Override
            public void on(Integer ci) {
                final String catId = cats.optJSONObject(ci).optString("id");
                final List<String> types = new ArrayList<>();
                List<String> names = new ArrayList<>();
                for (int i = 0; i < nodes.length(); i++) {
                    JSONObject d = nodes.optJSONObject(i);
                    if (!d.optString("category").equals(catId)) continue;
                    types.add(d.optString("type"));
                    names.add(d.optString("label"));
                }
                Ui.pick(ctx, cats.optJSONObject(ci).optString("label"), names, null, new Ui.Callback<Integer>() {
                    @Override
                    public void on(Integer k) {
                        addNode(types.get(k), wx, wy);
                    }
                });
            }
        });
    }

    private String newId() {
        int k = view.nodes().length() + 1;
        while (view.node("n" + k) != null) k++;
        return "n" + k;
    }

    private void addNode(String type, float wx, float wy) {
        JSONObject d = BlueprintView.def(type);
        if (d == null) return;
        JSONObject n = new JSONObject();
        String id = newId();
        Proj.put(n, "id", id);
        Proj.put(n, "type", type);
        Proj.put(n, "x", Math.round(wx));
        Proj.put(n, "y", Math.round(wy));
        JSONObject params = new JSONObject();
        JSONArray ps = d.optJSONArray("params");
        for (int i = 0; ps != null && i < ps.length(); i++) Proj.put(params, ps.optJSONObject(i).optString("name"), ps.optJSONObject(i).opt("default"));
        Proj.put(n, "params", params);
        view.nodes().put(n);
        view.setSelected(id);
        onChanged();
        buildSide();
    }

    // ------------------------------------------------------------------ painel do bloco escolhido
    private void buildSide() {
        side.removeAllViews();
        final String id = view.selected();
        final JSONObject n = id == null ? null : view.node(id);
        if (n == null) {
            side.addView(Ui.header(ctx, "Nenhum bloco escolhido"));
            side.addView(Ui.hint(ctx, "Toque num bloco para ver e mudar as opções dele.\n\n"
                    + "Segure o dedo num espaço vazio para colocar um bloco ali, ou use ＋ Bloco.\n\n"
                    + "Dois dedos: aproximar e afastar."));
            side.addView(Ui.divider(ctx));
            side.addView(Ui.label(ctx, "Cores das bolinhas:"));
            side.addView(Ui.hint(ctx, "▶ branca = ordem de execução\n🟢 número   🔴 sim/não\n🟣 texto   🔵 objeto"));
            return;
        }
        JSONObject d = BlueprintView.def(n.optString("type"));
        if (d == null) {
            side.addView(Ui.hint(ctx, "Bloco desconhecido: " + n.optString("type")));
        } else {
            side.addView(Ui.header(ctx, BlueprintView.categoryIcon(d.optString("category")) + " " + d.optString("label")));
            for (int i = 0; i < problems.length(); i++) {
                JSONObject e = problems.optJSONObject(i);
                if (!e.optString("node").equals(id)) continue;
                TextView tv = Ui.label(ctx, ("erro".equals(e.optString("level")) ? "⛔ " : "⚠ ") + e.optString("message"));
                tv.setTextColor("erro".equals(e.optString("level")) ? 0xFFFF7A7A : 0xFFE0C060);
                side.addView(tv);
            }
            JSONObject params = n.optJSONObject("params");
            if (params == null) {
                params = new JSONObject();
                Proj.put(n, "params", params);
            }
            Proj.buildParamsForm(ctx, side, project, d, params, new Runnable() {
                @Override
                public void run() {
                    onChanged();
                    view.invalidate();
                }
            });
            if (d.optJSONArray("params") != null && d.optJSONArray("params").length() > 0)
                side.addView(Ui.hint(ctx, "Uma entrada ligada a outro bloco usa o valor que chega pela ligação."));
        }
        side.addView(Ui.divider(ctx));
        side.addView(Ui.button(ctx, "📋 Duplicar", new Runnable() {
            @Override
            public void run() {
                JSONObject c = Proj.copy(n);
                String nid = newId();
                Proj.put(c, "id", nid);
                Proj.put(c, "x", n.optDouble("x") + 30);
                Proj.put(c, "y", n.optDouble("y") + 30);
                view.nodes().put(c);
                view.setSelected(nid);
                onChanged();
                buildSide();
            }
        }));
        side.addView(Ui.button(ctx, "✂ Soltar todas as ligações", new Runnable() {
            @Override
            public void run() {
                removeLinksOf(id);
                onChanged();
                view.invalidate();
            }
        }));
        Button del = Ui.button(ctx, "🗑 Apagar bloco", new Runnable() {
            @Override
            public void run() {
                removeLinksOf(id);
                JSONArray a = view.nodes();
                for (int i = a.length() - 1; i >= 0; i--) if (a.optJSONObject(i).optString("id").equals(id)) Proj.removeAt(a, i);
                view.setSelected(null);
                onChanged();
                buildSide();
            }
        });
        del.setTextColor(0xFFFF6B6B);
        side.addView(del);
    }

    private void removeLinksOf(String id) {
        JSONArray l = view.links();
        for (int i = l.length() - 1; i >= 0; i--) {
            JSONObject k = l.optJSONObject(i);
            if (k.optString("from").equals(id) || k.optString("to").equals(id)) Proj.removeAt(l, i);
        }
    }
}

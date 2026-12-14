package com.motorgrafico.editor;

import android.graphics.Typeface;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/**
 * Scripts opcionais em Lua, para quem quer ir além das regras prontas. Um script define funções que as regras
 * chamam (ação "Rodar script", condição "Script diz que sim") e, se quiser, inicio() e quadro(dt).
 */
public class ScriptsDialog extends EditDialog {
    static final String EXAMPLE = "-- Chamada pela regra: ação \"Rodar script\" com a função abrir_bau.\n"
            + "-- eu = o próprio objeto, outro = o outro (números; nil se não houver).\n"
            + "function abrir_bau(eu, outro)\n"
            + "  local x, y = jogo.posicao(eu)          -- em tiles\n"
            + "  for i = 1, 3 do jogo.criar(\"Moeda\", x + i, y - 1) end\n"
            + "  jogo.somar(\"item:moeda\", 5)\n"
            + "  jogo.mensagem(\"Baú aberto! Moedas: \" .. jogo.var(\"item:moeda\"), 2)\n"
            + "  jogo.acao({type = \"cameraShake\", intensity = 4, seconds = 0.2})\n"
            + "  jogo.remover(eu)\n"
            + "end\n\n"
            + "-- Condição \"Script diz que sim\" com a função tem_chave.\n"
            + "function tem_chave(eu, outro)\n"
            + "  return jogo.var(\"item:chave\") >= 1\n"
            + "end\n\n"
            + "-- Opcionais: quando a fase começa e a cada passo (dt = segundos).\n"
            + "function inicio()\n"
            + "end\n\n"
            + "function quadro(dt)\n"
            + "end\n";

    static final String API = "jogo.var(nome) / jogo.definir(nome, v) / jogo.somar(nome, v) — variáveis: nome simples = "
            + "global, item:moeda, quest:id\n"
            + "jogo.mensagem(texto, segundos)\n"
            + "jogo.acao({type = \"...\", ...}) — qualquer ação das regras (ex.: playSound, damage, goToScene)\n"
            + "jogo.jogador() / jogo.objetos(\"Tipo\") / jogo.tipo(obj)\n"
            + "jogo.posicao(obj) → x, y, altura / jogo.mover(obj, x, y) — em tiles\n"
            + "jogo.velocidade(obj, vx, vy) — tiles por segundo\n"
            + "jogo.varobj(obj, nome [, valor]) / jogo.vida(obj [, valor])\n"
            + "jogo.criar(\"Tipo\", x, y) → obj / jogo.remover(obj) / jogo.distancia(a, b)\n"
            + "jogo.tempo() / jogo.botao(\"jump\") / print(...)\n"
            + "jogo.sinal(\"nome\") / jogo.grupo(obj, \"inimigos\") / jogo.doGrupo(\"inimigos\") → lista\n"
            + "jogo.raio(obj, dx, dy, alcance, \"wall\") → acertou, obj, distância\n"
            + "jogo.texto(\"nome\", \"valor\") / jogo.linhaDoTempo(\"nome\", obj) / jogo.efeito(obj, \"flash\", s)\n"
            + "jogo.marca(x, y, tamanho, \"#cor\", s) / jogo.girar(obj, graus) / jogo.prender(filho, pai)\n"
            + "Sem arquivos nem internet; laço infinito vira erro (o jogo não trava).";

    public ScriptsDialog(EditorActivity act) {
        super(act, "Scripts (Lua)");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "scripts");
    }

    @Override
    protected String itemLabel(JSONObject s, int i) {
        return s.optString("name");
    }

    @Override
    protected String emptyHint() {
        return "Opcional: as regras prontas resolvem quase tudo. Use scripts para lógica que ficaria complicada em "
                + "regras (contas, laços, listas). As regras chamam as funções pela ação \"Rodar script\" e pela "
                + "condição \"Script diz que sim\".";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Novo script", new Runnable() {
            @Override
            public void run() {
                JSONObject s = new JSONObject();
                Proj.put(s, "id", Proj.nextId(project, "scr"));
                Proj.put(s, "name", "script" + (items().length() + 1));
                Proj.put(s, "code", items().length() == 0 ? EXAMPLE : "function minha_funcao(eu, outro)\n\nend\n");
                items().put(s);
                select(items().length() - 1);
            }
        }));
    }

    @Override
    protected void buildDetail(final JSONObject s, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", s.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "name", v);
                refreshLabels();
            }
        }));
        final TextView status = Ui.hint(ctx, "");
        final EditText code = new EditText(ctx);
        code.setText(s.optString("code"));
        code.setTypeface(Typeface.MONOSPACE);
        code.setTextSize(14);
        code.setTextColor(Ui.TEXT);
        code.setBackgroundColor(0xFF15161A);
        code.setGravity(Gravity.TOP | Gravity.START);
        code.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        code.setHorizontallyScrolling(false);
        code.setMinLines(16);
        int p = Ui.dp(ctx, 8);
        code.setPadding(p, p, p, p);
        code.addTextChangedListener(new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence c, int a, int b, int d) {}

            @Override
            public void onTextChanged(CharSequence c, int a, int b, int d) {}

            @Override
            public void afterTextChanged(Editable e) {
                Proj.put(s, "code", e.toString());
            }
        });
        into.addView(code, new LinearLayout.LayoutParams(-1, -2));
        LinearLayout row = Ui.hbox(ctx);
        row.addView(Ui.button(ctx, "Verificar", new Runnable() {
            @Override
            public void run() {
                try {
                    JSONObject r = act.cmd(new JSONObject().put("cmd", "scriptCheck").put("code", code.getText().toString())
                            .put("name", s.optString("name")));
                    String e = r.optString("error");
                    status.setText(e.isEmpty() ? "✔ Sem erros de escrita." : "✖ " + e);
                    status.setTextColor(e.isEmpty() ? 0xFF9BE59B : 0xFFFF7A7A);
                } catch (JSONException ignored) {
                }
            }
        }), Ui.weight(1));
        row.addView(Ui.button(ctx, "Inserir exemplo", new Runnable() {
            @Override
            public void run() {
                code.append("\n" + EXAMPLE);
            }
        }), Ui.weight(1));
        into.addView(row);
        into.addView(status);
        into.addView(Ui.header(ctx, "O que o script pode usar"));
        TextView api = Ui.hint(ctx, API);
        api.setTypeface(Typeface.MONOSPACE);
        into.addView(api);
        into.addView(Ui.hint(ctx, "Erros ao jogar aparecem em vermelho no canto da tela."));
        addDeleteButton(into, "script");
    }
}

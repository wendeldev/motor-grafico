package com.motorgrafico.editor;

import android.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.CompoundButton;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.Toast;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Componentes de interface pensados para toque: botões grandes, campos numéricos com
 * botões − e + (não precisa de teclado), listas de escolha.
 */
public final class Ui {
    private Ui() {}

    public static final int BG = 0xFF1E1F24;
    public static final int PANEL = 0xFF2A2C33;
    public static final int ACCENT = 0xFF4C8DFF;
    public static final int TEXT = 0xFFE8E8EC;
    public static final int MUTED = 0xFF9A9CA6;

    public interface Callback<T> {
        void on(T value);
    }

    public static int dp(Context c, float v) {
        return (int) (v * c.getResources().getDisplayMetrics().density + 0.5f);
    }

    public static LinearLayout vbox(Context c) {
        LinearLayout l = new LinearLayout(c);
        l.setOrientation(LinearLayout.VERTICAL);
        return l;
    }

    public static LinearLayout hbox(Context c) {
        LinearLayout l = new LinearLayout(c);
        l.setOrientation(LinearLayout.HORIZONTAL);
        l.setGravity(Gravity.CENTER_VERTICAL);
        return l;
    }

    public static LinearLayout.LayoutParams weight(float w) {
        return new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, w);
    }

    public static TextView label(Context c, String text) {
        TextView t = new TextView(c);
        t.setText(text);
        t.setTextColor(TEXT);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        t.setPadding(dp(c, 4), dp(c, 6), dp(c, 4), dp(c, 2));
        return t;
    }

    public static TextView hint(Context c, String text) {
        TextView t = label(c, text);
        t.setTextColor(MUTED);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        return t;
    }

    public static TextView header(Context c, String text) {
        TextView t = label(c, text);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 17);
        t.setPadding(dp(c, 4), dp(c, 14), dp(c, 4), dp(c, 4));
        return t;
    }

    public static Button button(Context c, String text, final Runnable onClick) {
        Button b = new Button(c);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        b.setMinHeight(dp(c, 48));
        b.setMinimumHeight(dp(c, 48));
        b.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                onClick.run();
            }
        });
        return b;
    }

    /** Botão de ferramenta que pode ficar "selecionado". */
    public static Button toolButton(Context c, String text, Runnable onClick) {
        Button b = button(c, text, onClick);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        return b;
    }

    public static void setActive(View v, boolean active) {
        GradientDrawable d = new GradientDrawable();
        d.setCornerRadius(dp(v.getContext(), 8));
        d.setColor(active ? ACCENT : 0xFF3A3D46);
        v.setBackground(d);
        if (v instanceof TextView) ((TextView) v).setTextColor(Color.WHITE);
    }

    public static View divider(Context c) {
        View v = new View(c);
        v.setBackgroundColor(0xFF3A3D46);
        v.setLayoutParams(new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(c, 1)));
        return v;
    }

    public static String fmt(double v) {
        if (v == Math.rint(v) && Math.abs(v) < 1e9) return String.valueOf((long) v);
        return String.format(Locale.US, "%.3f", v).replaceAll("0+$", "").replaceAll("\\.$", "");
    }

    /** Campo numérico com − e +. Também aceita digitação pelo teclado virtual. */
    public static View stepper(Context c, String text, double value, final double min, final double max,
                               final double step, final Callback<Double> onChange) {
        LinearLayout row = hbox(c);
        TextView l = label(c, text);
        row.addView(l, weight(1));
        final EditText e = new EditText(c);
        e.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL | InputType.TYPE_NUMBER_FLAG_SIGNED);
        e.setText(fmt(value));
        e.setTextColor(TEXT);
        e.setGravity(Gravity.CENTER);
        e.setSelectAllOnFocus(true);
        e.setMinWidth(dp(c, 72));
        final double[] cur = {value};
        final boolean[] silent = {false};
        Button minus = button(c, "−", new Runnable() {
            @Override
            public void run() {
                cur[0] = Math.max(min, round(cur[0] - step));
                silent[0] = true;
                e.setText(fmt(cur[0]));
                silent[0] = false;
                onChange.on(cur[0]);
            }
        });
        Button plus = button(c, "+", new Runnable() {
            @Override
            public void run() {
                cur[0] = Math.min(max, round(cur[0] + step));
                silent[0] = true;
                e.setText(fmt(cur[0]));
                silent[0] = false;
                onChange.on(cur[0]);
            }
        });
        e.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int d) {}
            @Override public void onTextChanged(CharSequence s, int a, int b, int d) {}
            @Override
            public void afterTextChanged(Editable s) {
                if (silent[0]) return;
                try {
                    double v = Double.parseDouble(s.toString().replace(',', '.'));
                    v = Math.max(min, Math.min(max, v));
                    cur[0] = v;
                    onChange.on(v);
                } catch (NumberFormatException ignored) {
                }
            }
        });
        row.addView(minus, new LinearLayout.LayoutParams(dp(c, 52), dp(c, 48)));
        row.addView(e);
        row.addView(plus, new LinearLayout.LayoutParams(dp(c, 52), dp(c, 48)));
        return row;
    }

    private static double round(double v) {
        return Math.round(v * 1000.0) / 1000.0;
    }

    public static View textField(Context c, String text, String value, final Callback<String> onChange) {
        LinearLayout row = hbox(c);
        row.addView(label(c, text), weight(1));
        EditText e = new EditText(c);
        e.setText(value);
        e.setTextColor(TEXT);
        e.setSingleLine(true);
        e.setMinWidth(dp(c, 180));
        e.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int d) {}
            @Override public void onTextChanged(CharSequence s, int a, int b, int d) {}
            @Override
            public void afterTextChanged(Editable s) {
                onChange.on(s.toString());
            }
        });
        row.addView(e, weight(1.4f));
        return row;
    }

    public static CheckBox check(Context c, String text, boolean value, final Callback<Boolean> onChange) {
        CheckBox b = new CheckBox(c);
        b.setText(text);
        b.setTextColor(TEXT);
        b.setChecked(value);
        b.setMinHeight(dp(c, 44));
        b.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
            @Override
            public void onCheckedChanged(CompoundButton v, boolean checked) {
                onChange.on(checked);
            }
        });
        return b;
    }

    /** Lista suspensa. values[i] é o valor salvo, labels[i] o texto mostrado. */
    public static View choice(Context c, String text, final List<String> values, List<String> labels, String current,
                              final Callback<String> onChange) {
        LinearLayout row = hbox(c);
        row.addView(label(c, text), weight(1));
        Spinner sp = new Spinner(c);
        ArrayAdapter<String> ad = new ArrayAdapter<>(c, android.R.layout.simple_spinner_item, labels);
        ad.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        sp.setAdapter(ad);
        int idx = values.indexOf(current);
        if (idx >= 0) sp.setSelection(idx);
        final boolean[] first = {true};
        sp.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                if (first[0]) {
                    first[0] = false;
                    return;
                }
                onChange.on(values.get(position));
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {}
        });
        sp.setMinimumHeight(dp(c, 48));
        row.addView(sp, weight(1.4f));
        return row;
    }

    /** Diálogo com lista de opções; itens com enabled=false aparecem mas não podem ser escolhidos. */
    public static void pick(Context c, String title, final List<String> labels, final boolean[] enabled,
                            final Callback<Integer> onPick) {
        AlertDialog.Builder b = new AlertDialog.Builder(c);
        b.setTitle(title);
        ArrayAdapter<String> ad = new ArrayAdapter<String>(c, android.R.layout.simple_list_item_1, labels) {
            @Override
            public boolean isEnabled(int position) {
                return enabled == null || enabled[position];
            }

            @Override
            public View getView(int position, View convertView, ViewGroup parent) {
                View v = super.getView(position, convertView, parent);
                v.setAlpha(isEnabled(position) ? 1f : 0.4f);
                return v;
            }
        };
        b.setAdapter(ad, new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface d, int which) {
                onPick.on(which);
            }
        });
        b.setNegativeButton("Cancelar", null);
        b.show();
    }

    public static void prompt(Context c, String title, String initial, final Callback<String> onOk) {
        final EditText e = new EditText(c);
        e.setText(initial);
        e.setSingleLine(true);
        e.setSelectAllOnFocus(true);
        new AlertDialog.Builder(c)
                .setTitle(title)
                .setView(e)
                .setPositiveButton("OK", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int w) {
                        onOk.on(e.getText().toString().trim());
                    }
                })
                .setNegativeButton("Cancelar", null)
                .show();
    }

    public static void confirm(Context c, String title, String message, final Runnable onYes) {
        new AlertDialog.Builder(c)
                .setTitle(title)
                .setMessage(message)
                .setPositiveButton("Sim", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int w) {
                        onYes.run();
                    }
                })
                .setNegativeButton("Não", null)
                .show();
    }

    // ------------------------------------------------------------------ preferências do editor

    private static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences("editor", Context.MODE_PRIVATE);
    }

    /**
     * Modo simples (padrão para quem acabou de instalar): esconde ferramentas e menus avançados (RPG, poderes,
     * scripts, caminhos, relevo, caixas de colisão...). Tudo continua funcionando; só não aparece.
     */
    public static boolean simpleMode(Context c) {
        return prefs(c).getBoolean("modoSimples", true);
    }

    public static void setSimpleMode(Context c, boolean v) {
        prefs(c).edit().putBoolean("modoSimples", v).apply();
    }

    /** Marca de "já viu" (tour guiado, dicas): true só na primeira vez que é perguntado. */
    public static boolean firstTime(Context c, String key) {
        SharedPreferences p = prefs(c);
        if (p.getBoolean("visto_" + key, false)) return false;
        p.edit().putBoolean("visto_" + key, true).apply();
        return true;
    }

    public static void resetFirstTime(Context c, String key) {
        prefs(c).edit().remove("visto_" + key).apply();
    }

    // ------------------------------------------------------------------ menus explicados

    /** Item de menu com ícone, título e uma linha explicando para que serve. */
    public static final class MenuItem {
        public final String icon, title, description;
        public final Runnable action;
        public boolean advanced;

        public MenuItem(String icon, String title, String description, Runnable action) {
            this.icon = icon;
            this.title = title;
            this.description = description;
            this.action = action;
        }

        /** Só aparece fora do modo simples. */
        public MenuItem advanced() {
            advanced = true;
            return this;
        }
    }

    /** Fundo arredondado (cartões e botões grandes). */
    public static GradientDrawable rounded(Context c, int color, float radiusDp) {
        GradientDrawable d = new GradientDrawable();
        d.setCornerRadius(dp(c, radiusDp));
        d.setColor(color);
        return d;
    }

    /** Linha de cartão: ícone grande, título em negrito e explicação. */
    public static LinearLayout card(Context c, String icon, String title, String description) {
        LinearLayout row = hbox(c);
        row.setBackground(rounded(c, 0xFF353841, 12));
        int p = dp(c, 12);
        row.setPadding(p, p, p, p);
        row.setMinimumHeight(dp(c, 64));
        TextView ic = new TextView(c);
        ic.setText(icon);
        ic.setTextSize(TypedValue.COMPLEX_UNIT_SP, 28);
        ic.setGravity(Gravity.CENTER);
        row.addView(ic, new LinearLayout.LayoutParams(dp(c, 52), ViewGroup.LayoutParams.WRAP_CONTENT));
        LinearLayout texts = vbox(c);
        TextView t = label(c, title);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        t.setPadding(dp(c, 6), 0, dp(c, 4), 0);
        texts.addView(t);
        if (description != null && !description.isEmpty()) {
            TextView d = hint(c, description);
            d.setPadding(dp(c, 6), dp(c, 2), dp(c, 4), 0);
            texts.addView(d);
        }
        row.addView(texts, weight(1));
        return row;
    }

    /**
     * Menu em janela: cada opção é um cartão com ícone, título e explicação. No modo simples, os itens marcados
     * como avançados não aparecem.
     */
    public static AlertDialog menu(final Context c, String title, String subtitle, List<MenuItem> items) {
        final AlertDialog[] dlg = new AlertDialog[1];
        LinearLayout box = vbox(c);
        int p = dp(c, 12);
        box.setPadding(p, dp(c, 4), p, p);
        if (subtitle != null && !subtitle.isEmpty()) box.addView(hint(c, subtitle));
        boolean simple = simpleMode(c);
        List<MenuItem> shown = new ArrayList<>();
        for (MenuItem it : items) if (!(simple && it.advanced)) shown.add(it);
        for (final MenuItem it : shown) {
            LinearLayout row = card(c, it.icon, it.title, it.description);
            row.setClickable(true);
            row.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    if (dlg[0] != null) dlg[0].dismiss();
                    it.action.run();
                }
            });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.topMargin = dp(c, 8);
            box.addView(row, lp);
        }
        if (simple && shown.size() < items.size())
            box.addView(hint(c, "Algumas opções avançadas estão escondidas (modo simples). Para ver todas: ❓ Ajuda → "
                    + "Mostrar opções avançadas."));
        ScrollView sv = new ScrollView(c);
        sv.addView(box);
        dlg[0] = new AlertDialog.Builder(c).setTitle(title).setView(sv).setNegativeButton("Fechar", null).show();
        return dlg[0];
    }

    /** Janela de explicação (texto com quebras de linha), com um botão OK. */
    public static void explain(Context c, String title, String text) {
        TextView t = label(c, text);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        t.setLineSpacing(0, 1.15f);
        int p = dp(c, 20);
        t.setPadding(p, dp(c, 8), p, dp(c, 8));
        ScrollView sv = new ScrollView(c);
        sv.addView(t);
        new AlertDialog.Builder(c).setTitle(title).setView(sv).setPositiveButton("Entendi", null).show();
    }

    public static void toast(Context c, String msg) {
        Toast.makeText(c, msg, Toast.LENGTH_SHORT).show();
    }

    public static void error(Context c, String msg) {
        new AlertDialog.Builder(c).setTitle("Erro").setMessage(msg).setPositiveButton("OK", null).show();
    }
}

package com.motorgrafico.runtime;

import android.graphics.Color;
import android.graphics.Typeface;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.style.ForegroundColorSpan;
import android.text.style.RelativeSizeSpan;
import android.text.style.StyleSpan;
import android.text.style.UnderlineSpan;

import java.util.ArrayDeque;
import java.util.Deque;

/**
 * Texto rico (como o BBCode da Godot): [b]negrito[/b], [i]itálico[/i], [u]sublinhado[/u],
 * [cor=#ff4040]vermelho[/cor] (também [color=...]), [tam=1.5]maior[/tam] (também [size=...]).
 * Marcas erradas ficam como texto. Usado em telas de interface e diálogos.
 */
public final class RichText {
    private RichText() {}

    private static final class Open {
        final String tag, arg;
        final int start;

        Open(String tag, String arg, int start) {
            this.tag = tag;
            this.arg = arg;
            this.start = start;
        }
    }

    public static CharSequence parse(String s) {
        if (s == null || s.indexOf('[') < 0) return s == null ? "" : s;
        SpannableStringBuilder out = new SpannableStringBuilder();
        Deque<Open> stack = new ArrayDeque<>();
        int i = 0;
        while (i < s.length()) {
            char ch = s.charAt(i);
            int close = ch == '[' ? s.indexOf(']', i) : -1;
            if (close < 0 || close - i > 24) {
                out.append(ch);
                i++;
                continue;
            }
            String inner = s.substring(i + 1, close).trim();
            boolean end = inner.startsWith("/");
            String name = (end ? inner.substring(1) : inner).toLowerCase(java.util.Locale.ROOT);
            String arg = "";
            int eq = name.indexOf('=');
            if (eq >= 0) {
                arg = inner.substring(inner.indexOf('=') + 1).trim();
                name = name.substring(0, eq).trim();
            }
            name = name.equals("color") ? "cor" : name.equals("size") ? "tam" : name;
            boolean known = name.equals("b") || name.equals("i") || name.equals("u") || name.equals("cor") || name.equals("tam");
            if (!known) {
                out.append(ch);
                i++;
                continue;
            }
            if (!end) {
                stack.push(new Open(name, arg, out.length()));
            } else {
                // Fecha a marca aberta mais recente com esse nome.
                Open o = null;
                for (Open x : stack) if (x.tag.equals(name)) { o = x; break; }
                if (o != null) {
                    stack.remove(o);
                    apply(out, o, out.length());
                }
            }
            i = close + 1;
        }
        while (!stack.isEmpty()) apply(out, stack.pop(), out.length());   // sem fechar: vai até o fim
        return out;
    }

    private static void apply(SpannableStringBuilder sb, Open o, int end) {
        if (end <= o.start) return;
        Object span = null;
        switch (o.tag) {
            case "b": span = new StyleSpan(Typeface.BOLD); break;
            case "i": span = new StyleSpan(Typeface.ITALIC); break;
            case "u": span = new UnderlineSpan(); break;
            case "cor":
                try {
                    span = new ForegroundColorSpan(Color.parseColor(o.arg));
                } catch (Exception ignored) {
                }
                break;
            case "tam":
                try {
                    span = new RelativeSizeSpan(Math.max(0.3f, Math.min(4f, Float.parseFloat(o.arg))));
                } catch (Exception ignored) {
                }
                break;
            default:
                break;
        }
        if (span != null) sb.setSpan(span, o.start, end, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
    }
}

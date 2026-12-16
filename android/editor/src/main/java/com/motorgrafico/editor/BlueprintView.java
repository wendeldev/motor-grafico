package com.motorgrafico.editor;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

import com.motorgrafico.runtime.NativeBridge;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

/**
 * Área dos blocos do Blueprint, feita para o dedo:
 * - arrastar um bloco muda ele de lugar; arrastar o fundo com um dedo anda pela área; pinça aproxima/afasta;
 * - arrastar de uma bolinha (pino) até outra liga as duas; arrastar uma entrada já ligada solta a ligação
 *   (e dá para levá-la a outro pino); segurar o dedo numa bolinha apaga as ligações dela;
 * - tocar num bloco escolhe ele (o painel ao lado mostra as opções); segurar o dedo no fundo coloca um bloco ali.
 * As posições ficam no próprio bloco ("x", "y", em dp na escala 1).
 */
public class BlueprintView extends View {
    public interface Listener {
        void onSelect(String nodeId);
        void onAddAt(float wx, float wy);
        void onChanged();
    }

    // ------------------------------------------------------------------ definições dos blocos (do núcleo)
    private static JSONObject catalog;
    private static final Map<String, JSONObject> defs = new HashMap<>();
    private static final Map<String, String> catIcon = new HashMap<>(), catLabel = new HashMap<>();

    public static synchronized JSONObject catalog() {
        if (catalog == null) {
            try {
                catalog = new JSONObject(NativeBridge.blueprintCatalog());
            } catch (Exception e) {
                catalog = new JSONObject();
            }
            JSONArray n = catalog.optJSONArray("nodes");
            for (int i = 0; n != null && i < n.length(); i++) defs.put(n.optJSONObject(i).optString("type"), n.optJSONObject(i));
            JSONArray c = catalog.optJSONArray("categories");
            for (int i = 0; c != null && i < c.length(); i++) {
                catIcon.put(c.optJSONObject(i).optString("id"), c.optJSONObject(i).optString("icon"));
                catLabel.put(c.optJSONObject(i).optString("id"), c.optJSONObject(i).optString("label"));
            }
        }
        return catalog;
    }

    public static JSONObject def(String type) {
        catalog();
        return defs.get(type);
    }

    public static String categoryIcon(String id) {
        catalog();
        String s = catIcon.get(id);
        return s == null ? "" : s;
    }

    static int categoryColor(String cat) {
        switch (cat) {
            case "eventos": return 0xFFB03A3A;
            case "funcoes": return 0xFF8A3AB0;
            case "fluxo": return 0xFF5A5F6E;
            case "variaveis": return 0xFF2F8F5B;
            case "matematica": return 0xFF3F7F3F;
            case "objetos": return 0xFF2F6FA8;
            case "ia": return 0xFF8F5A2F;
            case "condicoes": case "colisao": return 0xFF7A6A20;
            default: return 0xFF345C9C;   // ações
        }
    }

    static int pinColor(String type) {
        switch (type) {
            case "exec": return 0xFFFFFFFF;
            case "number": return 0xFF7CD67C;
            case "bool": return 0xFFE0605A;
            case "text": return 0xFFE07AD0;
            case "object": return 0xFF5AA9E6;
            case "any": return 0xFFC8C8C8;   // qualquer (listas e variáveis locais)
            default: return 0xFFAAAAAA;
        }
    }

    /** Mesma regra do núcleo (Blueprint.cpp typeCompatible). */
    static boolean compatible(String from, String to) {
        if (from.equals(to)) return true;
        if (from.equals("exec") || to.equals("exec")) return false;
        if (from.equals("any") || to.equals("any")) return true;
        if (from.equals("object") || to.equals("object")) return false;
        if (to.equals("text")) return true;
        return (from.equals("number") && to.equals("bool")) || (from.equals("bool") && to.equals("number"));
    }

    // ------------------------------------------------------------------ estado
    private JSONObject bp = new JSONObject();
    private String selected;
    private Listener listener;
    private final Set<String> errorNodes = new HashSet<>(), warnNodes = new HashSet<>();
    private final float dp;
    private float zoom = 1, panX, panY;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint title = new Paint(Paint.ANTI_ALIAS_FLAG), small = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint wire = new Paint(Paint.ANTI_ALIAS_FLAG), grid = new Paint();

    static final float NODE_W = 200, HEAD = 28, ROW = 24;

    // Gesto atual.
    private static final int NONE = 0, PAN = 1, MOVE = 2, WIRE = 3, PINCH = 4;
    private int mode = NONE;
    private String dragNode;
    private float downX, downY, lastX, lastY, nodeOx, nodeOy;
    private boolean moved;
    private String wireNode, wirePin, wireType;
    private boolean wireFromOutput;
    private float wireX, wireY;
    private float pinchDist, pinchZoom, pinchWx, pinchWy;
    private final Runnable longPress = new Runnable() {
        @Override
        public void run() {
            if (moved || mode == PINCH) return;
            if (mode == WIRE && wireNode != null) {           // segurar numa bolinha: apaga as ligações dela
                removeLinksAt(wireNode, wirePin, wireFromOutput);
                mode = NONE;
                wireNode = null;
                performHapticFeedback(0);
                changed();
            } else if (mode == PAN) {                          // segurar no fundo: colocar um bloco
                mode = NONE;
                performHapticFeedback(0);
                if (listener != null) listener.onAddAt(toWx(downX), toWy(downY));
            }
        }
    };

    public BlueprintView(Context c) {
        super(c);
        dp = c.getResources().getDisplayMetrics().density;
        stroke.setStyle(Paint.Style.STROKE);
        title.setColor(0xFFFFFFFF);
        title.setFakeBoldText(true);
        small.setColor(Ui.TEXT);
        wire.setStyle(Paint.Style.STROKE);
        wire.setStrokeCap(Paint.Cap.ROUND);
        grid.setColor(0xFF2A2C33);
        panX = 20 * dp;
        panY = 20 * dp;
    }

    public void set(JSONObject bp, Listener l) {
        this.bp = bp;
        this.listener = l;
        invalidate();
    }

    public void setSelected(String id) {
        selected = id;
        invalidate();
    }

    public String selected() {
        return selected;
    }

    public void setProblems(JSONArray problems) {
        errorNodes.clear();
        warnNodes.clear();
        for (int i = 0; problems != null && i < problems.length(); i++) {
            JSONObject e = problems.optJSONObject(i);
            ("erro".equals(e.optString("level")) ? errorNodes : warnNodes).add(e.optString("node"));
        }
        invalidate();
    }

    /** Centro da área visível em coordenadas do blueprint (onde entram blocos novos do botão "+"). */
    public float[] viewCenter() {
        return new float[]{toWx(getWidth() * 0.4f), toWy(getHeight() * 0.4f)};
    }

    /** Mostra um bloco (centraliza). */
    public void focus(String nodeId) {
        JSONObject n = node(nodeId);
        if (n == null) return;
        float s = zoom * dp;
        panX = getWidth() / 2f - (float) (n.optDouble("x") + NODE_W / 2) * s;
        panY = getHeight() / 3f - (float) n.optDouble("y") * s;
        invalidate();
    }

    // ------------------------------------------------------------------ geometria
    private float toSx(double wx) { return (float) wx * zoom * dp + panX; }
    private float toSy(double wy) { return (float) wy * zoom * dp + panY; }
    private float toWx(float sx) { return (sx - panX) / (zoom * dp); }
    private float toWy(float sy) { return (sy - panY) / (zoom * dp); }

    JSONArray nodes() {
        JSONArray a = bp.optJSONArray("nodes");
        if (a == null) { a = new JSONArray(); Proj.put(bp, "nodes", a); }
        return a;
    }

    JSONArray links() {
        JSONArray a = bp.optJSONArray("links");
        if (a == null) { a = new JSONArray(); Proj.put(bp, "links", a); }
        return a;
    }

    JSONObject node(String id) {
        JSONArray a = nodes();
        for (int i = 0; i < a.length(); i++) if (a.optJSONObject(i).optString("id").equals(id)) return a.optJSONObject(i);
        return null;
    }

    private static JSONArray pins(JSONObject d, boolean outputs) {
        JSONArray a = d == null ? null : d.optJSONArray(outputs ? "outputs" : "inputs");
        return a == null ? new JSONArray() : a;
    }

    private static float height(JSONObject d) {
        int rows = Math.max(1, Math.max(pins(d, false).length(), pins(d, true).length()));
        return HEAD + rows * ROW + 6;
    }

    private RectF rect(JSONObject n) {
        JSONObject d = def(n.optString("type"));
        float x = (float) n.optDouble("x"), y = (float) n.optDouble("y");
        return new RectF(toSx(x), toSy(y), toSx(x + NODE_W), toSy(y + height(d)));
    }

    /** Posição na tela do pino (índice i, entrada ou saída). */
    private float[] pinPos(JSONObject n, int i, boolean output) {
        float x = (float) n.optDouble("x") + (output ? NODE_W : 0), y = (float) n.optDouble("y") + HEAD + ROW * i + ROW / 2;
        return new float[]{toSx(x), toSy(y)};
    }

    private int pinIndex(JSONObject d, String name, boolean output) {
        JSONArray p = pins(d, output);
        for (int i = 0; i < p.length(); i++) if (p.optJSONObject(i).optString("name").equals(name)) return i;
        return -1;
    }

    /** Pino sob o dedo: {nodeId, pinName, type, "out"/"in"} ou null. */
    private String[] pinAt(float sx, float sy) {
        float r = 16 * dp;
        JSONArray a = nodes();
        for (int k = a.length() - 1; k >= 0; k--) {
            JSONObject n = a.optJSONObject(k);
            JSONObject d = def(n.optString("type"));
            for (int o = 0; o < 2; o++) {
                JSONArray p = pins(d, o == 1);
                for (int i = 0; i < p.length(); i++) {
                    float[] pp = pinPos(n, i, o == 1);
                    if (Math.abs(pp[0] - sx) < r && Math.abs(pp[1] - sy) < r)
                        return new String[]{n.optString("id"), p.optJSONObject(i).optString("name"), p.optJSONObject(i).optString("type"),
                                o == 1 ? "out" : "in"};
                }
            }
        }
        return null;
    }

    private String nodeAt(float sx, float sy) {
        JSONArray a = nodes();
        for (int k = a.length() - 1; k >= 0; k--)
            if (rect(a.optJSONObject(k)).contains(sx, sy)) return a.optJSONObject(k).optString("id");
        return null;
    }

    // ------------------------------------------------------------------ ligações
    private void removeLinksAt(String node, String pin, boolean output) {
        JSONArray l = links();
        for (int i = l.length() - 1; i >= 0; i--) {
            JSONObject k = l.optJSONObject(i);
            if (output ? k.optString("from").equals(node) && k.optString("fromPin").equals(pin)
                       : k.optString("to").equals(node) && k.optString("toPin").equals(pin))
                Proj.removeAt(l, i);
        }
    }

    /** Liga saída -> entrada. Entrada de dado aceita uma ligação; saída exec segue para um bloco só (como na Unreal). */
    boolean connect(String from, String fromPin, String fromType, String to, String toPin, String toType) {
        if (from.equals(to) || !compatible(fromType, toType)) return false;
        if (toType.equals("exec")) removeLinksAt(from, fromPin, true);
        else removeLinksAt(to, toPin, false);
        JSONObject k = new JSONObject();
        Proj.put(k, "from", from);
        Proj.put(k, "fromPin", fromPin);
        Proj.put(k, "to", to);
        Proj.put(k, "toPin", toPin);
        links().put(k);
        return true;
    }

    private void changed() {
        invalidate();
        if (listener != null) listener.onChanged();
    }

    // ------------------------------------------------------------------ toque
    @Override
    public boolean onTouchEvent(MotionEvent e) {
        float x = e.getX(), y = e.getY();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: {
                downX = lastX = x;
                downY = lastY = y;
                moved = false;
                String[] pin = pinAt(x, y);
                String nd = pin == null ? nodeAt(x, y) : null;
                if (pin != null) {
                    mode = WIRE;
                    wireNode = pin[0];
                    wirePin = pin[1];
                    wireType = pin[2];
                    wireFromOutput = pin[3].equals("out");
                    wireX = x;
                    wireY = y;
                } else if (nd != null) {
                    mode = MOVE;
                    dragNode = nd;
                    JSONObject n = node(nd);
                    nodeOx = (float) n.optDouble("x");
                    nodeOy = (float) n.optDouble("y");
                } else {
                    mode = PAN;
                }
                postDelayed(longPress, 550);
                return true;
            }
            case MotionEvent.ACTION_POINTER_DOWN:
                if (e.getPointerCount() == 2) {
                    removeCallbacks(longPress);
                    if (mode == MOVE && moved) changed();
                    mode = PINCH;
                    pinchDist = dist(e);
                    pinchZoom = zoom;
                    float mx = (e.getX(0) + e.getX(1)) / 2, my = (e.getY(0) + e.getY(1)) / 2;
                    pinchWx = toWx(mx);
                    pinchWy = toWy(my);
                    wireNode = null;
                }
                return true;
            case MotionEvent.ACTION_MOVE: {
                if (mode == PINCH && e.getPointerCount() >= 2) {
                    float d = dist(e);
                    if (pinchDist > 1) zoom = Math.max(0.35f, Math.min(2.5f, pinchZoom * d / pinchDist));
                    float mx = (e.getX(0) + e.getX(1)) / 2, my = (e.getY(0) + e.getY(1)) / 2;
                    panX = mx - pinchWx * zoom * dp;
                    panY = my - pinchWy * zoom * dp;
                    invalidate();
                    return true;
                }
                if (Math.abs(x - downX) > 8 * dp || Math.abs(y - downY) > 8 * dp) {
                    if (!moved) {
                        moved = true;
                        removeCallbacks(longPress);
                        // Puxar uma entrada já ligada: solta a ligação e continua puxando a partir da saída dela.
                        if (mode == WIRE && !wireFromOutput) {
                            JSONArray l = links();
                            for (int i = l.length() - 1; i >= 0; i--) {
                                JSONObject k = l.optJSONObject(i);
                                if (k.optString("to").equals(wireNode) && k.optString("toPin").equals(wirePin)) {
                                    JSONObject src = node(k.optString("from"));
                                    JSONObject sd = src == null ? null : def(src.optString("type"));
                                    int pi = pinIndex(sd, k.optString("fromPin"), true);
                                    Proj.removeAt(l, i);
                                    if (pi >= 0) {
                                        wireNode = k.optString("from");
                                        wirePin = k.optString("fromPin");
                                        wireType = pins(sd, true).optJSONObject(pi).optString("type");
                                        wireFromOutput = true;
                                    }
                                    changed();
                                    break;
                                }
                            }
                        }
                    }
                }
                if (mode == PAN && moved) {
                    panX += x - lastX;
                    panY += y - lastY;
                    invalidate();
                } else if (mode == MOVE && moved) {
                    JSONObject n = node(dragNode);
                    if (n != null) {
                        float s = zoom * dp;
                        Proj.put(n, "x", Math.round(nodeOx + (x - downX) / s));
                        Proj.put(n, "y", Math.round(nodeOy + (y - downY) / s));
                    }
                    invalidate();
                } else if (mode == WIRE) {
                    wireX = x;
                    wireY = y;
                    invalidate();
                }
                lastX = x;
                lastY = y;
                return true;
            }
            case MotionEvent.ACTION_UP: {
                removeCallbacks(longPress);
                if (mode == WIRE && wireNode != null && moved) {
                    String[] pin = pinAt(x, y);
                    if (pin != null && pin[3].equals("out") != wireFromOutput) {
                        boolean ok = wireFromOutput ? connect(wireNode, wirePin, wireType, pin[0], pin[1], pin[2])
                                                    : connect(pin[0], pin[1], pin[2], wireNode, wirePin, wireType);
                        if (!ok) Ui.toast(getContext(), "Esses pinos não combinam (cores diferentes).");
                    }
                    changed();
                } else if (mode == MOVE && moved) {
                    changed();
                } else if (!moved && (mode == MOVE || mode == PAN || mode == WIRE)) {
                    String nd = mode == PAN ? null : mode == MOVE ? dragNode : wireNode;
                    selected = nd;
                    if (listener != null) listener.onSelect(nd);
                }
                mode = NONE;
                wireNode = null;
                invalidate();
                return true;
            }
            case MotionEvent.ACTION_POINTER_UP:
                if (mode == PINCH && e.getPointerCount() <= 2) {
                    mode = PAN;   // o dedo que ficou continua andando pela área
                    int keep = e.getActionIndex() == 0 ? 1 : 0;
                    lastX = e.getX(keep);
                    lastY = e.getY(keep);
                    moved = true;
                }
                return true;
            case MotionEvent.ACTION_CANCEL:
                removeCallbacks(longPress);
                mode = NONE;
                wireNode = null;
                invalidate();
                return true;
        }
        return super.onTouchEvent(e);
    }

    private static float dist(MotionEvent e) {
        float dx = e.getX(0) - e.getX(1), dy = e.getY(0) - e.getY(1);
        return (float) Math.sqrt(dx * dx + dy * dy);
    }

    // ------------------------------------------------------------------ desenho
    private String valueText(JSONObject n, JSONObject d, String pin) {
        JSONObject params = n.optJSONObject("params");
        Object v = params == null ? null : params.opt(pin);
        if (v == null) return "";
        JSONArray ps = d.optJSONArray("params");
        for (int i = 0; ps != null && i < ps.length(); i++) {
            JSONObject p = ps.optJSONObject(i);
            if (!p.optString("name").equals(pin)) continue;
            JSONArray opts = p.optJSONArray("options");
            for (int k = 0; opts != null && k < opts.length(); k++)
                if (opts.optJSONObject(k).optString("value").equals(String.valueOf(v))) return opts.optJSONObject(k).optString("label");
        }
        if (v instanceof Boolean) return ((Boolean) v) ? "sim" : "não";
        if (v instanceof Number) return Ui.fmt(((Number) v).doubleValue());
        String s = String.valueOf(v);
        return s.isEmpty() ? "" : "\"" + s + "\"";
    }

    private String fit(String s, Paint p, float w) {
        if (p.measureText(s) <= w) return s;
        int n = p.breakText(s, true, w - p.measureText("…"), null);
        return s.substring(0, Math.max(0, n)) + "…";
    }

    @Override
    protected void onDraw(Canvas c) {
        c.drawColor(Ui.BG);
        float s = zoom * dp;
        float step = 40 * s;
        if (step > 8) {
            float ox = panX % step, oy = panY % step;
            for (float gx = ox; gx < getWidth(); gx += step) c.drawLine(gx, 0, gx, getHeight(), grid);
            for (float gy = oy; gy < getHeight(); gy += step) c.drawLine(0, gy, getWidth(), gy, grid);
        }
        JSONArray a = nodes();
        // Ligações (atrás dos blocos).
        Map<String, JSONObject> byId = new HashMap<>();
        for (int i = 0; i < a.length(); i++) byId.put(a.optJSONObject(i).optString("id"), a.optJSONObject(i));
        Set<String> linkedIn = new HashSet<>();
        JSONArray l = links();
        for (int i = 0; i < l.length(); i++) {
            JSONObject k = l.optJSONObject(i);
            JSONObject f = byId.get(k.optString("from")), t = byId.get(k.optString("to"));
            if (f == null || t == null) continue;
            JSONObject fd = def(f.optString("type")), td = def(t.optString("type"));
            int fi = pinIndex(fd, k.optString("fromPin"), true), ti = pinIndex(td, k.optString("toPin"), false);
            if (fi < 0 || ti < 0) continue;
            linkedIn.add(k.optString("to") + "." + k.optString("toPin"));
            String type = pins(fd, true).optJSONObject(fi).optString("type");
            float[] p0 = pinPos(f, fi, true), p1 = pinPos(t, ti, false);
            drawWire(c, p0[0], p0[1], p1[0], p1[1], type, s);
        }
        if (mode == WIRE && wireNode != null && moved) {
            JSONObject n = byId.get(wireNode);
            JSONObject d = n == null ? null : def(n.optString("type"));
            int pi = pinIndex(d, wirePin, wireFromOutput);
            if (pi >= 0) {
                float[] p = pinPos(n, pi, wireFromOutput);
                if (wireFromOutput) drawWire(c, p[0], p[1], wireX, wireY, wireType, s);
                else drawWire(c, wireX, wireY, p[0], p[1], wireType, s);
            }
        }
        // Blocos.
        title.setTextSize(12.5f * s);
        small.setTextSize(11 * s);
        for (int i = 0; i < a.length(); i++) {
            JSONObject n = a.optJSONObject(i);
            JSONObject d = def(n.optString("type"));
            RectF r = rect(n);
            if (r.right < 0 || r.left > getWidth() || r.bottom < 0 || r.top > getHeight()) continue;
            String id = n.optString("id");
            float rad = 8 * s;
            fill.setColor(0xF0303340);
            c.drawRoundRect(r, rad, rad, fill);
            String cat = d == null ? "" : d.optString("category");
            fill.setColor(d == null ? 0xFF803030 : categoryColor(cat));
            RectF head = new RectF(r.left, r.top, r.right, r.top + HEAD * s);
            c.drawRoundRect(head, rad, rad, fill);
            c.drawRect(head.left, head.bottom - rad, head.right, head.bottom, fill);
            String name = d == null ? "⚠ " + n.optString("type") : categoryIcon(cat) + " " + d.optString("label");
            c.drawText(fit(name, title, r.width() - 14 * s), r.left + 8 * s, r.top + 19 * s, title);
            boolean err = errorNodes.contains(id), warn = warnNodes.contains(id);
            if (id.equals(selected) || err || warn) {
                stroke.setColor(err ? 0xFFFF4A4A : id.equals(selected) ? Ui.ACCENT : 0xFFE0B040);
                stroke.setStrokeWidth((id.equals(selected) ? 3 : 2) * dp);
                c.drawRoundRect(r, rad, rad, stroke);
            }
            if (err || warn) c.drawText(err ? "⛔" : "⚠", r.right - 20 * s, r.top - 4 * s, small);
            if (d == null) continue;
            for (int o = 0; o < 2; o++) {
                boolean out = o == 1;
                JSONArray p = pins(d, out);
                for (int k = 0; k < p.length(); k++) {
                    JSONObject pj = p.optJSONObject(k);
                    String type = pj.optString("type");
                    float[] pp = pinPos(n, k, out);
                    fill.setColor(pinColor(type));
                    if (type.equals("exec")) {
                        Path tri = new Path();
                        float h = 6 * s;
                        tri.moveTo(pp[0] - h, pp[1] - h);
                        tri.lineTo(pp[0] + h, pp[1]);
                        tri.lineTo(pp[0] - h, pp[1] + h);
                        tri.close();
                        c.drawPath(tri, fill);
                    } else {
                        c.drawCircle(pp[0], pp[1], 5.5f * s, fill);
                    }
                    String label = pj.optString("label");
                    if (!out && !type.equals("exec") && !linkedIn.contains(id + "." + pj.optString("name"))) {
                        String v = valueText(n, d, pj.optString("name"));
                        if (!v.isEmpty()) label = label + ": " + v;
                    }
                    if (label.isEmpty()) continue;
                    small.setColor(type.equals("exec") ? Ui.TEXT : pinColor(type));
                    small.setTextAlign(out ? Paint.Align.RIGHT : Paint.Align.LEFT);
                    float lw = r.width() * (pins(d, !out).length() == 0 ? 0.85f : 0.48f);
                    c.drawText(fit(label, small, lw), pp[0] + (out ? -10 * s : 10 * s), pp[1] + 4 * s, small);
                }
            }
            small.setTextAlign(Paint.Align.LEFT);
            small.setColor(Ui.TEXT);
        }
        if (a.length() == 0) {
            small.setTextSize(15 * dp);
            small.setColor(Ui.MUTED);
            c.drawText("Segure o dedo num espaço vazio (ou toque em ＋ Bloco) para colocar um bloco.", 20 * dp, 60 * dp, small);
            c.drawText("Comece por um ⚡ Evento: \"Quando a fase começar\", \"Quando A tocar em B\"...", 20 * dp, 86 * dp, small);
            small.setColor(Ui.TEXT);
        }
    }

    private void drawWire(Canvas c, float x0, float y0, float x1, float y1, String type, float s) {
        wire.setColor(pinColor(type));
        wire.setStrokeWidth((type.equals("exec") ? 3 : 2) * s);
        float dx = Math.max(40 * s, Math.abs(x1 - x0) * 0.5f);
        Path p = new Path();
        p.moveTo(x0, y0);
        p.cubicTo(x0 + dx, y0, x1 - dx, y1, x1, y1);
        c.drawPath(p, wire);
    }
}

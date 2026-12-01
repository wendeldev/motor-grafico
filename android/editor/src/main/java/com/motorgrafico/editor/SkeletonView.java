package com.motorgrafico.editor;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.view.View;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;

/** Pré-visualização animada de um esqueleto 2D (mesma conta da engine: World::skeletonPose). */
public class SkeletonView extends View {
    private JSONObject skel;
    private Bitmap sheet;
    private int fw = 32, fh = 32;
    private int anim = -1, selectedBone = -1;
    private final long t0 = System.currentTimeMillis();
    private final Paint px = new Paint(), mark = new Paint(Paint.ANTI_ALIAS_FLAG);

    public SkeletonView(Context c) {
        super(c);
        px.setFilterBitmap(false);
        mark.setColor(0xFFFFD84A);
    }

    public void set(JSONObject skel, String sheetFile, int frameW, int frameH, int anim, int selectedBone) {
        this.skel = skel;
        this.sheet = sheetFile == null ? null : BitmapFactory.decodeFile(sheetFile);
        this.fw = Math.max(1, frameW);
        this.fh = Math.max(1, frameH);
        this.anim = anim;
        this.selectedBone = selectedBone;
        invalidate();
    }

    @Override
    protected void onMeasure(int w, int h) {
        setMeasuredDimension(MeasureSpec.getSize(w), Ui.dp(getContext(), 220));
    }

    private static float key(JSONArray keys, float t, float len, boolean loop, String f) {
        int n = keys.length();
        if (n == 0) return 0;
        JSONObject first = keys.optJSONObject(0), last = keys.optJSONObject(n - 1);
        if (t <= first.optDouble("t")) return (float) first.optDouble(f);
        if (t >= last.optDouble("t")) {
            if (!loop || n < 2) return (float) last.optDouble(f);
            float span = len - (float) last.optDouble("t") + (float) first.optDouble("t");
            float u = span > 1e-4f ? (t - (float) last.optDouble("t")) / span : 0;
            return (float) (last.optDouble(f) + (first.optDouble(f) - last.optDouble(f)) * u);
        }
        int j = 1;
        while (j < n && keys.optJSONObject(j).optDouble("t") < t) j++;
        JSONObject a = keys.optJSONObject(j - 1), b = keys.optJSONObject(j);
        float u = (float) ((t - a.optDouble("t")) / Math.max(1e-4, b.optDouble("t") - a.optDouble("t")));
        u = u * u * (3 - 2 * u);
        return (float) (a.optDouble(f) + (b.optDouble(f) - a.optDouble(f)) * u);
    }

    @Override
    protected void onDraw(Canvas c) {
        c.drawColor(0xFF2A3A55);
        if (skel == null) return;
        final JSONArray bones = skel.optJSONArray("bones");
        if (bones == null || bones.length() == 0) return;
        JSONArray anims = skel.optJSONArray("anims");
        JSONObject an = anims != null && anim >= 0 && anim < anims.length() ? anims.optJSONObject(anim) : null;
        float len = an == null ? 1 : (float) Math.max(0.05, an.optDouble("length", 1));
        boolean loop = an == null || an.optBoolean("loop", true);
        float time = (System.currentTimeMillis() - t0) / 1000f;
        float t = loop ? time % len : Math.min(time % (len + 0.6f), len);   // sem repetir: toca e espera um pouco
        int n = bones.length();
        float[] bx = new float[n], by = new float[n], br = new float[n];
        for (int i = 0; i < n; i++) {
            JSONObject b = bones.optJSONObject(i);
            float rot = (float) b.optDouble("rot", 0), x = (float) b.optDouble("x", 0), y = (float) b.optDouble("y", 0);
            if (an != null) {
                JSONArray tr = an.optJSONArray("tracks");
                for (int k = 0; tr != null && k < tr.length(); k++) {
                    JSONObject o = tr.optJSONObject(k);
                    if (o.optInt("bone", -1) != i) continue;
                    JSONArray keys = o.optJSONArray("keys");
                    if (keys == null) continue;
                    rot += key(keys, t, len, loop, "rot");
                    x += key(keys, t, len, loop, "x");
                    y += key(keys, t, len, loop, "y");
                }
            }
            float r = (float) Math.toRadians(rot);
            int p = b.optInt("parent", -1);
            if (p < 0 || p >= i) {
                bx[i] = x; by[i] = y; br[i] = r;
            } else {
                float cs = (float) Math.cos(br[p]), sn = (float) Math.sin(br[p]);
                bx[i] = bx[p] + cs * x - sn * y;
                by[i] = by[p] + sn * x + cs * y;
                br[i] = br[p] + r;
            }
        }
        float scale = getHeight() / 120f;
        float ox = getWidth() / 2f, oy = getHeight() * 0.85f;   // pés
        List<Integer> order = new ArrayList<>();
        for (int i = 0; i < n; i++) order.add(i);
        Collections.sort(order, new Comparator<Integer>() {
            @Override
            public int compare(Integer a, Integer b) {
                return Integer.compare(bones.optJSONObject(a).optInt("z", a), bones.optJSONObject(b).optInt("z", b));
            }
        });
        Paint line = new Paint(Paint.ANTI_ALIAS_FLAG);
        line.setColor(0x60FFFFFF);
        for (int i : order) {
            JSONObject b = bones.optJSONObject(i);
            c.save();
            c.translate(ox + bx[i] * scale, oy + by[i] * scale);
            c.rotate((float) Math.toDegrees(br[i]));
            c.scale(scale, scale);
            float px0 = (float) b.optDouble("px", fw / 2.0), py0 = (float) b.optDouble("py", fh / 2.0);
            if (sheet != null) {
                int cols = Math.max(1, sheet.getWidth() / fw), f = Math.max(0, b.optInt("frame"));
                int sx = (f % cols) * fw, sy = (f / cols) * fh;
                c.drawBitmap(sheet, new Rect(sx, sy, sx + fw, sy + fh), new RectF(-px0, -py0, fw - px0, fh - py0), px);
            }
            c.restore();
            if (i == selectedBone) c.drawCircle(ox + bx[i] * scale, oy + by[i] * scale, 5 * getResources().getDisplayMetrics().density, mark);
        }
        postInvalidateOnAnimation();
    }
}

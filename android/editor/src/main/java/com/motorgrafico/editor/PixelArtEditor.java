package com.motorgrafico.editor;

import android.app.Dialog;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.os.Handler;
import android.os.Looper;
import android.view.MotionEvent;
import android.view.View;
import android.widget.Button;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;

/**
 * Editor de pixel art em tela cheia: lápis, borracha, balde, conta-gotas, linha, retângulo; paleta e cor
 * própria; zoom e mover com dois dedos; quadros (anterior/próximo, novo, duplicar, excluir), pele de cebola,
 * prévia animada; desfazer/refazer; salva em PNG. A lógica de pixels fica em PixelCanvas (testada).
 */
public class PixelArtEditor {
    /** Ao salvar: arquivo (absoluto), tamanho da folha e do quadro, quadros com desenho. */
    public interface OnSave {
        void saved(File file, int w, int h, int frameW, int frameH, java.util.List<Integer> frames);
    }

    private static final int[] PALETTE = {
            0xFF000000, 0xFF1D2B53, 0xFF7E2553, 0xFF008751, 0xFFAB5236, 0xFF5F574F, 0xFFC2C3C7, 0xFFFFF1E8,
            0xFFFF004D, 0xFFFFA300, 0xFFFFEC27, 0xFF00E436, 0xFF29ADFF, 0xFF83769C, 0xFFFF77A8, 0xFFFFCCAA,
            0xFFFFFFFF, 0xFF8B4513, 0xFF2E7D32, 0xFF1565C0, 0xFF6A1B9A, 0xFFF9A825, 0xFF4E342E, 0xFF37474F};

    private final Context ctx;
    private final PixelCanvas pc;
    private final File file;
    private final OnSave onSave;
    private final Dialog dialog;
    private String tool = "pencil";
    private int color = 0xFF000000;
    private boolean onion = true, playing = false, grid = true;
    private PixelView view;
    private TextView frameLabel;
    private Button colorBtn;
    private final java.util.Map<String, Button> toolButtons = new java.util.HashMap<>();
    private final Handler handler = new Handler(Looper.getMainLooper());

    /** Novo desenho (frames quadros de frameW × frameH) ou o PNG existente em file. */
    public static void open(Context ctx, File file, int frameW, int frameH, int frames, OnSave onSave) {
        PixelCanvas pc = null;
        if (file.exists()) {
            BitmapFactory.Options o = new BitmapFactory.Options();
            o.inScaled = false;
            Bitmap b = BitmapFactory.decodeFile(file.getAbsolutePath(), o);
            if (b != null) {
                int[] px = new int[b.getWidth() * b.getHeight()];
                b.getPixels(px, 0, b.getWidth(), 0, 0, b.getWidth(), b.getHeight());
                pc = new PixelCanvas(px, b.getWidth(), b.getHeight(), frameW, frameH);
            }
        }
        if (pc == null) pc = new PixelCanvas(frameW, frameH, frames);
        new PixelArtEditor(ctx, pc, file, onSave).dialog.show();
    }

    private PixelArtEditor(Context ctx, PixelCanvas pc, File file, OnSave onSave) {
        this.ctx = ctx;
        this.pc = pc;
        this.file = file;
        this.onSave = onSave;
        dialog = new Dialog(ctx, android.R.style.Theme_DeviceDefault_NoActionBar_Fullscreen);
        LinearLayout root = Ui.vbox(ctx);
        root.setBackgroundColor(Ui.BG);
        int p = Ui.dp(ctx, 6);
        root.setPadding(p, p, p, p);
        // Linha 1: ferramentas, cor, desfazer, salvar.
        LinearLayout bar = Ui.hbox(ctx);
        String[][] tools = {{"pencil", "Lápis"}, {"eraser", "Borracha"}, {"fill", "Balde"}, {"pick", "Conta-gotas"},
                {"line", "Linha"}, {"rect", "Retângulo"}, {"pan", "Mover"}};
        for (final String[] t : tools) {
            Button b = Ui.button(ctx, t[1], new Runnable() {
                @Override
                public void run() {
                    setTool(t[0]);
                }
            });
            toolButtons.put(t[0], b);
            bar.addView(b);
        }
        colorBtn = Ui.button(ctx, "  Cor  ", new Runnable() {
            @Override
            public void run() {
                Ui.prompt(PixelArtEditor.this.ctx, "Cor (#rrggbb)", String.format("#%06X", color & 0xFFFFFF), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        try {
                            setColor(Color.parseColor(v.trim()) | 0xFF000000);
                        } catch (Exception e) {
                            Ui.error(PixelArtEditor.this.ctx, "Cor inválida. Use #rrggbb, ex.: #ff8800.");
                        }
                    }
                });
            }
        });
        bar.addView(colorBtn);
        bar.addView(Ui.button(ctx, "Desfazer", new Runnable() {
            @Override
            public void run() {
                PixelArtEditor.this.pc.undo();
                refresh();
            }
        }));
        bar.addView(Ui.button(ctx, "Refazer", new Runnable() {
            @Override
            public void run() {
                PixelArtEditor.this.pc.redo();
                refresh();
            }
        }));
        Button save = Ui.button(ctx, "Salvar", new Runnable() {
            @Override
            public void run() {
                save();
            }
        });
        Ui.setActive(save, true);
        bar.addView(save);
        bar.addView(Ui.button(ctx, "Fechar", new Runnable() {
            @Override
            public void run() {
                if (!PixelArtEditor.this.pc.canUndo()) { close(); return; }
                Ui.confirm(PixelArtEditor.this.ctx, "Fechar sem salvar", "Descartar as mudanças deste desenho?", new Runnable() {
                    @Override
                    public void run() {
                        close();
                    }
                });
            }
        }));
        HorizontalScrollView bs = new HorizontalScrollView(ctx);
        bs.addView(bar);
        root.addView(bs);
        // Linha 2: paleta.
        LinearLayout pal = Ui.hbox(ctx);
        for (final int c : PALETTE) {
            View sw = new View(ctx);
            sw.setBackgroundColor(c);
            sw.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    setColor(c);
                    if (tool.equals("eraser") || tool.equals("pick") || tool.equals("pan")) setTool("pencil");
                }
            });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(Ui.dp(ctx, 34), Ui.dp(ctx, 34));
            lp.rightMargin = Ui.dp(ctx, 3);
            pal.addView(sw, lp);
        }
        HorizontalScrollView ps = new HorizontalScrollView(ctx);
        ps.addView(pal);
        root.addView(ps);
        // Linha 3: quadros.
        LinearLayout fr = Ui.hbox(ctx);
        fr.addView(Ui.button(ctx, "◀", new Runnable() {
            @Override
            public void run() {
                PixelArtEditor.this.pc.frame = (PixelArtEditor.this.pc.frame + PixelArtEditor.this.pc.frames() - 1) % PixelArtEditor.this.pc.frames();
                refresh();
            }
        }));
        frameLabel = Ui.label(ctx, "");
        fr.addView(frameLabel);
        fr.addView(Ui.button(ctx, "▶", new Runnable() {
            @Override
            public void run() {
                PixelArtEditor.this.pc.frame = (PixelArtEditor.this.pc.frame + 1) % PixelArtEditor.this.pc.frames();
                refresh();
            }
        }));
        fr.addView(Ui.button(ctx, "+ Quadro", new Runnable() {
            @Override
            public void run() {
                PixelArtEditor.this.pc.checkpoint();
                PixelArtEditor.this.pc.addFrame(false);
                refresh();
            }
        }));
        fr.addView(Ui.button(ctx, "Duplicar", new Runnable() {
            @Override
            public void run() {
                PixelArtEditor.this.pc.checkpoint();
                PixelArtEditor.this.pc.addFrame(true);
                refresh();
            }
        }));
        fr.addView(Ui.button(ctx, "Excluir quadro", new Runnable() {
            @Override
            public void run() {
                PixelArtEditor.this.pc.checkpoint();
                if (!PixelArtEditor.this.pc.removeFrame()) PixelArtEditor.this.pc.undo();
                refresh();
            }
        }));
        fr.addView(Ui.button(ctx, "Espelhar", new Runnable() {
            @Override
            public void run() {
                PixelArtEditor.this.pc.checkpoint();
                PixelArtEditor.this.pc.flipH();
                refresh();
            }
        }));
        final Button onionBtn = Ui.button(ctx, "Pele de cebola", null);
        onionBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                onion = !onion;
                Ui.setActive(onionBtn, onion);
                refresh();
            }
        });
        Ui.setActive(onionBtn, onion);
        fr.addView(onionBtn);
        final Button gridBtn = Ui.button(ctx, "Grade", null);
        gridBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                grid = !grid;
                Ui.setActive(gridBtn, grid);
                refresh();
            }
        });
        Ui.setActive(gridBtn, grid);
        fr.addView(gridBtn);
        final Button playBtn = Ui.button(ctx, "▶ Prévia", null);
        playBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                playing = !playing;
                Ui.setActive(playBtn, playing);
                if (playing) handler.post(player);
            }
        });
        fr.addView(playBtn);
        HorizontalScrollView fs = new HorizontalScrollView(ctx);
        fs.addView(fr);
        root.addView(fs);
        view = new PixelView(ctx);
        root.addView(view, new LinearLayout.LayoutParams(-1, 0, 1));
        dialog.setContentView(root);
        setTool("pencil");
        setColor(color);
        refresh();
    }

    private final Runnable player = new Runnable() {
        @Override
        public void run() {
            if (!playing || !dialog.isShowing()) return;
            pc.frame = (pc.frame + 1) % pc.frames();
            refresh();
            handler.postDelayed(this, 125);   // 8 quadros/s
        }
    };

    private void setTool(String t) {
        tool = t;
        for (java.util.Map.Entry<String, Button> e : toolButtons.entrySet()) Ui.setActive(e.getValue(), e.getKey().equals(t));
    }

    private void setColor(int c) {
        color = c;
        colorBtn.setBackgroundColor(c);
        colorBtn.setTextColor((Color.red(c) + Color.green(c) + Color.blue(c)) > 380 ? Color.BLACK : Color.WHITE);
    }

    private void refresh() {
        frameLabel.setText("  Quadro " + (pc.frame + 1) + " de " + pc.frames() + " (" + pc.frameW + "×" + pc.frameH + ")  ");
        view.invalidate();
    }

    private void close() {
        playing = false;
        dialog.dismiss();
    }

    private void save() {
        try {
            File dir = file.getParentFile();
            if (dir != null) dir.mkdirs();
            Bitmap b = Bitmap.createBitmap(pc.px, pc.w, pc.h, Bitmap.Config.ARGB_8888);
            try (FileOutputStream out = new FileOutputStream(file)) {
                b.compress(Bitmap.CompressFormat.PNG, 100, out);
            }
            onSave.saved(file, pc.w, pc.h, pc.frameW, pc.frameH, pc.nonEmptyFrames());
            Ui.toast(ctx, "Desenho salvo");
            close();
        } catch (Exception e) {
            Ui.error(ctx, "Não foi possível salvar: " + e.getMessage());
        }
    }

    /** Área de desenho: um dedo usa a ferramenta; dois dedos aproximam e movem. */
    private class PixelView extends View {
        private final Paint paint = new Paint(), line = new Paint();
        private float scale = 0, offX, offY;
        private int lastX = -1, lastY = -1, startX, startY;
        private boolean drawing, pinching;
        private float pinchD, pinchScale, pinchMx, pinchMy;
        private int[] before;   // traço de linha/retângulo: pixels antes da prévia

        PixelView(Context c) {
            super(c);
            paint.setFilterBitmap(false);
            line.setColor(0x40FFFFFF);
            line.setStrokeWidth(1);
        }

        private void fit() {
            if (scale > 0 || getWidth() == 0) return;
            scale = Math.max(1, Math.min((getWidth() - 20f) / pc.frameW, (getHeight() - 20f) / pc.frameH));
            offX = (getWidth() - pc.frameW * scale) / 2;
            offY = (getHeight() - pc.frameH * scale) / 2;
        }

        private Bitmap frameBitmap(int f, int alphaMul) {
            int[] d = new int[pc.frameW * pc.frameH];
            for (int y = 0; y < pc.frameH; y++)
                for (int x = 0; x < pc.frameW; x++) {
                    int c = pc.get(f, x, y);
                    if (alphaMul < 255) c = (((c >>> 24) * alphaMul / 255) << 24) | (c & 0xFFFFFF);
                    d[y * pc.frameW + x] = c;
                }
            return Bitmap.createBitmap(d, pc.frameW, pc.frameH, Bitmap.Config.ARGB_8888);
        }

        @Override
        protected void onDraw(Canvas c) {
            fit();
            c.drawColor(0xFF2A2C33);
            RectF dst = new RectF(offX, offY, offX + pc.frameW * scale, offY + pc.frameH * scale);
            // Xadrez = transparente.
            Paint chk = new Paint();
            float cell = Math.max(scale, 8);
            for (float y = dst.top; y < dst.bottom; y += cell)
                for (float x = dst.left; x < dst.right; x += cell) {
                    boolean dark = (((int) ((x - dst.left) / cell) + (int) ((y - dst.top) / cell)) & 1) == 0;
                    chk.setColor(dark ? 0xFF9A9A9A : 0xFFC8C8C8);
                    c.drawRect(x, y, Math.min(x + cell, dst.right), Math.min(y + cell, dst.bottom), chk);
                }
            if (onion && !playing && pc.frame > 0) c.drawBitmap(frameBitmap(pc.frame - 1, 90), new Rect(0, 0, pc.frameW, pc.frameH), dst, paint);
            c.drawBitmap(frameBitmap(pc.frame, 255), new Rect(0, 0, pc.frameW, pc.frameH), dst, paint);
            if (grid && scale >= 6) {
                for (int x = 0; x <= pc.frameW; x++) c.drawLine(dst.left + x * scale, dst.top, dst.left + x * scale, dst.bottom, line);
                for (int y = 0; y <= pc.frameH; y++) c.drawLine(dst.left, dst.top + y * scale, dst.right, dst.top + y * scale, line);
            }
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            fit();
            int act = e.getActionMasked();
            if (e.getPointerCount() >= 2) {
                // Dois dedos: cancela o traço (desfaz) e vira zoom + mover.
                float dx = e.getX(1) - e.getX(0), dy = e.getY(1) - e.getY(0);
                float d = (float) Math.sqrt(dx * dx + dy * dy), mx = (e.getX(0) + e.getX(1)) / 2, my = (e.getY(0) + e.getY(1)) / 2;
                if (!pinching) {
                    if (drawing) { pc.undo(); drawing = false; }
                    pinching = true;
                    pinchD = Math.max(1, d);
                    pinchScale = scale;
                    pinchMx = mx;
                    pinchMy = my;
                } else {
                    float ns = Math.max(1, Math.min(80, pinchScale * d / pinchD));
                    // Mantém o ponto entre os dedos no lugar.
                    float ix = (pinchMx - offX) / scale, iy = (pinchMy - offY) / scale;
                    scale = ns;
                    offX = mx - ix * scale;
                    offY = my - iy * scale;
                    pinchMx = mx;
                    pinchMy = my;
                }
                invalidate();
                return true;
            }
            if (pinching) {
                if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) pinching = false;
                return true;
            }
            int x = (int) Math.floor((e.getX() - offX) / scale), y = (int) Math.floor((e.getY() - offY) / scale);
            if (tool.equals("pan")) {
                if (act == MotionEvent.ACTION_DOWN) { pinchMx = e.getX(); pinchMy = e.getY(); }
                else if (act == MotionEvent.ACTION_MOVE) {
                    offX += e.getX() - pinchMx;
                    offY += e.getY() - pinchMy;
                    pinchMx = e.getX();
                    pinchMy = e.getY();
                    invalidate();
                }
                return true;
            }
            int col = tool.equals("eraser") ? 0 : color;
            switch (act) {
                case MotionEvent.ACTION_DOWN:
                    if (tool.equals("pick")) {
                        int c = pc.get(x, y);
                        if (c != 0) setColor(c);
                        setTool("pencil");
                        return true;
                    }
                    pc.checkpoint();
                    drawing = true;
                    startX = x;
                    startY = y;
                    before = pc.px.clone();
                    if (tool.equals("fill")) { pc.fill(x, y, col); drawing = false; }
                    else if (tool.equals("pencil") || tool.equals("eraser")) pc.pencil(x, y, col);
                    lastX = x;
                    lastY = y;
                    break;
                case MotionEvent.ACTION_MOVE:
                    if (!drawing) break;
                    if (tool.equals("pencil") || tool.equals("eraser")) pc.line(lastX, lastY, x, y, col);
                    else if (tool.equals("line") || tool.equals("rect")) {
                        System.arraycopy(before, 0, pc.px, 0, before.length);   // prévia: refaz a partir do original
                        if (tool.equals("line")) pc.line(startX, startY, x, y, col);
                        else pc.rect(startX, startY, x, y, col, false);
                    }
                    lastX = x;
                    lastY = y;
                    break;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    drawing = false;
                    break;
                default:
                    break;
            }
            refresh();
            return true;
        }
    }
}

#include "calc.h"

/* ---- Vector SVG Export ---- */
int plot_to_svg(const char *exprs, double lo, double hi, const char *filename) {
    FILE *f = fopen(filename, "w");
    if (!f) return 0;
    const int W = 800, H = 480, PAD = 50, SAMPLES = 400;
    char copy[512]; snprintf(copy, sizeof copy, "%s", exprs);
    char *fns[4]; int nf = 0;
    for (char *s = copy; s && nf < 4; ) {
        char *c = strchr(s, ','); if (c) *c = '\0';
        fns[nf++] = trim(s); s = c ? c + 1 : NULL;
    }
    double ys[4][400], ymin = INFINITY, ymax = -INFINITY;
    SavedVar sv; bind_var(&sv, "x", lo);
    for (int k = 0; k < nf; k++) {
        for (int i = 0; i < SAMPLES; i++) {
            double x = lo + (hi - lo) * i / (SAMPLES - 1);
            double y = eval_x(fns[k], "x", x);
            ys[k][i] = y;
            if (isfinite(y) && fabs(y) < 1e6) {
                if (y < ymin) ymin = y;
                if (y > ymax) ymax = y;
            }
        }
    }
    unbind_var(&sv);
    if (!isfinite(ymin) || !isfinite(ymax)) { ymin = -1; ymax = 1; }
    if (ymin == ymax) { ymin -= 1; ymax += 1; }

    fprintf(f, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%d\" height=\"%d\" viewBox=\"0 0 %d %d\">\n", W, H, W, H);
    fprintf(f, "<rect width=\"100%%\" height=\"100%%\" fill=\"#0f172a\"/>\n");
    for (int i = 0; i <= 8; i++) {
        double gx = PAD + (W - 2*PAD) * i / 8.0, gy = PAD + (H - 2*PAD) * i / 8.0;
        fprintf(f, "<line x1=\"%.1f\" y1=\"%d\" x2=\"%.1f\" y2=\"%d\" stroke=\"#1e293b\" stroke-width=\"1\"/>\n", gx, PAD, gx, H - PAD);
        fprintf(f, "<line x1=\"%d\" y1=\"%.1f\" x2=\"%d\" y2=\"%.1f\" stroke=\"#1e293b\" stroke-width=\"1\"/>\n", PAD, gy, W - PAD, gy);
    }
    if (lo <= 0 && hi >= 0) {
        double x0 = PAD + (0 - lo) / (hi - lo) * (W - 2*PAD);
        fprintf(f, "<line x1=\"%.1f\" y1=\"%d\" x2=\"%.1f\" y2=\"%d\" stroke=\"#64748b\" stroke-width=\"1.5\"/>\n", x0, PAD, x0, H - PAD);
    }
    if (ymin <= 0 && ymax >= 0) {
        double y0 = PAD + ymax / (ymax - ymin) * (H - 2*PAD);
        fprintf(f, "<line x1=\"%d\" y1=\"%.1f\" x2=\"%d\" y2=\"%.1f\" stroke=\"#64748b\" stroke-width=\"1.5\"/>\n", PAD, y0, W - PAD, y0);
    }
    const char *colors[] = {"#38bdf8", "#f472b6", "#4ade80", "#facc15"};
    for (int k = 0; k < nf; k++) {
        fprintf(f, "<path fill=\"none\" stroke=\"%s\" stroke-width=\"2.5\" d=\"", colors[k % 4]);
        int pen = 0;
        for (int i = 0; i < SAMPLES; i++) {
            double y = ys[k][i];
            if (!isfinite(y) || y < ymin - 2*(ymax-ymin) || y > ymax + 2*(ymax-ymin)) { pen = 0; continue; }
            double px = PAD + (double)i / (SAMPLES - 1) * (W - 2*PAD);
            double py = PAD + (ymax - y) / (ymax - ymin) * (H - 2*PAD);
            fprintf(f, "%c%.1f,%.1f ", pen ? 'L' : 'M', px, py);
            pen = 1;
        }
        fprintf(f, "\"/>\n");
    }
    fprintf(f, "<text x=\"%d\" y=\"28\" fill=\"#e2e8f0\" font-family=\"monospace\" font-size=\"14\">%s  [%.4g .. %.4g]</text>\n", PAD, exprs, lo, hi);
    fprintf(f, "<text x=\"%d\" y=\"%d\" fill=\"#94a3b8\" font-family=\"monospace\" font-size=\"12\">%.4g</text>\n", PAD, H - 15, lo);
    fprintf(f, "<text x=\"%d\" y=\"%d\" fill=\"#94a3b8\" font-family=\"monospace\" font-size=\"12\" text-anchor=\"end\">%.4g</text>\n", W - PAD, H - 15, hi);
    fprintf(f, "<text x=\"8\" y=\"%d\" fill=\"#94a3b8\" font-family=\"monospace\" font-size=\"12\">%.4g</text>\n", PAD + 4, ymax);
    fprintf(f, "<text x=\"8\" y=\"%d\" fill=\"#94a3b8\" font-family=\"monospace\" font-size=\"12\">%.4g</text>\n", H - PAD, ymin);
    fprintf(f, "</svg>\n");
    fclose(f);
    return 1;
}

/* ---- Pure-C Zero-Dependency PNG Export (CRC32 + Zlib Stored Blocks) ---- */
static uint32_t crc32_calc(const uint8_t *buf, size_t len) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        c ^= buf[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (uint32_t)(-(int)(c & 1)));
    }
    return c ^ 0xFFFFFFFFu;
}
static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static void png_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t hdr[8], crcb[4];
    put_be32(hdr, len); memcpy(hdr + 4, type, 4);
    fwrite(hdr, 1, 8, f);
    if (len) fwrite(data, 1, len, f);
    uint8_t *tmp = malloc(4 + len);
    memcpy(tmp, type, 4); if (len) memcpy(tmp + 4, data, len);
    put_be32(crcb, crc32_calc(tmp, 4 + len));
    free(tmp);
    fwrite(crcb, 1, 4, f);
}

static void draw_line_rgb(uint8_t *img, int W, int H, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        for (int ox = 0; ox <= 1; ox++) for (int oy = 0; oy <= 1; oy++) {
            int px = x0 + ox, py = y0 + oy;
            if (px >= 0 && px < W && py >= 0 && py < H) {
                uint8_t *q = img + (py * W + px) * 3; q[0] = r; q[1] = g; q[2] = b;
            }
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int plot_to_png(const char *exprs, double lo, double hi, const char *filename) {
    const int W = 640, H = 400, PAD = 30;
    uint8_t *img = malloc((size_t)W * H * 3);
    for (int i = 0; i < W * H; i++) { img[i*3] = 15; img[i*3+1] = 23; img[i*3+2] = 42; }

    double ys[640], ymin = INFINITY, ymax = -INFINITY;
    SavedVar sv; bind_var(&sv, "x", lo);
    for (int i = 0; i < W - 2*PAD; i++) {
        double x = lo + (hi - lo) * i / (W - 2*PAD - 1);
        double y = eval_x(exprs, "x", x);
        ys[i] = y;
        if (isfinite(y) && fabs(y) < 1e6) { if (y < ymin) ymin = y; if (y > ymax) ymax = y; }
    }
    unbind_var(&sv);
    if (!isfinite(ymin)) { ymin = -1; ymax = 1; }
    if (ymin == ymax) { ymin -= 1; ymax += 1; }

    if (ymin <= 0 && ymax >= 0) {
        int y0 = PAD + (int)lround(ymax / (ymax - ymin) * (H - 2*PAD));
        draw_line_rgb(img, W, H, PAD, y0, W - PAD, y0, 100, 116, 139);
    }
    if (lo <= 0 && hi >= 0) {
        int x0 = PAD + (int)lround((0 - lo) / (hi - lo) * (W - 2*PAD));
        draw_line_rgb(img, W, H, x0, PAD, x0, H - PAD, 100, 116, 139);
    }
    int px = -1, py = -1;
    for (int i = 0; i < W - 2*PAD; i++) {
        if (!isfinite(ys[i])) { px = -1; continue; }
        int cx = PAD + i, cy = PAD + (int)lround((ymax - ys[i]) / (ymax - ymin) * (H - 2*PAD));
        if (px >= 0 && abs(cy - py) < H) draw_line_rgb(img, W, H, px, py, cx, cy, 56, 189, 248);
        px = cx; py = cy;
    }

    FILE *f = fopen(filename, "wb");
    if (!f) { free(img); return 0; }
    static const uint8_t sig[8] = {137,80,78,71,13,10,26,10};
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13] = {0};
    put_be32(ihdr, (uint32_t)W); put_be32(ihdr + 4, (uint32_t)H);
    ihdr[8] = 8; ihdr[9] = 2; /* 8-bit RGB */
    png_chunk(f, "IHDR", ihdr, 13);

    /* Uncompressed zlib stream (stored blocks + Adler-32) */
    size_t rowlen = 1 + (size_t)W * 3, rawlen = rowlen * (size_t)H;
    uint8_t *raw = malloc(rawlen);
    for (int y = 0; y < H; y++) {
        raw[y * rowlen] = 0;
        memcpy(raw + y * rowlen + 1, img + y * W * 3, (size_t)W * 3);
    }
    uint32_t s1 = 1, s2 = 0;
    for (size_t i = 0; i < rawlen; i++) { s1 = (s1 + raw[i]) % 65521; s2 = (s2 + s1) % 65521; }
    uint32_t adler = (s2 << 16) | s1;
    size_t nblk = (rawlen + 65534) / 65535;
    size_t zlen = 2 + rawlen + nblk * 5 + 4;
    uint8_t *z = malloc(zlen);
    size_t zp = 0; z[zp++] = 0x78; z[zp++] = 0x01;
    for (size_t off = 0; off < rawlen; ) {
        size_t chunk = rawlen - off > 65535 ? 65535 : rawlen - off;
        z[zp++] = (off + chunk == rawlen) ? 0x01 : 0x00;
        z[zp++] = (uint8_t)(chunk & 0xFF); z[zp++] = (uint8_t)(chunk >> 8);
        uint16_t nch = (uint16_t)~chunk;
        z[zp++] = (uint8_t)(nch & 0xFF); z[zp++] = (uint8_t)(nch >> 8);
        memcpy(z + zp, raw + off, chunk); zp += chunk; off += chunk;
    }
    put_be32(z + zp, adler); zp += 4;
    png_chunk(f, "IDAT", z, (uint32_t)zp);
    png_chunk(f, "IEND", NULL, 0);
    fclose(f); free(z); free(raw); free(img);
    return 1;
}

void cmd_plot(char *rest) {
    char *save_kw = strstr(rest, " save ");
    if (save_kw) {
        *save_kw = '\0';
        char *fname = trim(save_kw + 6);
        double lo = -10.0, hi = 10.0;
        int has = 0;
        if (!split_range(rest, &lo, &hi, &has)) return;
        size_t flen = strlen(fname);
        int ok = (flen >= 4 && !strcmp(fname + flen - 4, ".png"))
                 ? plot_to_png(trim(rest), lo, hi, fname)
                 : plot_to_svg(trim(rest), lo, hi, fname);
        if (ok) {
            FILE *chk = fopen(fname, "rb");
            if (chk) { fclose(chk); cprintf("saved plot to %s\n", fname); }
            else out_error("failed to save plot");
        }
        else out_error("failed to save plot");
        return;
    }
    char outpath[256] = "";
    /* Check trailing " to file.svg" or " to file.png" */
    char *last_to = NULL;
    for (char *q = rest; (q = strstr(q, " to ")) != NULL; q += 4) last_to = q;
    if (last_to) {
        char *fn = trim(last_to + 4);
        size_t fl = strlen(fn);
        if (fl > 4 && (!strcmp(fn + fl - 4, ".svg") || !strcmp(fn + fl - 4, ".png"))) {
            snprintf(outpath, sizeof outpath, "%s", fn);
            *last_to = '\0';
        }
    }
    double lo = -10, hi = 10; int has;
    if (!split_range(rest, &lo, &hi, &has)) return;
    char *body = trim(rest);
    if (!*body) { out_error("usage: plot EXPR [from A to B] [to out.svg|out.png]"); return; }

    if (*outpath) {
        int ok = strstr(outpath, ".png") ? plot_to_png(body, lo, hi, outpath)
                                         : plot_to_svg(body, lo, hi, outpath);
        if (ok) cprintf("saved plot -> %s\n", outpath);
        else out_error("failed to write plot file");
        return;
    }

    /* ASCII fallback plot */
    enum { W = 68, H = 19 };
    double ys[W], ymin = INFINITY, ymax = -INFINITY;
    SavedVar sv; bind_var(&sv, "x", lo);
    for (int i = 0; i < W; i++) {
        double y = eval_x(body, "x", lo + (hi - lo) * i / (W - 1));
        ys[i] = y; if (isfinite(y)) { if (y < ymin) ymin = y; if (y > ymax) ymax = y; }
    }
    unbind_var(&sv);
    if (!isfinite(ymin)) { out_error("nothing to plot"); return; }
    if (ymin == ymax) { ymin -= 1; ymax += 1; }
    char g[H][W + 1];
    for (int r = 0; r < H; r++) { memset(g[r], ' ', W); g[r][W] = '\0'; }
    int xc = (lo <= 0 && hi >= 0) ? (int)lround((0 - lo) / (hi - lo) * (W - 1)) : -1;
    int yr = (ymin <= 0 && ymax >= 0) ? (int)lround(ymax / (ymax - ymin) * (H - 1)) : -1;
    if (yr >= 0) for (int c = 0; c < W; c++) g[yr][c] = '-';
    if (xc >= 0) for (int r = 0; r < H; r++) g[r][xc] = '|';
    for (int i = 0; i < W; i++) {
        if (!isfinite(ys[i])) continue;
        int r = (int)lround((ymax - ys[i]) / (ymax - ymin) * (H - 1));
        if (r >= 0 && r < H) g[r][i] = '*';
    }
    for (int r = 0; r < H; r++)
        cprintf("%9s |%s\n", r == 0 ? fm(ymax) : r == H - 1 ? fm(ymin) : "", g[r]);
}